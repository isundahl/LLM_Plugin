// Copyright 2026 Ian Sundahl, Volley Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMConversationRouterComponent.h"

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

DEFINE_LOG_CATEGORY(LogLocalLLMConversationRouter);

ULocalLLMConversationRouterComponent::ULocalLLMConversationRouterComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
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

    if (bAutoDiscoverCharacters) DiscoverCharacters();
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
    if (MicrophoneComponent)
    {
        MicrophoneComponent->StopListening(false);
        MicrophoneComponent->OnUserSpeechCaptured.RemoveDynamic(
            this, &ULocalLLMConversationRouterComponent::HandleUserSpeechCaptured);
    }
    if (ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get())
        LocalSubsystem->OnInternalEvent.RemoveDynamic(
            this, &ULocalLLMConversationRouterComponent::HandleSubsystemEvent);

    for (ULocalLLMCharacterComponent* Character : Participants)
        if (Character) Character->ClearConversationSession();
    Participants.Reset();
    FrozenRecipient = nullptr;
    FocusedRecipient = nullptr;
    Subsystem.Reset();
    Super::EndPlay(EndPlayReason);
}

bool ULocalLLMConversationRouterComponent::BeginRoutedPushToTalk()
{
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
    if (MicrophoneComponent) MicrophoneComponent->StopPushToTalkRecordingAndSubmit();
}

bool ULocalLLMConversationRouterComponent::BeginPushToTalkForCharacter(const FName CharacterId)
{
    return BeginPushToTalkForParticipant(FindCharacterById(CharacterId));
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
    const int32 Removed = Participants.Remove(Character);
    if (Removed <= 0) return false;
    if (FrozenRecipient == Character) FrozenRecipient = nullptr;
    if (FocusedRecipient == Character) FocusedRecipient = nullptr;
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
    ULocalLLMCharacterComponent*, const FLocalLLMEvent&)
{
    // Reserved for centralized interruption/ducking policy. Character-attached
    // TTS already owns playback and shares its provider runtime automatically.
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
    return MicrophoneComponent;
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
    if (!bModelReady || Participants.IsEmpty()) return;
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
        TEXT("Conversation system ready: model=ready, participants=%d/%d, STT=%s (loads on first use), automatic TTS routes=%d/%d"),
        ReadyParticipants, Participants.Num(), *SpeechToTextProvider.ToString(),
        AutomaticSpeechRoutes, Participants.Num());
}

bool ULocalLLMConversationRouterComponent::BeginPushToTalkForParticipant(
    ULocalLLMCharacterComponent* Character)
{
    if (!Character || !Character->bCanRespond || !Character->IsDialogueParticipantReady())
        return false;
    ULocalLLMMicrophoneComponent* Microphone = EnsureMicrophoneComponent();
    if (!Microphone) return false;

    FrozenRecipient = Character;
    FocusedRecipient = Character;
    if (ULocalLLMTextToSpeechComponent* Speech = Character->GetCharacterSpeechComponent())
    {
        if (Speech->Config.bPrewarmVoiceWhenSelected)
            Speech->PrewarmVoice(Character->ResolveCharacterId());
    }
    OnPrimaryRecipientSelected.Broadcast(MakeParticipantInfo(Character));
    const bool bStarted = Microphone->StartPushToTalkRecording(Character->GetSessionId());
    if (!bStarted) FrozenRecipient = nullptr;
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

void ULocalLLMConversationRouterComponent::HandleSubsystemEvent(const FLocalLLMEvent& Event)
{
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

    BroadcastHearingEvents(Transcript);
    const FGuid RequestId = LocalSubsystem->SubmitTextForSession(
        Recipient->GetSessionId(), Transcript);
    UE_LOG(LogLocalLLMConversationRouter, Display,
        TEXT("Player transcript -> %s (request %s): %s"),
        *Recipient->ResolveDisplayName(),
        *RequestId.ToString(EGuidFormats::DigitsWithHyphensLower),
        *Transcript);
}
