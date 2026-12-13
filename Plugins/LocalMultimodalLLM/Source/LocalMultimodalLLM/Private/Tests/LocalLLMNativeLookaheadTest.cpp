// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Dialogue/LocalLLMLookaheadSafety.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMNativeLookaheadTest,"LocalMultimodalLLM.Presentation.NativeLookaheadParent",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMNativeLookaheadTest::RunTest(const FString&)
{
    FString Id=TEXT("gemma-4-e2b-it-qat");FParse::Value(FCommandLine::Get(),TEXT("LocalLLMLiveModel="),Id);
    FLocalLLMModelInfo M;if(!FLocalLLMModelRegistry::FindById(Id,M) || !M.bCompatible) {AddError(TEXT("Native test model missing: ")+Id);return false;}
    TArray<FLocalLLMEvent> Events;auto B=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[]{return false;});
    auto Config=M.Config;Config.Generation.MaxTokens=96;Config.Generation.Seed=42;Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    B->LoadModel(Config,FGuid::NewGuid());
    for(const auto& E:Events) if(E.Type==ELocalLLMEventType::Error) AddError(E.Text);
    if(HasAnyErrors()) return false;
    const auto A=FGuid::NewGuid(),C=FGuid::NewGuid(),D=FGuid::NewGuid();
    FLocalLLMCharacterProfile P;P.CharacterId=TEXT("Ada");P.DisplayName=TEXT("Ada");P.Role=TEXT("Mail clerk at the station");
    B->CreateSession(A,P,FGuid::NewGuid());P.CharacterId=TEXT("Taro");P.DisplayName=TEXT("Taro");B->CreateSession(C,P,FGuid::NewGuid());
    P.CharacterId=TEXT("Mira");P.DisplayName=TEXT("Mira");B->CreateSession(D,P,FGuid::NewGuid());
    auto Parent=[&]()
    {
        Events.Reset();FLocalLLMExpectedDialogueParent R;R.SessionId=A;R.CharacterId=TEXT("Ada");R.GenerationRequestId=FGuid::NewGuid();
        B->PrepareDialogue(A,TEXT("Tell Taro in one sentence that the mail bag is ready. Speak only as Ada, with no speaker label."),R.GenerationRequestId,true);
        for(const auto& E:Events) if(E.Type==ELocalLLMEventType::DialoguePrepared) R.Text=E.Presentation.GeneratedText;
        TestFalse(TEXT("Parent is a real nonempty native draft"),R.Text.IsEmpty());return R;
    };
    auto HasError=[&](){return Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::Error;});};
    auto R=Parent();const FGuid Child=FGuid::NewGuid();Events.Reset();
    auto Tampered=R;Tampered.Text+=TEXT(" NEVER_SPOKEN");B->PrepareLookahead(C,TEXT("Respond briefly."),Tampered,FGuid::NewGuid());
    TestTrue(TEXT("Arbitrary expected parent text is rejected"),HasError());
    FLocalLLMSceneRequest Scene;Scene.ConversationId=FGuid::NewGuid();Scene.Topic=TEXT("Mail preparation");Scene.bPlayerAvailable=true;Scene.bPlayerParticipating=true;
    Scene.ExpectedParent=R;Scene.Delivered={{TEXT("Player"),TEXT("Ada, what is ready?")}};Scene.bAllowPlayerSilenceBackup=true;
    FLocalLLMSceneParticipant PA;PA.CharacterId=TEXT("Ada");PA.SessionId=A;Scene.Participants.Add(PA);
    PA.CharacterId=TEXT("Taro");PA.SessionId=C;Scene.Participants.Add(PA);PA.CharacterId=TEXT("Mira");PA.SessionId=D;Scene.Participants.Add(PA);
    Events.Reset();B->CoordinateScene(Scene,FGuid::NewGuid());
    const auto* Next=Events.FindByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::ScenePlanReady;});
    if(TestNotNull(TEXT("Actual provisional parent can drive next-turn decisions"),Next))
    {
        if(Config.Architecture==TEXT("gemma4"))TestTrue(TEXT("Live conditional parent uses runtime hybrid harness"),Next->Text.Contains(TEXT("scene-harness=presentation-first-hybrid")));
        TestTrue(TEXT("Conditional director cannot choose current Ada again"),Next->ScenePlan.PrimaryResponder!=TEXT("Ada"));
        TestTrue(TEXT("Conditional backup also excludes current Ada"),Next->ScenePlan.PlayerSilenceBackup!=TEXT("Ada"));
    }
    const FGuid BusyChild=FGuid::NewGuid();
    B->PrepareDialogue(C,TEXT("Say one short greeting."),BusyChild,true);
    Events.Reset();B->PrepareLookahead(C,TEXT("Respond briefly."),R,FGuid::NewGuid());
    TestTrue(TEXT("An already pending child cannot acquire an expected-parent overlay"),HasError());
    B->Cancel(BusyChild);
    Events.Reset();B->PrepareLookahead(C,TEXT("Acknowledge Ada's mail update in your own short sentence. No speaker labels."),R,Child);
    TestTrue(TEXT("Child generates from a verified provisional parent"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::DialoguePrepared;}));
    TestTrue(TEXT("Unplayed parent and child are absent from heard history"),B->AuditCommittedCache(C).History.IsEmpty());
    Events.Reset();B->ConfirmDialogueParent(R,C,Child,{C,D},FGuid::NewGuid());
    TestTrue(TEXT("Cannot promote before full parent presentation"),HasError());
    Events.Reset();B->ReportDialoguePresentation(C,Child,0,ELocalLLMDialoguePresentationStatus::Presenting,FGuid::NewGuid());
    TestTrue(TEXT("Provisional child cannot start presentation"),HasError());
    Events.Reset();B->ReportDialoguePresentation(A,R.GenerationRequestId,R.Text.Len(),ELocalLLMDialoguePresentationStatus::Completed,FGuid::NewGuid());
    B->ConfirmDialogueParent(R,C,Child,{C,D},FGuid::NewGuid());
    TestTrue(TEXT("Matching full parent confirmation succeeds atomically"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::DialogueParentConfirmed;}));
    const FString Heard=B->AuditCommittedCache(C).History;
    TestTrue(TEXT("Only now does child hear the real parent"),Heard.Contains(R.Text));
    TestTrue(TEXT("Other actual listener hears it too"),B->AuditCommittedCache(D).History.Contains(R.Text));
    Events.Reset();B->ConfirmDialogueParent(R,C,Child,{C,D},FGuid::NewGuid());
    TestTrue(TEXT("Duplicate promotion rejected"),HasError());
    TestEqual(TEXT("No duplicate heard history"),B->AuditCommittedCache(C).History,Heard);
    Events.Reset();B->Cancel(Child);
    TestEqual(TEXT("Discard after parent confirmation retains heard parent"),B->AuditCommittedCache(C).History,Heard);
    TestTrue(TEXT("Discarded child suffix is not reusable KV context"),B->AuditCommittedCache(C).bPrefixOnly);
    TestFalse(TEXT("Native cancellation discards child without marker"),Heard.Contains(TEXT("interrupted")));
    B->ResetConversation(A,FGuid::NewGuid());B->ResetConversation(C,FGuid::NewGuid());B->ResetConversation(D,FGuid::NewGuid());
    R=Parent();const auto InterruptedChild=FGuid::NewGuid();Events.Reset();
    B->PrepareLookahead(C,TEXT("Respond briefly as yourself."),R,InterruptedChild);
    B->ReportDialoguePresentation(A,R.GenerationRequestId,0,ELocalLLMDialoguePresentationStatus::Interrupted,FGuid::NewGuid());
    Events.Reset();B->ConfirmDialogueParent(R,C,InterruptedChild,{C,D},FGuid::NewGuid());
    TestTrue(TEXT("Interrupted parent cannot promote a future reply"),HasError());B->Cancel(InterruptedChild);
    TestTrue(TEXT("Interrupted parent never enters child history"),B->AuditCommittedCache(C).History.IsEmpty());
    TestTrue(TEXT("Cancelled speculative parent is removed from reusable KV"),B->AuditCommittedCache(C).bPrefixOnly);
    TestFalse(TEXT("Scripted multi-speaker drafts are rejected"),LocalLLMLookaheadSafety::IsSingleSpeakerDraft(TEXT("Ada: Hello\nTaro: Yes"),{TEXT("Ada"),TEXT("Taro")}));
    TestTrue(TEXT("Ordinary single-speaker reply is allowed"),LocalLLMLookaheadSafety::IsSingleSpeakerDraft(TEXT("The mail bag is ready."),{TEXT("Ada"),TEXT("Taro")}));
    B->UnloadModel(FGuid::NewGuid());return !HasAnyErrors();
}
#endif
