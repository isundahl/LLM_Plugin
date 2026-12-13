// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMCharacterComponent.h"

#include "GameFramework/Actor.h"
#include "LocalLLMCharacterSheet.h"
#include "LocalLLMConversationRouterComponent.h"
#include "LocalLLMSettings.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "LocalMultimodalLLMModule.h"

DEFINE_LOG_CATEGORY(LogLocalLLMCharacter);

ULocalLLMCharacterComponent::ULocalLLMCharacterComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void ULocalLLMCharacterComponent::BeginPlay()
{
    Super::BeginPlay();
    if (bAutoSpeakGeneratedDialogue) EnsureSpeechComponent();
    if (bAutoRegister) FindAndRegisterWithRouter();
}

void ULocalLLMCharacterComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CancelSceneReaction();
    UnregisterFromConversationRouter();
    Super::EndPlay(EndPlayReason);
}

FString ULocalLLMCharacterComponent::GetVoiceProfileId() const
{
    return CharacterSheet ? CharacterSheet->Character.VoiceProfileId : FString();
}

FName ULocalLLMCharacterComponent::ResolveCharacterId() const
{
    if (!CharacterSheet) return NAME_None;
    if (!CharacterSheet->Character.CharacterId.IsNone()) return CharacterSheet->Character.CharacterId;
    return FName(*CharacterSheet->Character.DisplayName);
}

FString ULocalLLMCharacterComponent::ResolveDisplayName() const
{
    if (!CharacterSheet) return FString();
    return CharacterSheet->Character.DisplayName.IsEmpty()
        ? ResolveCharacterId().ToString()
        : CharacterSheet->Character.DisplayName;
}

bool ULocalLLMCharacterComponent::RegisterWithConversationRouter(
    ULocalLLMConversationRouterComponent* Router)
{
    if (!Router || !CharacterSheet)
    {
        UE_LOG(LogLocalLLMCharacter, Warning,
            TEXT("Cannot register Local LLM Character '%s': assign a Character Sheet and a Conversation Router"),
            *GetNameSafe(GetOwner()));
        return false;
    }
    if (ConversationRouter && ConversationRouter != Router)
        ConversationRouter->UnregisterDialogueParticipant(this);
    ConversationRouter = Router;
    return Router->RegisterDialogueParticipant(this);
}

void ULocalLLMCharacterComponent::UnregisterFromConversationRouter()
{
    if (ULocalLLMConversationRouterComponent* Router = ConversationRouter.Get())
        Router->UnregisterDialogueParticipant(this);
    ConversationRouter = nullptr;
}

bool ULocalLLMCharacterComponent::SpeakDialogue(const FString& Text)
{
    // This is also the explicit/manual speech path. Automatic routing checks
    // bAutoSpeakGeneratedDialogue before it calls us, so disabling automatic
    // speech must not disable an intentional Blueprint/C++ call.
    if (Text.TrimStartAndEnd().IsEmpty() || !SessionId.IsValid())
        return false;
    ULocalLLMTextToSpeechComponent* Tts = EnsureSpeechComponent();
    if (!Tts) return false;

    FLocalLLMTextToSpeechRequest Request;
    Request.Text = Text;
    Request.VoiceId = GetVoiceProfileId();
    return Tts->QueueSpeech(MoveTemp(Request), SessionId, ResolveCharacterId());
}

void ULocalLLMCharacterComponent::AssignConversationSession(const FGuid& InSessionId, const bool bReady)
{
    SessionId = InSessionId;
    bSessionReady = bReady;
}

void ULocalLLMCharacterComponent::SetConversationSessionReady(const bool bReady)
{
    bSessionReady = SessionId.IsValid() && bReady;
}

void ULocalLLMCharacterComponent::ClearConversationSession()
{
    SessionId.Invalidate();
    bSessionReady = false;
}

void ULocalLLMCharacterComponent::FindAndRegisterWithRouter()
{
    if (ULocalLLMConversationRouterComponent* Router =
        ULocalLLMConversationRouterComponent::FindRouterInWorld(GetWorld()))
    {
        RegisterWithConversationRouter(Router);
    }
    else
    {
        UE_LOG(LogLocalLLMCharacter, Verbose,
            TEXT("Local LLM Character '%s' is waiting for a Conversation Router"), *GetNameSafe(GetOwner()));
    }
}

ULocalLLMTextToSpeechComponent* ULocalLLMCharacterComponent::EnsureSpeechComponent()
{
    if (SpeechComponent) return SpeechComponent;
    AActor* Owner = GetOwner();
    if (!Owner) return nullptr;

    SpeechComponent = Owner->FindComponentByClass<ULocalLLMTextToSpeechComponent>();
    const bool bCreated = SpeechComponent == nullptr;
    if (bCreated)
    {
        SpeechComponent = NewObject<ULocalLLMTextToSpeechComponent>(Owner,
            MakeUniqueObjectName(Owner, ULocalLLMTextToSpeechComponent::StaticClass(),
                TEXT("LocalLLMCharacterSpeech")));
        if (!SpeechComponent) return nullptr;
        Owner->AddInstanceComponent(SpeechComponent);
        SpeechComponent->Config = GetDefault<ULocalLLMSettings>()->TextToSpeech;
        SpeechComponent->bAutoPlayAudio = true;
        SpeechComponent->RegisterComponent();
    }

    // Make the character sheet's stable voice the component default as well as
    // the per-request override used by SpeakDialogue. This keeps the legacy
    // PrewarmVoice API aligned with the embodied character and avoids requiring
    // callers to depend on the newer PrewarmVoiceById entry point.
    const FString VoiceProfileId = GetVoiceProfileId();
    if (!VoiceProfileId.IsEmpty())
        SpeechComponent->Config.VoiceId = VoiceProfileId;

    SpeechComponent->OnTextToSpeechEvent.AddUniqueDynamic(
        this, &ULocalLLMCharacterComponent::HandleSpeechEvent);
    return SpeechComponent;
}

void ULocalLLMCharacterComponent::HandleSpeechEvent(const FLocalLLMEvent& Event)
{
    OnCharacterSpeechEvent.Broadcast(Event);
    if (ULocalLLMConversationRouterComponent* Router = ConversationRouter.Get())
        Router->NotifyCharacterSpeechEvent(this, Event);
}
