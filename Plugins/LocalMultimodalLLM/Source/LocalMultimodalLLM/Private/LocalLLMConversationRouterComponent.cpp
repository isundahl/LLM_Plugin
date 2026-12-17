// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMConversationRouterComponent.h"
#include "Dialogue/LocalLLMConversationDiagnostics.h"
#include "Dialogue/LocalLLMSceneHandoff.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMCharacterSheet.h"
#include "LocalLLMMicrophoneComponent.h"
#include "LocalLLMSettings.h"
#include "LocalLLMSubsystem.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "LocalMultimodalLLMModule.h"
#include "Speech/LocalLLMSpeechTextUtils.h"
#include "Speech/LocalLLMSoftInterruption.h"
#include "Speech/LocalVoiceActivityDetector.h"

DEFINE_LOG_CATEGORY(LogLocalLLMConversationRouter);

ULocalLLMConversationRouterComponent::ULocalLLMConversationRouterComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickInterval = 0.1f;
    SoftInterruption = MakeShared<FLocalLLMSoftInterruptionDetector>();
}

void ULocalLLMConversationRouterComponent::BeginPlay()
{
    Super::BeginPlay();
    UGameInstance* GameInstance = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
    Subsystem = GameInstance ? GameInstance->GetSubsystem<ULocalLLMSubsystem>() : nullptr;
    ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get();
    if (!LocalSubsystem)
    {
        UE_LOG(LogLocalLLMConversationRouter, Error, TEXT("Local LLM subsystem is unavailable"));
        return;
    }

    LocalSubsystem->OnInternalEvent.AddUniqueDynamic(
        this, &ULocalLLMConversationRouterComponent::HandleSubsystemEvent);
    MicrophoneComponent = EnsureMicrophoneComponent();
    if (MicrophoneComponent)
    {
        MicrophoneComponent->OnUserSpeechCaptured.AddUniqueDynamic(
            this, &ULocalLLMConversationRouterComponent::HandleUserSpeechCaptured);
    }
    // The high-level router owns startup speech readiness, not a demo-only
    // Blueprint/coordinator. This never opens or records the microphone.
    const auto* Settings=GetDefault<ULocalLLMSettings>();
    bSpeechToTextReady=!Settings->SpeechToText.IsEnabled();
    if(Settings->SpeechToText.IsEnabled())
    {
        SpeechToTextPreloadStartedAt=FPlatformTime::Seconds();
        SpeechToTextPreloadRequest=LocalSubsystem->PreloadSpeechToText();
        UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Preloading conversation STT: provider=%s request=%s"),
            *Settings->SpeechToText.Provider.ToString(),*SpeechToTextPreloadRequest.ToString());
    }

    if (bAutoDiscoverCharacters) DiscoverCharacters();
    SetComponentTickEnabled(bAutoStartNearbyConversations);
    bModelReady = LocalSubsystem->IsModelLoaded();
    if (bModelReady)
    {
        if (WorldSheet) LocalSubsystem->SetSharedWorldFromSheet(WorldSheet);
        CreatePendingSessions();
    }
    else if (bLoadDefaultModelOnBeginPlay)
    {
        LocalSubsystem->LoadDefaultModel();
    }
}

void ULocalLLMConversationRouterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CancelAmbientEncounter();
    EndGroupConversation(TEXT("Router ended play"), true);
    for (ULocalLLMCharacterComponent* Character : Participants) InterruptCharacter(Character);
    if (MicrophoneComponent)
    {
        MicrophoneComponent->StopListening(false);
        MicrophoneComponent->CaptureFilter.Unbind();
        MicrophoneComponent->OnUserSpeechCaptured.RemoveDynamic(
            this, &ULocalLLMConversationRouterComponent::HandleUserSpeechCaptured);
    }
    if (ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get())
        LocalSubsystem->OnInternalEvent.RemoveDynamic(
            this, &ULocalLLMConversationRouterComponent::HandleSubsystemEvent);

    for (ULocalLLMCharacterComponent* Character : Participants)
        if (Character) Character->ClearConversationSession();
    Participants.Reset();
    ActiveDialogueRequests.Reset();
    PreparedSpeech.Reset();
    InterruptedRequests.Reset();
    FrozenRecipient = nullptr;
    FocusedRecipient = nullptr;
    SoftInterruptionTarget = nullptr;
    bRoutedPushToTalkHeld = false;
    Subsystem.Reset();
    Super::EndPlay(EndPlayReason);
}

bool ULocalLLMConversationRouterComponent::BeginRoutedPushToTalk()
{
    if(GroupConversation.bActive && bDirectedGroup && !BuildSceneRequest().bPlayerInHearingRange)
        EndGroupConversation(TEXT("Player started a separate conversation outside shared group hearing"),false);
    if(GroupConversation.bActive && bDirectedGroup)
    {
        // Capture session is only an STT carrier. The coordinator, not this index,
        // chooses the semantic responder after the transcript arrives.
        for(FName Id:GroupConversation.CharacterIds)
            if(auto* C=FindCharacterById(Id)) if(C->IsDialogueParticipantReady()) return BeginPushToTalkForParticipant(C);
        return false;
    }
    FLocalLLMDialogueParticipant Best;
    if (!FindBestRecipientFromView(Best))
    {
        OnNoRecipient.Broadcast();
        UE_LOG(LogLocalLLMConversationRouter, Display,
            TEXT("No dialogue recipient selected: %s"), *DescribeRecipientSelectionFailure());
        return false;
    }
    return BeginPushToTalkForParticipant(FindCharacterBySession(Best.SessionId));
}

void ULocalLLMConversationRouterComponent::EndRoutedPushToTalk()
{
    if(bRoutedPushToTalkHeld)
        NextAmbientScan=FMath::Max(NextAmbientScan,FPlatformTime::Seconds()+3.0);
    if (MicrophoneComponent) MicrophoneComponent->StopPushToTalkRecordingAndSubmit();
    // Stop drains the final capture blocks first so an utterance ending on release can still interrupt.
    bRoutedPushToTalkHeld = false;
    SoftInterruptionTarget = nullptr;
    SoftInterruption->Reset();
    if(GroupConversation.bActive && bDirectedGroup && ActiveSceneExecutionId.IsValid() && !SceneAudioCharacter.IsValid())
        ContinueScenePlan();
    if(GroupConversation.bActive && bDirectedGroup && bResumeSceneAfterRejectedCapture && bSceneCaptureRejected)
        RequestScenePlan();
    bResumeSceneAfterRejectedCapture=false; bSceneCaptureRejected=false;
}

bool ULocalLLMConversationRouterComponent::BeginPushToTalkForCharacter(const FName CharacterId)
{
    return BeginPushToTalkForParticipant(FindCharacterById(CharacterId),true);
}

ULocalLLMCharacterComponent* ULocalLLMConversationRouterComponent::CreateDialogueParticipant(
    AActor* CharacterActor, ULocalLLMCharacterSheet* CharacterSheet)
{
    if (!CharacterActor || !CharacterSheet) return nullptr;
    ULocalLLMCharacterComponent* Character =
        CharacterActor->FindComponentByClass<ULocalLLMCharacterComponent>();
    if (!Character)
    {
        Character = NewObject<ULocalLLMCharacterComponent>(CharacterActor,
            MakeUniqueObjectName(CharacterActor, ULocalLLMCharacterComponent::StaticClass(),
                TEXT("LocalLLMCharacter")));
        if (!Character) return nullptr;
        CharacterActor->AddInstanceComponent(Character);
        Character->CharacterSheet = CharacterSheet;
        Character->RegisterComponent();
    }
    else
    {
        Character->CharacterSheet = CharacterSheet;
    }
    RegisterDialogueParticipant(Character);
    return Character;
}

bool ULocalLLMConversationRouterComponent::RegisterDialogueParticipant(
    ULocalLLMCharacterComponent* Character)
{
    if (!Character || !Character->CharacterSheet || Character->GetWorld() != GetWorld()) return false;
    const FName CharacterId = Character->ResolveCharacterId();
    if (CharacterId.IsNone())
    {
        UE_LOG(LogLocalLLMConversationRouter, Warning,
            TEXT("Cannot register '%s': its Character Sheet needs CharacterId or DisplayName"),
            *GetNameSafe(Character->GetOwner()));
        return false;
    }

    for (ULocalLLMCharacterComponent* Existing : Participants)
    {
        if (Existing == Character) return true;
        if (Existing && Existing->ResolveCharacterId() == CharacterId)
        {
            UE_LOG(LogLocalLLMConversationRouter, Warning,
                TEXT("Cannot register duplicate Local LLM CharacterId '%s'"), *CharacterId.ToString());
            return false;
        }
    }

    Participants.Add(Character);
    Character->RegisterWithConversationRouter(this);
    if (bModelReady) CreateSessionFor(Character);
    return true;
}

bool ULocalLLMConversationRouterComponent::UnregisterDialogueParticipant(
    ULocalLLMCharacterComponent* Character)
{
    if (!Character) return false;
    if (GroupConversation.bActive && GroupConversation.CharacterIds.Contains(Character->ResolveCharacterId()))
        EndGroupConversation(TEXT("Group participant unregistered"), true);
    const int32 Removed = Participants.Remove(Character);
    if (Removed <= 0) return false;
    InterruptCharacter(Character);
    if (FrozenRecipient == Character) FrozenRecipient = nullptr;
    if (FocusedRecipient == Character) FocusedRecipient = nullptr;
    if (SoftInterruptionTarget == Character) SoftInterruptionTarget = nullptr;
    if (ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get())
        if (Character->GetSessionId().IsValid())
            LocalSubsystem->DestroyCharacterSession(Character->GetSessionId());
    Character->ClearConversationSession();
    return true;
}

bool ULocalLLMConversationRouterComponent::FindBestRecipientFromView(
    FLocalLLMDialogueParticipant& OutParticipant) const
{
    OutParticipant = {};
    FVector ViewLocation;
    FVector ViewForward;
    if (!GetAttentionView(ViewLocation, ViewForward)) return false;

    ULocalLLMCharacterComponent* Best = nullptr;
    float BestScore = -1.0f;
    float SecondScore = -1.0f;
    for (ULocalLLMCharacterComponent* Character : Participants)
    {
        if (!Character || !Character->bCanRespond || !Character->bCanHear ||
            !Character->IsDialogueParticipantReady()) continue;
        float Facing = 0.0f;
        float Proximity = 0.0f;
        float Distance = 0.0f;
        const float Score = ScoreParticipant(Character, ViewLocation, ViewForward,
            Facing, Proximity, Distance);
        if (Score > BestScore)
        {
            SecondScore = BestScore;
            BestScore = Score;
            Best = Character;
        }
        else if (Score > SecondScore)
        {
            SecondScore = Score;
        }
    }

    if (!Best || BestScore < MinimumRecipientScore ||
        (SecondScore >= 0.0f && BestScore - SecondScore < AmbiguityMargin))
        return false;
    OutParticipant = MakeParticipantInfo(Best);
    return true;
}

TArray<FLocalLLMDialogueParticipant>
ULocalLLMConversationRouterComponent::GetRegisteredParticipants() const
{
    TArray<FLocalLLMDialogueParticipant> Result;
    Result.Reserve(Participants.Num());
    for (const ULocalLLMCharacterComponent* Character : Participants)
        if (Character) Result.Add(MakeParticipantInfo(Character));
    return Result;
}

FLocalLLMDialogueParticipant ULocalLLMConversationRouterComponent::GetCurrentRecipient() const
{
    return FrozenRecipient ? MakeParticipantInfo(FrozenRecipient) : FLocalLLMDialogueParticipant();
}

ULocalLLMConversationRouterComponent* ULocalLLMConversationRouterComponent::FindRouterInWorld(
    const UWorld* World)
{
    if (!World) return nullptr;
    for (TActorIterator<AActor> It(const_cast<UWorld*>(World)); It; ++It)
        if (ULocalLLMConversationRouterComponent* Router =
            It->FindComponentByClass<ULocalLLMConversationRouterComponent>())
            return Router;
    return nullptr;
}

void ULocalLLMConversationRouterComponent::NotifyCharacterSpeechEvent(
    ULocalLLMCharacterComponent* Character, const FLocalLLMEvent& Event)
{
    if (!Character) return;
    const FGuid SessionId = Character->GetSessionId();
    const bool bProviderError = Event.Type == ELocalLLMEventType::Error && !Event.SessionId.IsValid();
    if (Event.SessionId != SessionId && !bProviderError) return;
    FPreparedSpeech* Pending = PreparedSpeech.Find(SessionId);
    if (!Pending || !Pending->bReady) return;
    if (Event.Type == ELocalLLMEventType::TextToSpeechStarted &&
        Pending->Segments.IsValidIndex(Pending->NextSegment) &&
        Event.Text == Pending->Segments[Pending->NextSegment])
    {
        Pending->SpeechRequestId = Event.RequestId;
    }
    else if (Event.Type == ELocalLLMEventType::TextToSpeechPlaybackCompleted &&
        Pending->SpeechRequestId == Event.RequestId &&
        Pending->SegmentEnds.IsValidIndex(Pending->NextSegment))
    {
        Pending->ConfirmedCharacters = Pending->SegmentEnds[Pending->NextSegment++];
        if (Pending->GroupConversationId.IsValid() && Pending->GroupConversationId == GroupConversation.ConversationId)
            RecordGroupSegment(Character, Pending->Segments[Pending->NextSegment - 1]);
        Pending->SpeechRequestId.Invalidate();
        if (bInterruptingDialogue) return;
        if (Pending->NextSegment >= Pending->Segments.Num())
            FinishPreparedSpeech(Event.SessionId, false);
        else
        {
            if (ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get())
                LocalSubsystem->ReportDialoguePresentation(Event.SessionId, Pending->GenerationRequestId,
                    Pending->ConfirmedCharacters, ELocalLLMDialoguePresentationStatus::Presenting);
            StartNextPreparedSegment(Character);
        }
    }
    else if ((Event.Type == ELocalLLMEventType::TextToSpeechCancelled || Event.Type == ELocalLLMEventType::Error) &&
        (Event.RequestId == Pending->SpeechRequestId || !Event.RequestId.IsValid() || bProviderError))
    {
        FinishPreparedSpeech(SessionId, true);
        if (ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent())
            Speech->ClearQueuedSpeech();
    }
}

bool ULocalLLMConversationRouterComponent::InterruptCurrentDialogue()
{
    if(GroupConversation.bActive && bDirectedGroup) {PauseDirectedGroupForPlayer();return true;}
    if (!FocusedRecipient) return false;
    InterruptCharacter(FocusedRecipient);
    return true;
}

void ULocalLLMConversationRouterComponent::InterruptCharacter(ULocalLLMCharacterComponent* Character)
{
    if (!Character) return;
    TGuardValue<bool> ChangingGroup(bChangingGroup, true);
    // Clear scheduler ownership before cancelling; synchronous provider callbacks cannot advance the group.
    if (IsCurrentGroupSession(Character->GetSessionId()))
    {
        if(bDirectedGroup) PauseDirectedGroupForPlayer();
        else EndGroupConversation(TEXT("Group interrupted"), false);
    }
    TGuardValue<bool> Interrupting(bInterruptingDialogue, true);
    const FGuid SessionId = Character->GetSessionId();
    ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent();
    // Flush complete segments without starting the next one during this boundary.
    if (Speech) Speech->RefreshSpeechPlaybackProgress();
    FGuid RequestId;
    ActiveDialogueRequests.RemoveAndCopyValue(SessionId, RequestId);
    if (RequestId.IsValid()) InterruptedRequests.Add(RequestId);
    FinishPreparedSpeech(SessionId, true);
    if (ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get())
        if (RequestId.IsValid()) LocalSubsystem->Cancel(RequestId);
    if (Speech) Speech->CancelSpeechSynthesis();
}

void ULocalLLMConversationRouterComponent::FinishPreparedSpeech(const FGuid& SessionId, const bool bInterrupted)
{
    FPreparedSpeech Pending;
    if (!PreparedSpeech.RemoveAndCopyValue(SessionId, Pending)) return;
    ActiveDialogueRequests.Remove(SessionId);
    if (ULocalLLMCharacterComponent* Character = FindCharacterBySession(SessionId))
        if (ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent())
            Speech->DiscardPrefetchedSentence(Pending.GenerationRequestId);
    if(Pending.bHeldForLookahead)
    {const bool Done=GroupLookahead.bParentComplete;DiscardGroupLookahead();if(Done && GroupConversation.bActive) PrepareNextGroupTurn();return;}
    if(Pending.bHeldForPlayerFloor)
    {
        // No renderer was started. Discard via the worker even if its ready
        // event is still in flight; do not manufacture an interruption receipt.
        if(SceneBackupRequestId==Pending.GenerationRequestId)
        {SceneBackupRequestId.Invalidate();SceneBackupSessionId.Invalidate();SceneBackupSnapshot={};}
        InterruptedRequests.Add(Pending.GenerationRequestId);
        if(Subsystem.IsValid()) Subsystem->Cancel(Pending.GenerationRequestId);
        return;
    }
    if (!Pending.bReady) return; // Active generation is finalized by request-scoped cancellation.
    if (ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get())
    {
        const FGuid ReceiptId = LocalSubsystem->ReportDialoguePresentation(SessionId, Pending.GenerationRequestId,
            bInterrupted ? Pending.ConfirmedCharacters : Pending.Text.Len(),
            bInterrupted ? (!Pending.bPresentationStarted && Pending.GroupConversationId.IsValid()
                ? ELocalLLMDialoguePresentationStatus::Discarded : ELocalLLMDialoguePresentationStatus::Interrupted)
                : ELocalLLMDialoguePresentationStatus::Completed);
        if(Pending.GroupConversationId.IsValid())
        {
            UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s final presentation receipt submitted generation=%s receipt=%s interrupted=%d confirmed_chars=%d/%d"),
                *Pending.GroupConversationId.ToString(),*Pending.GenerationRequestId.ToString(),*ReceiptId.ToString(),
                bInterrupted,bInterrupted?Pending.ConfirmedCharacters:Pending.Text.Len(),Pending.Text.Len());
        }
        if (IsCurrentGroupSession(SessionId))
        {
            if (bInterrupted) EndGroupConversation(TEXT("Group speech failed or was cancelled"), false);
            else GroupReceiptRequestId = ReceiptId; // Wait for worker history commit, not just audio drain.
        }
    }
}

void ULocalLLMConversationRouterComponent::StartNextPreparedSegment(ULocalLLMCharacterComponent* Character)
{
    if (!Character) return;
    if (IsCurrentGroupSession(Character->GetSessionId()))
    {
        FString Reason;
        if (!ValidateGroupParticipants(Reason)) { EndGroupConversation(Reason, true); return; }
        if(bDirectedGroup&&!LocalLLMSceneHandoff::CanStartAudio(SceneAudioCharacter.IsValid(),SceneAudioNotBefore,FPlatformTime::Seconds()))
        {
            const auto* Speech=Character->GetCharacterSpeechComponent();
            if(!Speech || !Speech->IsSceneSpeechHeld()) return;
        }
    }
    FPreparedSpeech* Pending = PreparedSpeech.Find(Character->GetSessionId());
    if (!Pending || !Pending->bReady) return;
    if (Pending->bHeldForPlayerFloor || Pending->bHeldForLookahead) return;
    if (!Pending->Segments.IsValidIndex(Pending->NextSegment))
    {
        FinishPreparedSpeech(Character->GetSessionId(), false);
        return;
    }
    // SpeakDialogue may synchronously broadcast Started/Error and invalidate Pending.
    const FString Text = Pending->Segments[Pending->NextSegment];
    if(!Pending->bPresentationStarted)
    {
        Pending->bPresentationStarted=true;
        if(Subsystem.IsValid()) Subsystem->ReportDialoguePresentation(Character->GetSessionId(),
            Pending->GenerationRequestId,0,ELocalLLMDialoguePresentationStatus::Presenting);
    }
    if (Pending->NextSegment == 0)
        if (ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent())
            Speech->ApprovePrefetchedSentence(Pending->GenerationRequestId, Text);
    if (!Character->SpeakDialogue(Text)) FinishPreparedSpeech(Character->GetSessionId(), true);
}

ULocalLLMMicrophoneComponent* ULocalLLMConversationRouterComponent::EnsureMicrophoneComponent()
{
    if (MicrophoneComponent) return MicrophoneComponent;
    AActor* Owner = GetOwner();
    if (!Owner) return nullptr;
    MicrophoneComponent = Owner->FindComponentByClass<ULocalLLMMicrophoneComponent>();
    if (!MicrophoneComponent)
    {
        MicrophoneComponent = NewObject<ULocalLLMMicrophoneComponent>(Owner,
            MakeUniqueObjectName(Owner, ULocalLLMMicrophoneComponent::StaticClass(),
                TEXT("LocalLLMConversationMicrophone")));
        if (!MicrophoneComponent) return nullptr;
        Owner->AddInstanceComponent(MicrophoneComponent);
        MicrophoneComponent->RegisterComponent();
    }
    // The router owns the final transcript boundary. Keeping microphone capture
    // transcription-only gives the generated dialogue a fresh request ID and
    // leaves one deterministic place for future name/alias routing.
    MicrophoneComponent->Config.bAutoSubmitTranscriptToConversation = false;
    MicrophoneComponent->OnInternalMicrophoneEvent.AddUniqueDynamic(this,&ULocalLLMConversationRouterComponent::HandleSceneMicrophoneEvent);
    MicrophoneComponent->CaptureFilter.BindUObject(this,
        &ULocalLLMConversationRouterComponent::FilterPushToTalkAudio);
    return MicrophoneComponent;
}

bool ULocalLLMConversationRouterComponent::FilterPushToTalkAudio(
    const TArray<float>& Samples, const int32 Rate, const int32 Channels)
{
    if (!bRoutedPushToTalkHeld || !bUseSoftInterruption || Rate <= 0 || Channels <= 0) return true;
    bool bEcho = false;
    // Include other registered NPCs, not only the frozen recipient. Never compare against future queued PCM.
    TArray<TObjectPtr<ULocalLLMCharacterComponent>> EchoCharacters = Participants;
    if (SoftInterruptionTarget) EchoCharacters.AddUnique(SoftInterruptionTarget);
    for (const ULocalLLMCharacterComponent* Character : EchoCharacters)
    {
        const ULocalLLMTextToSpeechComponent* Speech = Character ? Character->GetCharacterSpeechComponent() : nullptr;
        TArray<float> Reference;
        int32 ReferenceRate = 0, ReferenceChannels = 0;
        if (Speech && Speech->GetRecentSpeechPlaybackReference(Reference, ReferenceRate, ReferenceChannels) &&
            FLocalLLMSoftInterruptionDetector::IsPlaybackEcho(Samples, Rate, Channels,
                Reference, ReferenceRate, ReferenceChannels))
        {
            bEcho = true;
            break;
        }
    }
    // A held capture may span a speaker handoff. Interrupt the current group speaker, not an old turn.
    if (GroupConversation.bActive && bInterruptOnPushToTalk)
    {
        ULocalLLMCharacterComponent* Speaker = FindCharacterById(GroupConversation.CurrentSpeakerId);
        if (SoftInterruptionTarget != Speaker) SoftInterruption->Reset();
        SoftInterruptionTarget = Speaker;
    }
    if(GroupConversation.bActive && bDirectedGroup && bWaitingForScenePlayer && SceneBackupRequestId.IsValid())
    {
        const float Level=FLocalLLMVoiceActivityDetector::CalculateRmsDb(Samples.GetData(),Samples.Num());
        const float Seconds=static_cast<float>(Samples.Num())/(static_cast<double>(Rate)*Channels);
        if(SoftInterruption->Process(Level,Seconds,bEcho,InterruptionSensitivity,0.0f))
        {
            DiscardScenePlayerBackup();
            bSceneInputPending=true;
        }
    }
    ULocalLLMCharacterComponent* Target = SoftInterruptionTarget.Get();
    if (bInterruptOnPushToTalk && HasPendingReply(Target))
    {
        const float Level = FLocalLLMVoiceActivityDetector::CalculateRmsDb(Samples.GetData(), Samples.Num());
        const float Seconds = static_cast<float>(Samples.Num()) / (static_cast<double>(Rate) * Channels);
        if (SoftInterruption->Process(Level, Seconds, bEcho, InterruptionSensitivity,
            Target->ThoughtCompletionMotivation))
        {
            UE_LOG(LogLocalLLMConversationRouter, Display,
                TEXT("Soft interruption -> %s: sustained microphone activity %.1f dBFS (sensitivity %.2f, thought motivation %.2f)"),
                *Target->ResolveCharacterId().ToString(), Level, InterruptionSensitivity,
                Target->ThoughtCompletionMotivation);
            SoftInterruptionTarget = nullptr; // One cut-off per capture; never restart old output.
            InterruptCharacter(Target);
        }
    }
    return !bEcho; // Preserve capture timing with silence, but do not transcribe recognizable speaker bleed.
}

bool ULocalLLMConversationRouterComponent::HasPendingReply(const ULocalLLMCharacterComponent* Character) const
{
    if (!Character) return false;
    const ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent();
    return ActiveDialogueRequests.Contains(Character->GetSessionId()) ||
        PreparedSpeech.Contains(Character->GetSessionId()) ||
        (Speech && (Speech->IsSpeechSynthesisBusy() || Speech->IsSpeechPlaybackActive()));
}

void ULocalLLMConversationRouterComponent::DiscoverCharacters()
{
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        TInlineComponentArray<ULocalLLMCharacterComponent*> Components;
        It->GetComponents(Components);
        for (ULocalLLMCharacterComponent* Character : Components)
            if (Character && Character->bAutoRegister) RegisterDialogueParticipant(Character);
    }
}

void ULocalLLMConversationRouterComponent::CreatePendingSessions()
{
    for (ULocalLLMCharacterComponent* Character : Participants)
        CreateSessionFor(Character);
}

void ULocalLLMConversationRouterComponent::CreateSessionFor(ULocalLLMCharacterComponent* Character)
{
    ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get();
    if (!bModelReady || !LocalSubsystem || !Character || !Character->CharacterSheet ||
        Character->GetSessionId().IsValid()) return;
    const FGuid SessionId = LocalSubsystem->CreateCharacterSession(Character->CharacterSheet);
    Character->AssignConversationSession(SessionId, false);
    UE_LOG(LogLocalLLMConversationRouter, Display,
        TEXT("Created dialogue participant %s -> session %s"),
        *Character->ResolveCharacterId().ToString(),
        *SessionId.ToString(EGuidFormats::DigitsWithHyphensLower));
}

void ULocalLLMConversationRouterComponent::LogReadinessSummaryIfComplete() const
{
    if (!bModelReady || !bSpeechToTextReady || Participants.IsEmpty()) return;
    int32 ReadyParticipants = 0;
    int32 AutomaticSpeechRoutes = 0;
    for (const ULocalLLMCharacterComponent* Character : Participants)
    {
        if (!Character || !Character->IsDialogueParticipantReady()) continue;
        ++ReadyParticipants;
        if (bAutoQueueGeneratedSpeech && Character->bAutoSpeakGeneratedDialogue &&
            Character->GetCharacterSpeechComponent())
        {
            ++AutomaticSpeechRoutes;
        }
    }
    if (ReadyParticipants != Participants.Num()) return;

    const ULocalLLMSettings* Settings = GetDefault<ULocalLLMSettings>();
    const FName SpeechToTextProvider = Settings ? Settings->SpeechToText.Provider : NAME_None;
    UE_LOG(LogLocalLLMConversationRouter, Display,
        TEXT("Conversation system ready: model=ready, participants=%d/%d, STT=%s (preloaded or disabled), automatic TTS routes=%d/%d"),
        ReadyParticipants, Participants.Num(), *SpeechToTextProvider.ToString(),
        AutomaticSpeechRoutes, Participants.Num());
}

bool ULocalLLMConversationRouterComponent::BeginPushToTalkForParticipant(
    ULocalLLMCharacterComponent* Character, bool bExplicitTarget)
{
    if (!Character || (!Character->bCanRespond && !(GroupConversation.bActive && bDirectedGroup)) || !Character->IsDialogueParticipantReady())
        return false;
    ULocalLLMMicrophoneComponent* Microphone = EnsureMicrophoneComponent();
    if (!Microphone) return false;
    if (Microphone->IsListening()) return false; // Repeated Pressed cannot change a live capture's recipient.
    CancelAmbientEncounter();
    NextAmbientScan=FMath::Max(NextAmbientScan,FPlatformTime::Seconds()+3.0);
    bResumeSceneAfterRejectedCapture=GroupConversation.bActive && bDirectedGroup && (ScenePlanRequestId.IsValid() || ActiveSceneExecutionId.IsValid());
    bSceneCaptureRejected=false;
    if(bResumeSceneAfterRejectedCapture)
        PauseDirectedGroupForPlayer(); // Do not play a short reaction into the player's capture.

    SoftInterruption->Reset();
    SoftInterruptionTarget = bInterruptOnPushToTalk && bUseSoftInterruption
        ? (HasPendingReply(FocusedRecipient) ? FocusedRecipient.Get() : Character) : nullptr;
    if (bInterruptOnPushToTalk && !bUseSoftInterruption) InterruptCurrentDialogue();

    if (bUseSoftInterruption)
    {
        // Use device AEC when advertised; the software reference guard remains best-effort on speakers.
        Microphone->EnableSupportedEchoCancellation();
    }

    FrozenRecipient = Character;
    bFrozenRecipientExplicit = bExplicitTarget;
    // A silent soft press must not steal the still-speaking character's conversational focus.
    if (!bUseSoftInterruption || !FocusedRecipient) FocusedRecipient = Character;
    if (ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent())
    {
        if (Speech->Config.bPrewarmVoiceWhenSelected)
            Speech->PrewarmVoice(Character->ResolveCharacterId());
    }
    if(!(GroupConversation.bActive && bDirectedGroup)) OnPrimaryRecipientSelected.Broadcast(MakeParticipantInfo(Character));
    bRoutedPushToTalkHeld = true;
    if(GroupConversation.bActive) bSceneInputPending=true;
    const bool bStarted = Microphone->StartPushToTalkRecording(Character->GetSessionId());
    if (!bStarted)
    {
        FrozenRecipient = nullptr;
        SoftInterruptionTarget = nullptr;
        bRoutedPushToTalkHeld = false;
        bSceneInputPending=false;
        if(GroupConversation.bActive && bDirectedGroup && bResumeSceneAfterRejectedCapture) RequestScenePlan();
    }
    return bStarted;
}

bool ULocalLLMConversationRouterComponent::GetAttentionView(
    FVector& OutLocation, FVector& OutForward) const
{
    if (AttentionSourceActor)
    {
        OutLocation = AttentionSourceActor->GetActorLocation();
        OutForward = AttentionSourceActor->GetActorForwardVector().GetSafeNormal();
        return !OutForward.IsNearlyZero();
    }
    const UWorld* World = GetWorld();
    APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
    if (Controller)
    {
        FRotator ViewRotation;
        Controller->GetPlayerViewPoint(OutLocation, ViewRotation);
        OutForward = ViewRotation.Vector().GetSafeNormal();
    }
    else if (const AActor* Owner = GetOwner())
    {
        OutLocation = Owner->GetActorLocation();
        OutForward = Owner->GetActorForwardVector().GetSafeNormal();
    }
    else
    {
        return false;
    }
    return !OutForward.IsNearlyZero();
}

FString ULocalLLMConversationRouterComponent::DescribeRecipientSelectionFailure() const
{
    FVector ViewLocation;
    FVector ViewForward;
    if (!GetAttentionView(ViewLocation, ViewForward))
    {
        return TEXT("no valid attention viewpoint; set Attention Source Actor or ensure a local Player Controller exists");
    }
    if (Participants.IsEmpty())
    {
        return TEXT("no Local LLM Character components are registered; enable Auto Discover or register a participant");
    }

    TArray<FString> Details;
    float BestScore = -1.0f;
    float SecondScore = -1.0f;
    FString BestName;
    for (const ULocalLLMCharacterComponent* Character : Participants)
    {
        if (!Character)
        {
            Details.Add(TEXT("invalid participant component"));
            continue;
        }
        const FString Name = Character->ResolveDisplayName();
        if (!Character->bCanRespond)
        {
            Details.Add(FString::Printf(TEXT("%s cannot respond"), *Name));
            continue;
        }
        if (!Character->bCanHear)
        {
            Details.Add(FString::Printf(TEXT("%s cannot hear"), *Name));
            continue;
        }
        if (!Character->IsDialogueParticipantReady())
        {
            Details.Add(FString::Printf(TEXT("%s is not ready (session=%s)"), *Name,
                Character->GetSessionId().IsValid() ? TEXT("created") : TEXT("missing")));
            continue;
        }

        float Facing = 0.0f;
        float Proximity = 0.0f;
        float Distance = 0.0f;
        const float Score = ScoreParticipant(Character, ViewLocation, ViewForward,
            Facing, Proximity, Distance);
        if (Score < 0.0f)
        {
            Details.Add(FString::Printf(TEXT("%s is %.0f cm away (hearing radius %.0f cm)"),
                *Name, Distance, Character->HearingRadiusCentimeters));
            continue;
        }
        Details.Add(FString::Printf(TEXT("%s score %.2f (facing %.2f, proximity %.2f, distance %.0f cm)"),
            *Name, Score, Facing, Proximity, Distance));
        if (Score > BestScore)
        {
            SecondScore = BestScore;
            BestScore = Score;
            BestName = Name;
        }
        else if (Score > SecondScore)
        {
            SecondScore = Score;
        }
    }

    FString Reason;
    if (BestScore < 0.0f)
        Reason = TEXT("no ready participant is within hearing range");
    else if (BestScore < MinimumRecipientScore)
        Reason = FString::Printf(TEXT("best candidate %s scored %.2f below the %.2f minimum"),
            *BestName, BestScore, MinimumRecipientScore);
    else if (SecondScore >= 0.0f && BestScore - SecondScore < AmbiguityMargin)
        Reason = FString::Printf(TEXT("top candidates are ambiguous (%.2f vs %.2f; required margin %.2f)"),
            BestScore, SecondScore, AmbiguityMargin);
    else
        Reason = TEXT("selection changed before recording could start");

    return FString::Printf(TEXT("%s. %s"), *Reason, *FString::Join(Details, TEXT("; ")));
}

float ULocalLLMConversationRouterComponent::ScoreParticipant(
    const ULocalLLMCharacterComponent* Character, const FVector& ViewLocation,
    const FVector& ViewForward, float& OutFacing, float& OutProximity, float& OutDistance) const
{
    const AActor* Actor = Character ? Character->GetOwner() : nullptr;
    if (!Actor) return -1.0f;
    const FVector ToCharacter = Actor->GetActorLocation() - ViewLocation;
    OutDistance = ToCharacter.Size();
    const float Radius = FMath::Max(100.0f, Character->HearingRadiusCentimeters);
    if (OutDistance > Radius) return -1.0f;
    OutFacing = FMath::Clamp(FVector::DotProduct(ViewForward, ToCharacter.GetSafeNormal()), 0.0f, 1.0f);
    OutProximity = 1.0f - FMath::Clamp(OutDistance / Radius, 0.0f, 1.0f);
    const float Focus = Character == FocusedRecipient ? 1.0f : 0.0f;
    const float WeightTotal = FMath::Max(KINDA_SMALL_NUMBER,
        FacingWeight + ConversationFocusWeight + ProximityWeight);
    return FMath::Clamp((FacingWeight * OutFacing + ConversationFocusWeight * Focus +
        ProximityWeight * OutProximity) / WeightTotal, 0.0f, 1.0f);
}

FLocalLLMDialogueParticipant ULocalLLMConversationRouterComponent::MakeParticipantInfo(
    const ULocalLLMCharacterComponent* Character) const
{
    FLocalLLMDialogueParticipant Info;
    if (!Character) return Info;
    Info.CharacterActor = Character->GetOwner();
    Info.CharacterSheet = Character->CharacterSheet;
    Info.SessionId = Character->GetSessionId();
    Info.CharacterId = Character->ResolveCharacterId();
    Info.DisplayName = Character->ResolveDisplayName();
    Info.VoiceProfileId = Character->GetVoiceProfileId();
    Info.bReady = Character->IsDialogueParticipantReady();
    return Info;
}

ULocalLLMCharacterComponent* ULocalLLMConversationRouterComponent::FindCharacterBySession(
    const FGuid& SessionId) const
{
    for (ULocalLLMCharacterComponent* Character : Participants)
        if (Character && Character->GetSessionId() == SessionId) return Character;
    return nullptr;
}

ULocalLLMCharacterComponent* ULocalLLMConversationRouterComponent::FindCharacterById(
    const FName CharacterId) const
{
    for (ULocalLLMCharacterComponent* Character : Participants)
        if (Character && Character->ResolveCharacterId() == CharacterId) return Character;
    return nullptr;
}

void ULocalLLMConversationRouterComponent::BroadcastHearingEvents(const FString& Transcript)
{
    FVector ViewLocation;
    FVector ViewForward;
    if (!GetAttentionView(ViewLocation, ViewForward)) return;
    for (ULocalLLMCharacterComponent* Character : Participants)
    {
        if (!Character || !Character->bCanHear || !Character->IsDialogueParticipantReady()) continue;
        float Facing = 0.0f;
        float Proximity = 0.0f;
        float Distance = 0.0f;
        const float Score = ScoreParticipant(Character, ViewLocation, ViewForward,
            Facing, Proximity, Distance);
        if (Score < 0.0f) continue;
        FLocalLLMParticipantHeardDialogue Hearing;
        Hearing.Participant = MakeParticipantInfo(Character);
        Hearing.Transcript = Transcript;
        Hearing.Score = Score;
        Hearing.FacingScore = Facing;
        Hearing.ProximityScore = Proximity;
        Hearing.DistanceCentimeters = Distance;
        Hearing.bMayRespond = Character == FrozenRecipient;
        Hearing.Tier = Hearing.bMayRespond
            ? ELocalLLMConversationAttentionTier::PrimaryAddressee
            : (Character == FocusedRecipient
                ? ELocalLLMConversationAttentionTier::SecondaryParticipant
                : ELocalLLMConversationAttentionTier::Bystander);
        OnParticipantHeardDialogue.Broadcast(Hearing);
    }
}

static bool EndsInDeliveredQuestion(const FString& Spoken)
{
    bool bQuestion = false;
    for (int32 I = Spoken.Len()-1; I >= 0; --I)
    {
        const TCHAR C = Spoken[I];
        if (C == '?' || C == 0xff1f || C == 0x061f) bQuestion = true;
        else if (!FChar::IsWhitespace(C) && !FCString::Strchr(TEXT("\"'!.)]}\u2019\u201d\u300d"), C))
            return bQuestion;
    }
    return false; // Empty or punctuation only.
}

void ULocalLLMConversationRouterComponent::HandleSubsystemEvent(const FLocalLLMEvent& Event)
{
    if(SpeechToTextPreloadRequest.IsValid() && Event.RequestId==SpeechToTextPreloadRequest)
    {
        if(Event.Type==ELocalLLMEventType::SpeechToTextReady)
        {
            bSpeechToTextReady=true;SpeechToTextPreloadRequest.Invalidate();
            UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Conversation STT preloaded: %s (startup queue/load/warmup %.0f ms)"),
                *Event.SpeechToTextProvider.ToString(),(FPlatformTime::Seconds()-SpeechToTextPreloadStartedAt)*1000);
            LogReadinessSummaryIfComplete();return;
        }
        if(Event.Type==ELocalLLMEventType::Error)
        {
            bSpeechToTextReady=false;SpeechToTextPreloadRequest.Invalidate();
            UE_LOG(LogLocalLLMConversationRouter,Warning,TEXT("Conversation STT preload failed; not speech-ready: %s"),*Event.Text);
            return;
        }
    }
    if(HandleAmbientEncounterEvent(Event) || HandleGroupLookaheadEvent(Event)) return;
    if(SceneBackupRequestId.IsValid() && Event.RequestId==SceneBackupRequestId &&
        (Event.Type==ELocalLLMEventType::Error || Event.Type==ELocalLLMEventType::TurnCompleted ||
         (Event.Type==ELocalLLMEventType::DialoguePresentationUpdated &&
          Event.Presentation.Status==ELocalLLMDialoguePresentationStatus::Discarded)))
        DiscardScenePlayerBackup(); // Backup failure leaves the player's floor open.
    if(Event.Type==ELocalLLMEventType::ScenePlanReady) {HandleScenePlan(Event);return;}
    if(GroupConversation.bActive && bDirectedGroup && Event.Type==ELocalLLMEventType::Error && Event.RequestId==ScenePlanRequestId)
    {EndGroupConversation(TEXT("Model scene decision failed: ")+Event.Text,true);return;}
    if (GroupConversation.bActive)
    {
        if (Event.Type == ELocalLLMEventType::DialoguePresentationUpdated &&
            GroupGenerationRequestId.IsValid() && GroupReceiptRequestId.IsValid() &&
            Event.Presentation.GenerationRequestId == GroupGenerationRequestId &&
            Event.RequestId == GroupReceiptRequestId &&
            Event.Presentation.Status == ELocalLLMDialoguePresentationStatus::Completed)
        {
            ++GroupConversation.CompletedTurns;
            UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s final presentation receipt acknowledged generation=%s receipt=%s completed_turns=%d/%d"),
                *GroupConversation.ConversationId.ToString(),*Event.Presentation.GenerationRequestId.ToString(),*Event.RequestId.ToString(),
                GroupConversation.CompletedTurns,GroupConversation.MaximumTurns);
            GroupReceiptRequestId.Invalidate();
            GroupGenerationRequestId.Invalidate();bGroupNextTurnPending=true;
            const bool bExpected=GroupLookahead.Parent.IsSet() && GroupLookahead.Parent.GenerationRequestId==Event.Presentation.GenerationRequestId;
            if(bExpected) {GroupLookahead.bParentComplete=true;GroupGenerationRequestId.Invalidate();}
            // Only a delivered question can earn one more floor decision. Never
            // extend a single greeting, a legacy schedule, or the absolute cap.
            if (bDirectedGroup && !GroupLimitBeforeClosure && !bRoutedPushToTalkHeld && !bSceneInputPending &&
                GroupConversation.CompletedTurns == GroupConversation.MaximumTurns &&
                GroupConversation.MaximumTurns > 1 && GroupConversation.MaximumTurns < 12 &&
                EndsInDeliveredQuestion(Event.Presentation.PresentedText))
            {
                GroupLimitBeforeClosure = GroupConversation.MaximumTurns;
                ++GroupConversation.MaximumTurns;
                UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s final delivered question; allowing one closing decision (limit %d)"),
                    *GroupConversation.ConversationId.ToString(),GroupConversation.MaximumTurns);
            }
            if (GroupConversation.CompletedTurns >= GroupConversation.MaximumTurns)
                IdleGroupExchange(TEXT("Autonomous turn limit reached"));
            else if(bExpected) AdvanceGroupLookahead();
            else PrepareNextGroupTurn();
        }
        else if ((Event.Type == ELocalLLMEventType::Error &&
            (Event.RequestId == GroupGenerationRequestId || Event.RequestId == GroupReceiptRequestId)) ||
            (Event.Type == ELocalLLMEventType::TurnCompleted && Event.RequestId == GroupGenerationRequestId &&
                !GroupReceiptRequestId.IsValid()) ||
            (Event.Type == ELocalLLMEventType::DialoguePresentationUpdated &&
             Event.Presentation.GenerationRequestId == GroupGenerationRequestId &&
             Event.Presentation.Status == ELocalLLMDialoguePresentationStatus::Interrupted) ||
            Event.Type == ELocalLLMEventType::ModelLoaded || Event.Type == ELocalLLMEventType::ModelUnloaded ||
            Event.Type == ELocalLLMEventType::SessionDestroyed ||
            Event.Type == ELocalLLMEventType::ConversationTurnUndone ||
            (Event.Type == ELocalLLMEventType::SessionCreated && Event.Text.StartsWith(TEXT("Character session updated"))) ||
            (Event.Type == ELocalLLMEventType::TurnCompleted &&
                (Event.Text == TEXT("Conversation reset") || Event.Text == TEXT("Shared world context updated") ||
                 Event.Text.StartsWith(TEXT("Tool registry updated")))))
        {
            EndGroupConversation(TEXT("Group context changed or request failed: ") + Event.Text, true);
        }
    }
    if (Event.Type == ELocalLLMEventType::ModelLoaded)
    {
        bModelReady = true;
        if (ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get())
            if (WorldSheet) LocalSubsystem->SetSharedWorldFromSheet(WorldSheet);
        CreatePendingSessions();
        return;
    }
    if (Event.Type == ELocalLLMEventType::ModelUnloaded)
    {
        for (ULocalLLMCharacterComponent* Character : Participants) InterruptCharacter(Character);
        ActiveDialogueRequests.Reset();
        PreparedSpeech.Reset();
        InterruptedRequests.Reset();
        bModelReady = false;
        for (ULocalLLMCharacterComponent* Character : Participants)
            if (Character) Character->SetConversationSessionReady(false);
        return;
    }
    if (Event.Type == ELocalLLMEventType::SessionCreated)
    {
        if (ULocalLLMCharacterComponent* Character = FindCharacterBySession(Event.SessionId))
        {
            Character->SetConversationSessionReady(true);
            OnParticipantReady.Broadcast(MakeParticipantInfo(Character));
            LogReadinessSummaryIfComplete();
        }
        return;
    }
    if (Event.Type == ELocalLLMEventType::ConversationTurnUndone ||
        (Event.Type == ELocalLLMEventType::TurnCompleted && Event.Text == TEXT("Conversation reset")))
    {
        // Backend reset/undo already discarded the ledger; do not send a final receipt.
        PreparedSpeech.Remove(Event.SessionId);
        FGuid RequestId;
        ActiveDialogueRequests.RemoveAndCopyValue(Event.SessionId, RequestId);
        InterruptedRequests.Remove(RequestId);
        if (ULocalLLMCharacterComponent* Character = FindCharacterBySession(Event.SessionId))
            if (ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent())
                Speech->CancelSpeechSynthesis();
        return;
    }
    if (Event.Type == ELocalLLMEventType::DialoguePresentationUpdated &&
        (Event.Presentation.Status == ELocalLLMDialoguePresentationStatus::Interrupted ||
         Event.Presentation.Status == ELocalLLMDialoguePresentationStatus::Discarded ||
         Event.Presentation.Status == ELocalLLMDialoguePresentationStatus::Completed))
    {
        const FPreparedSpeech* Pending = PreparedSpeech.Find(Event.SessionId);
        if (Pending && Pending->GenerationRequestId == Event.Presentation.GenerationRequestId)
        {
            // World/character/tool changes can finalize the ledger outside this router.
            PreparedSpeech.Remove(Event.SessionId);
            ActiveDialogueRequests.Remove(Event.SessionId);
            InterruptedRequests.Add(Event.Presentation.GenerationRequestId);
            if (ULocalLLMCharacterComponent* Character = FindCharacterBySession(Event.SessionId))
                if (ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent())
                    Speech->CancelSpeechSynthesis();
        }
        return;
    }
    if (Event.Type == ELocalLLMEventType::TurnCompleted || Event.Type == ELocalLLMEventType::Error)
    {
        InterruptedRequests.Remove(Event.RequestId);
        for (auto It = ActiveDialogueRequests.CreateIterator(); It; ++It)
        {
            if (It.Value() != Event.RequestId) continue;
            if (ULocalLLMCharacterComponent* Character = FindCharacterBySession(It.Key()))
                if (ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent())
                    Speech->DiscardPrefetchedSentence(Event.RequestId);
            PreparedSpeech.Remove(It.Key());
            It.RemoveCurrent();
        }
    }
    if (InterruptedRequests.Contains(Event.RequestId)) return;
    if (Event.Type == ELocalLLMEventType::DialogueFirstSentenceCandidate)
    {
        const FPreparedSpeech* Pending = PreparedSpeech.Find(Event.SessionId);
        if (!bPrefetchFirstApprovedSentence || !bAutoQueueGeneratedSpeech || !Pending || Pending->bReady ||
            Pending->GenerationRequestId != Event.RequestId || Pending->bHeldForPlayerFloor || Pending->bHeldForLookahead ||
            bRoutedPushToTalkHeld || bSceneInputPending) return;
        if (ULocalLLMCharacterComponent* Character = FindCharacterBySession(Event.SessionId))
            if (Character->bAutoSpeakGeneratedDialogue)
                if (ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent())
                {
                    FLocalLLMTextToSpeechRequest Request;
                    Request.Text = Event.Text;
                    Request.VoiceId = Character->GetVoiceProfileId();
                    Speech->PrefetchDialogueSentence(Event.RequestId, Event.SessionId, Event.CharacterId, MoveTemp(Request));
                }
        return;
    }
    if (Event.Type == ELocalLLMEventType::DialoguePrepared)
    {
        ULocalLLMCharacterComponent* Character = FindCharacterBySession(Event.SessionId);
        FPreparedSpeech* Pending = PreparedSpeech.Find(Event.SessionId);
        if (!Character || !Pending || Pending->GenerationRequestId != Event.RequestId) return;
        ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent();
        Pending->bReady = true;
        Pending->Text = Event.Presentation.GeneratedText;
        if (Pending->GroupConversationId.IsValid() && Pending->Text.TrimStartAndEnd().IsEmpty())
        {
            FinishPreparedSpeech(Event.SessionId, true);
            return;
        }
        if (!Speech || !bAutoQueueGeneratedSpeech || !Character->bAutoSpeakGeneratedDialogue)
        {
            FinishPreparedSpeech(Event.SessionId, true);
            return;
        }
        Pending->Segments = LocalLLMSpeechTextUtils::SplitQueuedSpeech(Pending->Text,
            Speech->Config.MaxQueuedSegmentCharacters, Speech->Config.PreferredQueuedSplitFraction);
        if(Pending->GroupConversationId.IsValid())
        {
            UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s reply prepared speaker=%s request=%s chars=%d segments=%d held_for_lookahead=%d held_for_Player=%d (not yet heard)"),
                *Pending->GroupConversationId.ToString(),*Event.CharacterId.ToString(),*Event.RequestId.ToString(),Pending->Text.Len(),
                Pending->Segments.Num(),Pending->bHeldForLookahead,Pending->bHeldForPlayerFloor);
        }
        int32 SearchFrom = 0;
        for (const FString& Segment : Pending->Segments)
        {
            const int32 Start = Pending->Text.Find(Segment, ESearchCase::CaseSensitive, ESearchDir::FromStart, SearchFrom);
            if (Start == INDEX_NONE)
            {
                FinishPreparedSpeech(Event.SessionId, true);
                return;
            }
            SearchFrom = Start + Segment.Len();
            Pending->SegmentEnds.Add(SearchFrom);
        }
        if(Pending->bHeldForPlayerFloor)
        {
            TryReleaseScenePlayerBackup(FPlatformTime::Seconds());
            return;
        }
        if(Pending->bHeldForLookahead) {AdvanceGroupLookahead();return;}
        const FString ReadyText=Pending->Text;
        OnCharacterText.Broadcast(Event.RequestId, Event.SessionId, Event.CharacterId, ReadyText);
        const auto* Current=PreparedSpeech.Find(Event.SessionId);
        if(Current && Current->GenerationRequestId==Event.RequestId)
        {BeginGroupLookahead(Event.SessionId,*Current);StartNextPreparedSegment(Character);}
        return;
    }
    if (Event.Type == ELocalLLMEventType::TextDelta)
    {
        if (Event.Text.TrimStartAndEnd().IsEmpty()) return;
        if (ULocalLLMCharacterComponent* Character = FindCharacterBySession(Event.SessionId))
        {
            UE_LOG(LogLocalLLMConversationRouter, Display,
                TEXT("Dialogue output %s: %s"),
                *Character->ResolveDisplayName(), *Event.Text);
            OnCharacterText.Broadcast(Event.RequestId, Event.SessionId, Event.CharacterId, Event.Text);
            if (bAutoQueueGeneratedSpeech && Character->bAutoSpeakGeneratedDialogue &&
                !Character->SpeakDialogue(Event.Text))
            {
                const ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent();
                UE_LOG(LogLocalLLMConversationRouter, Warning,
                    TEXT("Could not queue generated speech for %s (session_valid=%s, provider=%s). "
                         "Check the character's Auto Speak setting and Project Settings > Local Multimodal LLM > Text To Speech."),
                    *Character->ResolveDisplayName(),
                    Character->GetSessionId().IsValid() ? TEXT("true") : TEXT("false"),
                    Speech ? *Speech->Config.Provider.ToString() : TEXT("no speech component"));
            }
        }
    }
}

ULocalLLMCharacterComponent* ULocalLLMConversationRouterComponent::ResolveDirectTranscriptRecipient(
    const FString& Transcript, ULocalLLMCharacterComponent* Fallback) const
{
    if(bFrozenRecipientExplicit) return Fallback;
    // A clear, punctuated vocative can override the capture carrier. Ordinary
    // mentions, ambiguous names, and approximate STT matches are not inferred.
    FString Leading;
    if(Transcript.Split(TEXT(","),&Leading,nullptr))
    {
        Leading.TrimStartAndEndInline();
        if(Leading.StartsWith(TEXT("Hey "))) Leading.RightChopInline(4);
    }
    FString Trailing;
    int32 LastComma=INDEX_NONE;
    if(Transcript.EndsWith(TEXT("?")) && Transcript.FindLastChar(TEXT(','),LastComma))
        Trailing=Transcript.Mid(LastComma+1,Transcript.Len()-LastComma-2).TrimStartAndEnd();
    auto Matches=[&](const FString& Name)
    {
        return !Name.IsEmpty() && ((!Leading.IsEmpty() && Name.Equals(Leading,ESearchCase::IgnoreCase)) ||
            (!Trailing.IsEmpty() && Name.Equals(Trailing,ESearchCase::IgnoreCase)));
    };
    ULocalLLMCharacterComponent* Named=nullptr;
    for(ULocalLLMCharacterComponent* Character : Participants)
    {
        if(!Character || !(Matches(Character->ResolveDisplayName()) || Matches(Character->ResolveCharacterId().ToString()))) continue;
        if(Named && Named!=Character) return nullptr;
        Named=Character;
    }
    if(!Named) return Fallback;
    FVector ViewLocation,ViewForward;
    float Facing=0,Proximity=0,Distance=0;
    return Named->bCanHear && Named->bCanRespond && Named->IsDialogueParticipantReady() &&
        GetAttentionView(ViewLocation,ViewForward) &&
        ScoreParticipant(Named,ViewLocation,ViewForward,Facing,Proximity,Distance)>=0.0f ? Named : nullptr;
}

void ULocalLLMConversationRouterComponent::HandleUserSpeechCaptured(
    const FString& RawTranscript, float, float, float)
{
    FString Transcript = RawTranscript;
    Transcript.TrimStartAndEndInline();
    ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get();
    ULocalLLMCharacterComponent* Recipient = FrozenRecipient.Get();
    if (!LocalSubsystem || !Recipient || !Recipient->IsDialogueParticipantReady() ||
        Transcript.IsEmpty())
    {
        UE_LOG(LogLocalLLMConversationRouter, Warning,
            TEXT("Final transcript could not be routed because its frozen recipient is no longer ready"));
        OnNoRecipient.Broadcast();
        return;
    }

    if(GroupConversation.bActive && bDirectedGroup)
    {
        if(!SubmitScenePlayerText(Transcript))
        {
            UE_LOG(LogLocalLLMConversationRouter,Warning,TEXT("Scene player input rejected: participants must all hear this shared exchange; NPC exchange resumes without sharing the rejected input"));
            bSceneInputPending=false;SceneInputRequestId.Invalidate();
            RequestScenePlan();
        }
        return;
    }
    Recipient=ResolveDirectTranscriptRecipient(Transcript,Recipient);
    if(!Recipient)
    {
        UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Named direct recipient is ambiguous or unable to hear/respond"));
        OnNoRecipient.Broadcast();
        return;
    }
    if(Recipient!=FrozenRecipient)
    {
        FrozenRecipient=Recipient;
        OnPrimaryRecipientSelected.Broadcast(MakeParticipantInfo(Recipient));
    }
    EndGroupConversation(TEXT("Player took the conversation floor"), true);
    BroadcastHearingEvents(Transcript);
    FocusedRecipient = Recipient; // Move focus only when actual player input has been accepted.
    const FGuid SessionId = Recipient->GetSessionId();
    // A previous turn may still be pending if capture was started outside the router.
    if (HasPendingReply(Recipient))
    {
        if (bInterruptOnPushToTalk) InterruptCharacter(Recipient);
        else if (PreparedSpeech.Contains(SessionId))
        {
            UE_LOG(LogLocalLLMConversationRouter, Warning,
                TEXT("Prepared dialogue is still pending; finish it or enable Interrupt On Push To Talk before submitting another turn"));
            return;
        }
    }
    const FGuid RequestId = bUsePresentationAwareDialogue
        ? LocalSubsystem->PrepareDialogueForSession(SessionId, Transcript)
        : LocalSubsystem->SubmitTextForSession(SessionId, Transcript);
    if (RequestId.IsValid())
    {
        ActiveDialogueRequests.Add(SessionId, RequestId);
        if (bUsePresentationAwareDialogue)
        {
            FPreparedSpeech Pending;
            Pending.GenerationRequestId = RequestId;
            PreparedSpeech.Add(SessionId, MoveTemp(Pending));
        }
    }
    UE_LOG(LogLocalLLMConversationRouter, Display,
        TEXT("Player transcript -> %s (request %s): %s"),
        *Recipient->ResolveDisplayName(),
        *RequestId.ToString(EGuidFormats::DigitsWithHyphensLower),
        *Transcript);
}
