// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMCachePrecisionTest,"LocalMultimodalLLM.Native.CachePrecision",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMCachePrecisionTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunCachePrecision"))) {AddInfo(TEXT("Opt-in cache precision test"));return true;}
    FString Id=TEXT("gemma-4-e2b-it-qat");FParse::Value(FCommandLine::Get(),TEXT("LocalLLMLiveModel="),Id);
    FLocalLLMModelInfo M;if(!FLocalLLMModelRegistry::FindById(Id,M) || !M.bCompatible){AddError(TEXT("Missing model"));return false;}
    TArray<FLocalLLMEvent> Events;auto B=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[]{return false;});
    for(bool bFlash:{true,false})
    {
        auto Config=M.Config;Config.Load.ContextSize=16384;Config.Load.KVCacheType=ELocalLLMKVCacheType::Q8_0;
        Config.Load.bFlashAttention=bFlash;Config.Generation.MaxTokens=24;Config.Generation.Seed=42;
        Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;Events.Reset();B->LoadModel(Config,FGuid::NewGuid());
        const FString Expected=bFlash?TEXT("kv=q8_0/q8_0"):TEXT("kv=f16/f16");
        TestTrue(TEXT("Effective cache type is visible on model load"),Events.ContainsByPredicate([&](const auto& E){return E.Type==ELocalLLMEventType::ModelLoaded && E.Text.Contains(Expected);}));
        if(!bFlash) TestTrue(TEXT("Flash-off fallback is explicit"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::Warning && E.Text.Contains(TEXT("Flash Attention disabled"));}));
        const auto A=FGuid::NewGuid(),C=FGuid::NewGuid();FLocalLLMCharacterProfile P;P.CharacterId=TEXT("Ada");P.DisplayName=TEXT("Ada");
        B->CreateSession(A,P,FGuid::NewGuid());P.CharacterId=TEXT("Taro");P.DisplayName=TEXT("Taro");B->CreateSession(C,P,FGuid::NewGuid());
        auto Draft=[&](const FGuid& S){const auto R=FGuid::NewGuid();B->PrepareDialogue(S,TEXT("Say your own name in one short sentence."),R,true);
            TestTrue(TEXT("Native draft generated"),Events.ContainsByPredicate([&](const auto& E){return E.Type==ELocalLLMEventType::DialoguePrepared && E.RequestId==R;}));B->Cancel(R);};
        Draft(A);Draft(C);Draft(A);
        TestTrue(TEXT("Cancelled drafts do not become history across restores"),B->AuditCommittedCache(A).History.IsEmpty() && B->AuditCommittedCache(C).History.IsEmpty());
        TestTrue(TEXT("Restored cache stays a verified committed prefix"),B->AuditCommittedCache(A).bPrefixOnly);
        for(const auto& E:Events) if(E.Type==ELocalLLMEventType::Error) AddError(E.Text);
        B->UnloadModel(FGuid::NewGuid());
    }
    return !HasAnyErrors();
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMLongContextTest,"LocalMultimodalLLM.Native.LongContextQ8",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMLongContextTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunLongContextProbe"))){AddInfo(TEXT("Opt-in populated context test"));return true;}
    FString Id=TEXT("gemma-4-e2b-it-qat");FParse::Value(FCommandLine::Get(),TEXT("LocalLLMLiveModel="),Id);
    FLocalLLMModelInfo M;if(!FLocalLLMModelRegistry::FindById(Id,M) || !M.bCompatible){AddError(TEXT("Missing model"));return false;}
    TArray<FLocalLLMEvent> Events;auto B=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[]{return false;});
    auto Config=M.Config;Config.Load.ContextSize=16384;Config.Load.KVCacheType=ELocalLLMKVCacheType::Q8_0;Config.Generation.MaxTokens=48;Config.Generation.Seed=42;
    Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;B->LoadModel(Config,FGuid::NewGuid());
    FLocalLLMCharacterProfile P;P.CharacterId=TEXT("Ada");P.DisplayName=TEXT("Ada");P.ConversationMemory.bEnableAutoCompaction=false;
    FLocalLLMCanonicalFact F;F.Key=TEXT("depot_passphrase");F.Value=TEXT("blue thread");P.KnownFacts.Add(F);
    F.Key=TEXT("inventory_ledger");F.Value.Reset();for(int32 I=0;I<1200;++I) F.Value+=FString::Printf(TEXT("Shelf %04d holds cloth;\n"),I);P.KnownFacts.Add(F);
    const auto S=FGuid::NewGuid();B->CreateSession(S,P,FGuid::NewGuid());const auto Prime=B->ProbeDecision(S,{}, {},false,false);
    TestTrue(TEXT("Populated native prompt exceeds old 8K cap and fits 16K"),Prime.Error.IsEmpty() && Prime.PromptTokens>8192 && Prime.PromptTokens<16000);
    // Save a real committed/primed sequence before drafting. A cancelled recurrent
    // draft may correctly clear its KV when partial rollback is unsupported.
    FLocalLLMCharacterProfile Other;Other.CharacterId=TEXT("Taro");const auto T=FGuid::NewGuid();B->CreateSession(T,Other,FGuid::NewGuid());
    const auto Saved=B->ProbeDecision(T,{}, {},false,false);
    TestTrue(TEXT("Long primed session is saved in RAM for switching"),Saved.SavedSequenceBytes>1024*1024);
    Events.Reset();const auto R=FGuid::NewGuid();B->PrepareDialogue(S,TEXT("What is the depot passphrase? Give only its exact words."),R);
    FString Reply;for(const auto& E:Events){if(E.Type==ELocalLLMEventType::Error) AddError(E.Text);if(E.Type==ELocalLLMEventType::DialoguePrepared) Reply=E.Presentation.GeneratedText;}
    TestTrue(TEXT("Real long-context retrieval preserves passphrase"),Reply.Contains(TEXT("blue thread"),ESearchCase::IgnoreCase));
    B->Cancel(R);AddInfo(FString::Printf(TEXT("Long context model=%s tokens=%d primed_saved_sequence_bytes=%lld reply=%s"),*Id,Prime.PromptTokens,Saved.SavedSequenceBytes,*Reply));
    const auto Cancelled=B->AuditCommittedCache(S);
    TestTrue(TEXT("Post-cancel cache contains only verified committed prefix"),Cancelled.bPrefixOnly);
    // The real player's question may remain; the unpresented NPC answer must not.
    TestFalse(TEXT("Post-cancel history contains no generated answer"),Cancelled.History.Contains(TEXT("blue thread"),ESearchCase::IgnoreCase));
    B->UnloadModel(FGuid::NewGuid());return !HasAnyErrors();
}
#endif
