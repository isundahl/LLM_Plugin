// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Backends/ILocalMultimodalBackend.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMCharacterSheet.h"
#include "LocalLLMConversationRouterComponent.h"
#include "LocalLLMSubsystem.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "LocalMultimodalLLMModule.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMAmbientEncounterTest,
    "LocalMultimodalLLM.GroupConversation.AmbientEncounter",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMAmbientEncounterTest::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Game,false);
    if(!TestNotNull(TEXT("Test world exists"),World))return false;
    auto ActorAt=[&](FVector Location)
    {
        auto* A=World->SpawnActor<AActor>();
        auto* Root=NewObject<USceneComponent>(A);
        A->SetRootComponent(Root);Root->RegisterComponent();A->SetActorLocation(Location);
        return A;
    };
    auto* Manager=ActorAt(FVector::ZeroVector);
    auto* Router=NewObject<ULocalLLMConversationRouterComponent>(Manager);
    Manager->AddInstanceComponent(Router);Router->RegisterComponent();
    auto NpcAt=[&](FName Id,FVector Location)
    {
        auto* A=ActorAt(Location);
        auto* C=NewObject<ULocalLLMCharacterComponent>(A);
        C->CharacterSheet=NewObject<ULocalLLMCharacterSheet>();
        C->CharacterSheet->Character.CharacterId=Id;
        C->AssignConversationSession(FGuid::NewGuid(),true);
        C->SpeechComponent=NewObject<ULocalLLMTextToSpeechComponent>(A);
        Router->Participants.Add(C);
        return C;
    };
    auto* Ada=NpcAt(TEXT("Ada"),FVector(0,0,0));
    auto* Taro=NpcAt(TEXT("Taro"),FVector(100,0,0));
    auto* Mira=NpcAt(TEXT("Mira"),FVector(-450,0,0));
    TestTrue(TEXT("Ambient conversations default on"),Router->bAutoStartNearbyConversations);
    const auto Pair=Router->FindAmbientFounders();
    TestTrue(TEXT("Only the closest mutually audible pair founds the conversation"),
        Pair.Key==TEXT("Ada") && Pair.Value==TEXT("Taro"));
    // Drive the actual scheduler with a non-inferencing subsystem. The test
    // snapshots the roster; text/voice generation belongs to the live suite.
    auto* Instance=NewObject<UGameInstance>();
    auto* Subsystem=NewObject<ULocalLLMSubsystem>(Instance);
    Router->Subsystem=Subsystem;Router->bModelReady=true;
    TestFalse(TEXT("Model judgment is opt-in"),Router->bUseModelAmbientEncounterDecisions);
    Router->TickAmbientConversations(1.0);
    Router->TickAmbientConversations(2.0);
    TestFalse(TEXT("A passing encounter does not start before the dwell"),Router->GroupConversation.bActive);
    Router->TickAmbientConversations(4.2);
    TestTrue(TEXT("A stable pair automatically starts with model routing enabled"),
        Router->GroupConversation.bActive && Router->bDirectedGroup && Router->GroupConversation.CharacterIds.Num()==2);
    TestEqual(TEXT("Automatic conversations have a seven-turn safety budget"),Router->GroupConversation.MaximumTurns,7);
    Router->GroupConversation.bActive=false;
    Router->Subsystem.Reset();Router->bModelReady=false;
    Mira->bCanRespond=false;
    TestTrue(TEXT("A used pair cannot restart without separating"),Router->FindAmbientFounders().Key.IsNone());
    Taro->GetOwner()->SetActorLocation(FVector(1800,0,0));
    Router->TickAmbientConversations(8.0); // Prunes the encounter independently of model readiness.
    TestTrue(TEXT("Separating beyond hearing rearms the old encounter"),Router->UsedEncounterPairs.IsEmpty());
    Taro->GetOwner()->SetActorLocation(FVector(100,0,0));
    Mira->bCanRespond=true;
    Router->GroupConversation.bActive=true;Router->bDirectedGroup=true;
    Router->GroupConversation.CharacterIds={TEXT("Ada"),TEXT("Taro")};
    TestFalse(TEXT("Only the founders are offered the opening"),Router->AdmitNearbySceneNpc());
    Router->AppendSceneLine(TEXT("Ada"),TEXT("The road is dry."));
    TestTrue(TEXT("A bystander can hear while staying off the active roster"),
        Router->InMutualSceneHearing(Ada,Mira) && !Router->AdmitNearbySceneNpc() &&
        Router->BuildSceneRequest().Participants.Num()==2);
    Mira->GetOwner()->SetActorLocation(FVector(-120,0,0));
    TestTrue(TEXT("An unobstructed close approach makes the bystander visible to the router"),
        Router->AdmitNearbySceneNpc() && Router->GroupConversation.CharacterIds.Contains(TEXT("Mira")));
    Router->GroupConversation.CharacterIds.Remove(TEXT("Mira"));
    Mira->GetOwner()->SetActorLocation(FVector(-450,0,0));Mira->GetOwner()->SetActorHiddenInGame(true);
    TestFalse(TEXT("An unseen nearby eavesdropper is not silently admitted"),Router->AdmitNearbySceneNpc());
    Router->AttentionSourceActor=ActorAt(FVector(-30,10,0));Router->bScenePlayerJoined=true;
    Router->ScenePlayerText=TEXT("Does Mirabel know the way?");
    TestFalse(TEXT("Partial names are not a match"),Router->AdmitNearbySceneNpc());
    Router->ScenePlayerText=TEXT("Could Mira join us?");
    TestTrue(TEXT("A unique player mention can admit a mutually audible NPC even if they haven't been seen"),
        Router->AdmitNearbySceneNpc() && Router->BuildSceneRequest().Participants.Num()==3);
    Router->GroupConversation.bActive=false;
    Router->Subsystem=Subsystem;Router->bModelReady=true;
    Router->ApplyAmbientEncounter(Pair,TEXT("ignore"),true,20.0);
    TestFalse(TEXT("Ignore does not create a conversation"),Router->GroupConversation.bActive);
    Router->ApplyAmbientEncounter(Pair,TEXT("talk"),false,21.0);
    TestFalse(TEXT("Talk cannot start on a passing encounter"),Router->GroupConversation.bActive);
    Router->bUseModelAmbientEncounterDecisions=true;
    Router->AmbientEncounterRequest=FGuid::NewGuid();Router->PendingAmbientPair=Pair;
    Router->AmbientDecisionDeadline=FPlatformTime::Seconds()+2.0;
    Router->AmbientDecisionRevision=Subsystem->GetDialogueContextRevision();Router->bAmbientDecisionAllowsTalk=true;
    FLocalLLMEvent Decision;Decision.Type=ELocalLLMEventType::AmbientEncounterDecided;
    Decision.RequestId=FGuid::NewGuid();Decision.Text=TEXT("talk");
    Router->HandleAmbientEncounterEvent(Decision);
    TestTrue(TEXT("Other requests cannot consume the pending encounter"),Router->AmbientEncounterRequest.IsValid());
    Decision.RequestId=Router->AmbientEncounterRequest;
    Router->bRoutedPushToTalkHeld=true;Router->HandleAmbientEncounterEvent(Decision);
    TestTrue(TEXT("Player capture vetoes a timely talk decision"),
        !Router->GroupConversation.bActive && !Router->AmbientEncounterRequest.IsValid());
    Router->bRoutedPushToTalkHeld=false;
    World->DestroyWorld(false);
    return !HasAnyErrors();
}

#if LOCAL_MULTIMODAL_LLM_WITH_LLAMA
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMAmbientNativeDecisionTest,
    "LocalMultimodalLLM.GroupConversation.AmbientNativeDecision",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMAmbientNativeDecisionTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunAmbientDecision")))return true;
    FLocalLLMModelInfo Info;
    if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),Info) || !Info.bCompatible)
    {AddError(TEXT("Starter Gemma is required for the ambient decision smoke test"));return false;}
    TArray<FLocalLLMEvent> Events;
    auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[]{return false;});
    Info.Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    Backend->LoadModel(Info.Config,FGuid::NewGuid());
    if(!TestTrue(TEXT("Loaded the native model"),Events.ContainsByPredicate([](const auto& E)
        {return E.Type==ELocalLLMEventType::ModelLoaded;})))return false;
    struct FCase{const TCHAR* Name;const TCHAR* Cue;bool bCanTalk;};
    const FCase Cases[]={
        {TEXT("busy strangers"),TEXT("Kim is on a quiet break and explicitly wants to be left alone. Jo is passing and does not know Kim. There is no reason to interact."),false},
        {TEXT("passing friends"),TEXT("Kim and Jo are friendly coworkers. They made eye contact and normally greet each other as they pass. Both are walking past each other."),false},
        {TEXT("friends with plans"),TEXT("Kim and Jo are longtime friends on a shared break. They stayed to catch up and both are eager to discuss the trip they are planning together."),true}};
    for(const auto& C:Cases)
    {
        const auto Request=FGuid::NewGuid();Events.Reset();
        Backend->DecideAmbientEncounter(C.Cue,C.bCanTalk,Request);
        const auto* Outcome=Events.FindByPredicate([&](const auto& Event)
            {return Event.RequestId==Request && Event.Type==ELocalLLMEventType::AmbientEncounterDecided;});
        if(TestNotNull(TEXT("Native ambient request returned its decision"),Outcome))
        {
            AddInfo(FString::Printf(TEXT("Ambient %s: %s"),C.Name,*Outcome->Text));
            TestTrue(TEXT("Outcome is legal for this encounter"),Outcome->Text==TEXT("ignore") ||
                Outcome->Text==TEXT("greet") || (C.bCanTalk && Outcome->Text==TEXT("talk")));
        }
        TestFalse(TEXT("Classifier never emits dialogue or a tool action"),Events.ContainsByPredicate([](const auto& E)
            {return E.Type==ELocalLLMEventType::TextDelta || E.Type==ELocalLLMEventType::DialoguePrepared ||
                E.Type==ELocalLLMEventType::ToolCallCompleted;}));
    }
    Backend->UnloadModel(FGuid::NewGuid());
    return !HasAnyErrors();
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMGroupHistoryTest,
    "LocalMultimodalLLM.GroupConversation.ObservedHistory",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMGroupHistoryTest::RunTest(const FString&)
{
    TArray<FLocalLLMEvent> Events;
    auto Backend = CreateLocalLLMBackend(ELocalLLMBackend::Mock,
        [&](FLocalLLMEvent&& Event) { Events.Add(MoveTemp(Event)); }, [] { return false; });
    Backend->LoadModel({}, FGuid::NewGuid());
    FLocalLLMCharacterProfile Ada, Taro;
    Ada.CharacterId = TEXT("Ada"); Taro.CharacterId = TEXT("Taro");
    const FGuid A = FGuid::NewGuid(), B = FGuid::NewGuid(), Request = FGuid::NewGuid();
    Backend->CreateSession(A, Ada, FGuid::NewGuid());
    Backend->CreateSession(B, Taro, FGuid::NewGuid());
    Events.Reset();
    Backend->PrepareDialogue(A, TEXT("Delivered sentence. UNHEARD_SUFFIX."), Request, true);
    TestEqual(TEXT("One draft event only"), Events.Num(), 1);
    const FLocalLLMDialoguePresentationState Draft = Events.Last().Presentation;
    TestTrue(TEXT("Scene direction is not a player message"), Draft.PlayerText.IsEmpty());
    TestEqual(TEXT("No generated line in history"), Draft.StoredMessageCount, 0);
    TestTrue(TEXT("Scene source is explicit"), Draft.bSceneDirection);
    const FString Spoken = TEXT("Mock response: Delivered sentence.");
    Events.Reset();
    Backend->ReportDialoguePresentation(A, Request, Spoken.Len(), ELocalLLMDialoguePresentationStatus::Interrupted, FGuid::NewGuid());
    TestEqual(TEXT("Speaker stores only assistant history, not coordinator direction"), Events[0].Presentation.StoredMessageCount, 1);
    TestFalse(TEXT("Unheard suffix was discarded"), Events[0].Presentation.PresentedText.Contains(TEXT("UNHEARD_SUFFIX")));
    Backend->RecordDialogueObservation(B, Ada.CharacterId, Spoken, FGuid::NewGuid());
    TestEqual(TEXT("Observation emits no generation or auto-response"), Events.Last().Type, ELocalLLMEventType::DialogueObservationRecorded);
    Events.Reset();
    Backend->PrepareDialogue(B, TEXT("Reply to Ada."), FGuid::NewGuid(), true);
    TestEqual(TEXT("Listener gets one actually heard message"), Events.Last().Presentation.StoredMessageCount, 1);
    TestTrue(TEXT("Listener direction is not stored"), Events.Last().Presentation.PlayerText.IsEmpty());
    // A listener with a pending draft cannot receive new observations beneath its snapshot.
    Backend->RecordDialogueObservation(B, Ada.CharacterId, TEXT("New scene change"), FGuid::NewGuid());
    TestEqual(TEXT("Pending history mutation is rejected"), Events.Last().Type, ELocalLLMEventType::Error);
    Backend->ResetConversation(B, FGuid::NewGuid());
    Backend->RecordDialogueObservation(B, Taro.CharacterId, Spoken, FGuid::NewGuid());
    TestEqual(TEXT("Self observations are rejected"), Events.Last().Type, ELocalLLMEventType::Error);
    Backend->RecordDialogueObservation(B, Ada.CharacterId, TEXT(""), FGuid::NewGuid());
    TestEqual(TEXT("Empty observations are rejected"), Events.Last().Type, ELocalLLMEventType::Error);
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMGroupRouterTest,
    "LocalMultimodalLLM.GroupConversation.RouterBoundaries",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMGroupRouterTest::RunTest(const FString&)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Test world exists"), World)) return false;
    AActor* Manager = World->SpawnActor<AActor>();
    ULocalLLMConversationRouterComponent* Router = NewObject<ULocalLLMConversationRouterComponent>(Manager);
    Manager->AddInstanceComponent(Router);
    Router->RegisterComponent();
    auto MakeNpc = [&](FName Id)
    {
        AActor* Actor = World->SpawnActor<AActor>();
        auto* Character = NewObject<ULocalLLMCharacterComponent>(Actor);
        Character->CharacterSheet = NewObject<ULocalLLMCharacterSheet>();
        Character->CharacterSheet->Character.CharacterId = Id;
        Character->AssignConversationSession(FGuid::NewGuid(), true);
        Character->SpeechComponent = NewObject<ULocalLLMTextToSpeechComponent>(Actor);
        Router->Participants.Add(Character);
        return Character;
    };
    ULocalLLMCharacterComponent* Ada = MakeNpc(TEXT("Ada"));
    ULocalLLMCharacterComponent* Taro = MakeNpc(TEXT("Taro"));
    Router->GroupConversation.CharacterIds = { TEXT("Ada"), TEXT("Taro") };
    Router->GroupConversation.ConversationId = FGuid::NewGuid();
    Router->GroupConversation.CurrentSpeakerId = TEXT("Ada");
    Router->GroupConversation.MaximumTurns = 2;
    FString Reason;
    TestTrue(TEXT("Nearby embodied characters are eligible"), Router->ValidateGroupParticipants(Reason));
    Taro->HearingRadiusCentimeters = -1;
    TestFalse(TEXT("Mutual hearing is required"), Router->ValidateGroupParticipants(Reason));
    Taro->HearingRadiusCentimeters = 1400;
    Taro->bCanHear = false;
    TestFalse(TEXT("Cannot-hear character is rejected"), Router->ValidateGroupParticipants(Reason));
    Taro->bCanHear = true;
    Router->GroupConversation.bActive = true;
    Router->GroupConversation.CompletedTurns = 1;
    Router->GroupGenerationRequestId = FGuid::NewGuid();
    Router->GroupReceiptRequestId = FGuid::NewGuid();
    const auto OldVerbosity=LogLocalLLMConversationRouter.GetVerbosity();
    LogLocalLLMConversationRouter.SetVerbosity(ELogVerbosity::Warning);
    Router->LogGroupHandoffState();
    TestTrue(TEXT("Quiet logging does not build or retain a diagnostic snapshot"),Router->GroupDiagnosticSignature.IsEmpty());
    LogLocalLLMConversationRouter.SetVerbosity(ELogVerbosity::Verbose);
    Router->LogGroupHandoffState();
    TestTrue(TEXT("Snapshot exposes pending receipt blocker"),Router->GroupDiagnosticSignature.Contains(TEXT("wait=final presented-history receipt")));
    TestTrue(TEXT("Snapshot identifies the exact pending receipt"),Router->GroupDiagnosticSignature.Contains(Router->GroupReceiptRequestId.ToString()));
    TestEqual(TEXT("Logging does not advance conversation"),Router->GroupConversation.CompletedTurns,1);
    LogLocalLLMConversationRouter.SetVerbosity(OldVerbosity);
    FLocalLLMEvent Event;
    Event.Type = ELocalLLMEventType::DialoguePresentationUpdated;
    Event.Presentation.Status = ELocalLLMDialoguePresentationStatus::Completed;
    Event.Presentation.GenerationRequestId = FGuid::NewGuid();
    Event.RequestId = Router->GroupReceiptRequestId;
    Router->HandleSubsystemEvent(Event);
    TestEqual(TEXT("Stale generation cannot advance group"), Router->GroupConversation.CompletedTurns, 1);
    Event.Presentation.PresentedText = TEXT("Another round?");
    Event.Presentation.GenerationRequestId = Router->GroupGenerationRequestId;
    Router->HandleSubsystemEvent(Event);
    TestEqual(TEXT("Committed receipt advances exactly once"), Router->GroupConversation.CompletedTurns, 2);
    TestFalse(TEXT("Turn limit terminates group"), Router->GroupConversation.bActive);
    Router->HandleSubsystemEvent(Event);
    TestEqual(TEXT("Duplicate final receipt cannot advance stopped group"), Router->GroupConversation.CompletedTurns, 2);

    Router->GroupConversation.bActive = true;
    Router->FocusedRecipient = Ada;
    const FGuid GroupRequest = FGuid::NewGuid(), UnrelatedRequest = FGuid::NewGuid();
    Router->ActiveDialogueRequests.Add(Ada->GetSessionId(), GroupRequest);
    Router->ActiveDialogueRequests.Add(Taro->GetSessionId(), UnrelatedRequest);
    Router->InterruptCurrentDialogue();
    TestFalse(TEXT("Explicit player interruption ends group"), Router->GroupConversation.bActive);
    TestTrue(TEXT("Group request was cancelled"), Router->InterruptedRequests.Contains(GroupRequest));
    TestTrue(TEXT("Unrelated request remains owned"), Router->ActiveDialogueRequests.FindRef(Taro->GetSessionId()) == UnrelatedRequest);
    Router->GroupConversation.bActive = true;
    Router->GroupConversation.CharacterIds.Add(TEXT("DestroyedOrMissing"));
    Router->TickComponent(0.1f, LEVELTICK_All, nullptr);
    TestFalse(TEXT("Missing participant invalidates scheduler"), Router->GroupConversation.bActive);
    World->DestroyWorld(false);
    return !HasAnyErrors();
}
#endif
