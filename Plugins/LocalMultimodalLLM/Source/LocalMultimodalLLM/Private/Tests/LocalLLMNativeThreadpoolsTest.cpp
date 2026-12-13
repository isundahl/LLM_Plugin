// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Misc/AutomationTest.h"
#include "Backends/LocalLLMNativeThreadpools.h"
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMNativePoolPolicy,"LocalMultimodalLLM.Native.ThreadpoolPolicy",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMNativePoolPolicy::RunTest(const FString&)
{
    const auto P=FLocalLLMNativeThreadpools::WorkerParams(3);
    TestEqual(TEXT("Respect requested thread count"),P.n_threads,3);
    TestEqual(TEXT("Native workers below normal, like inference worker"),int32(P.prio),int32(GGML_SCHED_PRIO_LOW));
    TestEqual(TEXT("No idle spin polling"),P.poll,uint32(0));
    TestTrue(TEXT("Start asleep until first native graph"),P.paused);
    FLocalLLMNativeThreadpools Owner;
    TestFalse(TEXT("No invalid context attachment"),Owner.Initialize(nullptr,2,3));
    Owner.Detach();Owner.Reset();Owner.Reset();
    TestFalse(TEXT("Repeated empty teardown is safe"),Owner.IsAttached());
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMNativePoolLifecycle,"LocalMultimodalLLM.Native.ThreadpoolLifecycle",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMNativePoolLifecycle::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunThreadpoolLifecycle")))
    {AddInfo(TEXT("Opt-in native threadpool load/cancel/reload test"));return true;}
    FLocalLLMModelInfo M;
    if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),M)||!M.bCompatible)
    {AddError(TEXT("Gemma unavailable"));return false;}
    bool Cancel=false;TArray<FLocalLLMEvent> Events;
    auto B=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[&](){return Cancel;});
    for(int32 Cycle=0;Cycle<3;++Cycle)
    {
        auto Config=M.Config;Config.Load.ContextSize=4096;Config.Load.Threads=2;Config.Load.BatchThreads=Cycle?3:2;
        if(Cycle==2)Config.DraftModelPath=FPaths::ProjectSavedDir()/TEXT("missing-assistant-for-pool-test.gguf");
        Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;Events.Reset();
        B->LoadModel(Config,FGuid::NewGuid());FString Loaded;
        for(const auto& E:Events){if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);if(E.Type==ELocalLLMEventType::ModelLoaded)Loaded=E.Text;}
        if(!TestTrue(TEXT("Target persistent pool attached"),Loaded.Contains(TEXT("; cpu-pool=persistent"))))return false;
        const bool Mtp=Loaded.Contains(TEXT("; speculative=draft-mtp;"));
        if(Cycle==2)TestTrue(TEXT("Absent assistant keeps target pool and ordinary decoding"),!Mtp&&Loaded.Contains(TEXT("; draft-cpu-pool=off")));
        if(Mtp)TestTrue(TEXT("Assistant has its own persistent pool"),Loaded.Contains(TEXT("; draft-cpu-pool=persistent")));
        AddInfo(Loaded);
        const auto S=FGuid::NewGuid();FLocalLLMCharacterProfile P;P.CharacterId=TEXT("pool-test");
        P.bUseGeneratedContext=false;P.bIncludeConversationHistory=false;P.bIncludeToolInstructions=false;
        P.CustomSystemPrompt=TEXT("Return only the requested short sentence.");
        B->CreateSession(S,P,FGuid::NewGuid());
        FLocalLLMBackgroundProbeBudget Limit;Limit.OutputTokens=64;Limit.TotalMs=30000;Limit.bUseMtp=Mtp;
        const FString Grammar=TEXT("root ::= \"A small cat sat quietly beside the old gate.\"\n");
        const auto R=B->ProbeBackground(S,TEXT("A small cat sat quietly beside the old gate."),Grammar,Limit);
        TestTrue(TEXT("Constrained output survives pool reuse"),R.bComplete&&R.Error.IsEmpty()&&R.bHistoryUnchanged);
        if(Mtp)TestTrue(TEXT("Assistant actually drafted tokens"),R.MtpDrafted>0);
        Limit.TokenProgress=[&](int32 N){if(N>=2)Cancel=true;};
        const auto Cut=B->ProbeBackground(S,TEXT("Repeat the same sentence."),Grammar,Limit);Cancel=false;
        TestTrue(TEXT("Cancellation discards unpresented control text"),Cut.bAborted&&Cut.Text.IsEmpty()&&Cut.bHistoryUnchanged);
        Limit.TokenProgress=nullptr;
        const auto Resume=B->ProbeBackground(S,TEXT("Repeat the same sentence."),Grammar,Limit);
        TestTrue(TEXT("Pool remains usable after cancellation"),Resume.bComplete&&Resume.Error.IsEmpty()&&Resume.bHistoryUnchanged);
        for(const auto& E:Events)if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);
        B->UnloadModel(FGuid::NewGuid());B->UnloadModel(FGuid::NewGuid());
    }
    return !HasAnyErrors();
}
#endif
