// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMSceneBufferTest,"LocalMultimodalLLM.Presentation.NativeSceneBuffer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMSceneBufferTest::RunTest(const FString&)
{
    FLocalLLMModelInfo M;if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),M)){AddError(TEXT("Missing Gemma manifest"));return false;}
    TArray<FLocalLLMEvent> Events;bool Cancel=false;
    auto B=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[&]{return Cancel;});
    auto Config=M.Config;Config.Generation.MaxTokens=96;Config.Generation.Seed=42;Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    B->LoadModel(Config,FGuid::NewGuid());
    if(Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::Error;})){AddError(TEXT("Model failed to load"));return false;}
    FLocalLLMSceneRequest Scene;Scene.ConversationId=FGuid::NewGuid();
    Scene.Topic=TEXT("Ada, Taro and Mira discuss preparing the mail boat. Keep exchanging practical questions and suggestions with each other. Ada manages mail, Taro handles ropes, Mira packs herbs. No Player is present.");
    TArray<FGuid> IDs;const TCHAR* Names[]={TEXT("Ada"),TEXT("Taro"),TEXT("Mira")};
    for(int32 I=0;I<3;++I)
    {
        const auto Id=FGuid::NewGuid();IDs.Add(Id);FLocalLLMCharacterProfile P;P.CharacterId=Names[I];P.DisplayName=Names[I];
        P.Role=I==0?TEXT("mail clerk"):I==1?TEXT("rope handler"):TEXT("herbalist");P.PreferredSpokenSentences=1;P.MaxSpokenSentences=2;
        B->CreateSession(Id,P,FGuid::NewGuid());FLocalLLMSceneParticipant Person;Person.SessionId=Id;Person.CharacterId=P.CharacterId;Person.PublicDescription=P.Role;Scene.Participants.Add(Person);
    }
    FLocalLLMExpectedDialogueParent Parent;Parent.SessionId=IDs[0];Parent.CharacterId=TEXT("Ada");Parent.GenerationRequestId=FGuid::NewGuid();
    Events.Reset();B->PrepareDialogue(Parent.SessionId,TEXT("Ask Taro and Mira what they still need to prepare for the mail boat, in one sentence, only your own dialogue."),Parent.GenerationRequestId,true);
    for(const auto& E:Events)if(E.Type==ELocalLLMEventType::DialoguePrepared)Parent.Text=E.Presentation.GeneratedText;
    if(!TestFalse(TEXT("Native anchor generated"),Parent.Text.IsEmpty()))return false;
    Scene.ExpectedParent=Parent;const auto Buffer=FGuid::NewGuid();TArray<FLocalLLMEvent> Drafts;
    Events.Reset();B->RehearseScene(Scene,Buffer,7,FGuid::NewGuid());
    TestTrue(TEXT("Unbounded future horizons are rejected"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::Error;}));
    for(int32 I=0;I<6;++I)
    {
        Events.Reset();B->RehearseScene(Scene,Buffer,I==0?6:0,FGuid::NewGuid());
        for(const auto& E:Events)if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);
        const auto* Ready=Events.FindByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::SceneRehearsalReady;});
        if(!TestNotNull(TEXT("Rehearsal publishes only a private buffer result"),Ready))break;
        Drafts.Add(*Ready);TestEqual(TEXT("Monotonic bounded draft index"),Ready->SceneBufferIndex,I);
        TestFalse(TEXT("Scratch dialogue never emits public prepared speech"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::DialoguePrepared || E.Type==ELocalLLMEventType::TextDelta;}));
        for(const auto& Id:IDs)TestTrue(TEXT("All real histories remain empty during rehearsal"),B->AuditCommittedCache(Id).History.IsEmpty());
        AddInfo(FString::Printf(TEXT("Private draft %d %s: %s"),I,*Ready->ScenePlan.PrimaryResponder.ToString(),*Ready->Text));
        if(Ready->Text.IsEmpty())break;
    }
    TestTrue(TEXT("Three-NPC fixture rehearses more than one future line"),Drafts.Num()>1 && !Drafts[1].Text.IsEmpty());
    int32 Adopted=0;
    for(const auto& Draft:Drafts)
    {
        if(Draft.Text.IsEmpty())break;
        const auto* P=Scene.Participants.FindByPredicate([&](const auto& X){return X.CharacterId==Draft.ScenePlan.PrimaryResponder;});
        if(!P){AddError(TEXT("Unknown buffered actor"));break;}
        const FGuid Generation=FGuid::NewGuid();Events.Reset();
        B->AdoptRehearsedTurn(Buffer,Adopted+1,Parent,P->SessionId,FGuid::NewGuid());
        TestTrue(TEXT("Out-of-order adoption rejected"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::Error;}));
        Events.Reset();B->AdoptRehearsedTurn(Buffer,Adopted,Parent,P->SessionId,Generation);
        TestTrue(TEXT("Native-generated draft adopts without another model generation"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::DialoguePrepared;}));
        Events.Reset();B->ConfirmDialogueParent(Parent,P->SessionId,Generation,{P->SessionId},FGuid::NewGuid());
        TestTrue(TEXT("Early receipt cannot promote buffered text"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::Error;}));
        B->ReportDialoguePresentation(Parent.SessionId,Parent.GenerationRequestId,Parent.Text.Len(),ELocalLLMDialoguePresentationStatus::Completed,FGuid::NewGuid());
        TArray<FGuid> Listeners;for(const auto& Id:IDs)if(Id!=Parent.SessionId)Listeners.Add(Id);
        Events.Reset();B->ConfirmDialogueParent(Parent,P->SessionId,Generation,Listeners,FGuid::NewGuid());
        TestTrue(TEXT("Only full exact parent receipt releases next draft"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::DialogueParentConfirmed;}));
        Parent.SessionId=P->SessionId;Parent.CharacterId=P->CharacterId;Parent.GenerationRequestId=Generation;Parent.Text=Draft.Text;++Adopted;
        if(Adopted==3)break; // Allows a participant to return, without holding six native checkpoints.
    }
    TestTrue(TEXT("At least two buffered turns safely adopted"),Adopted>=2);
    TArray<FString> Before;for(const auto& Id:IDs)Before.Add(B->AuditCommittedCache(Id).History);
    // The final adopted line has NOT played. Cancelling it preserves only earlier heard lines.
    B->Cancel(Parent.GenerationRequestId);B->Cancel(Buffer);
    for(int32 I=0;I<IDs.Num();++I)TestEqual(TEXT("Discarding the tail adds no speech or facts"),B->AuditCommittedCache(IDs[I]).History,Before[I]);
    Events.Reset();B->RehearseScene(Scene,Buffer,0,FGuid::NewGuid());
    TestTrue(TEXT("Late continuation cannot recreate a cancelled branch"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::Error;}));
    B->UnloadModel(FGuid::NewGuid());return !HasAnyErrors();
}
#endif
