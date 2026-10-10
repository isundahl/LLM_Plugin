// Copyright 2026 Ian Sundahl, Volley Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LocalLLMConversationTypes.h"
#include "LocalLLMDelegates.h"
#include "LocalLLMConversationRouterComponent.generated.h"

class ULocalLLMCharacterComponent;
class ULocalLLMCharacterSheet;
class ULocalLLMMicrophoneComponent;
class ULocalLLMSubsystem;
class ULocalLLMWorldSheet;

/**
 * High-level default conversation path. Discovers embodied characters, creates
 * their sessions, routes push-to-talk by view/proximity, and delegates speech
 * playback to the selected character automatically.
 */
UCLASS(ClassGroup = (LocalLLM), meta = (BlueprintSpawnableComponent, DisplayName = "Local LLM Conversation Router"))
class LOCALMULTIMODALLLM_API ULocalLLMConversationRouterComponent final : public UActorComponent
{
    GENERATED_BODY()

public:
    ULocalLLMConversationRouterComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    /** Optional authoritative world context applied before character sessions are created. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation")
    TObjectPtr<ULocalLLMWorldSheet> WorldSheet;

    /** Loads Project Settings > Local Multimodal LLM > Default Model automatically. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation")
    bool bLoadDefaultModelOnBeginPlay = true;

    /** Finds every Local LLM Character component already placed in this world. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation")
    bool bAutoDiscoverCharacters = true;

    /** Routes validated generated sentences to the speaking character without Blueprint event plumbing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation")
    bool bAutoQueueGeneratedSpeech = true;

    /** Optional camera/head/aim actor. The first local player view is used when unset. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay))
    TObjectPtr<AActor> AttentionSourceActor;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay, ClampMin = "0.0"))
    float FacingWeight = 0.60f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay, ClampMin = "0.0"))
    float ConversationFocusWeight = 0.30f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay, ClampMin = "0.0"))
    float ProximityWeight = 0.10f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay, ClampMin = "0.0", ClampMax = "1.0"))
    float MinimumRecipientScore = 0.30f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay, ClampMin = "0.0", ClampMax = "1.0"))
    float AmbiguityMargin = 0.04f;

    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMDialogueParticipantDelegate OnParticipantReady;

    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMDialogueParticipantDelegate OnPrimaryRecipientSelected;

    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMParticipantHeardDialogueDelegate OnParticipantHeardDialogue;

    /** Optional subtitle/UI stream. Speech queuing does not require binding this event. */
    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMTextDeltaDelegate OnCharacterText;

    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMNoRecipientDelegate OnNoRecipient;

    /** Default input Pressed node: automatically freezes the best visible nearby character. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    bool BeginRoutedPushToTalk();

    /** Default input Released node: submits the utterance to the frozen character session. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    void EndRoutedPushToTalk();

    /** Deterministic alternative for interaction prompts, UI, accessibility, and scripted conversations. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    bool BeginPushToTalkForCharacter(FName CharacterId);

    /** Adds or returns the character component on an actor; session creation is automatic. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    ULocalLLMCharacterComponent* CreateDialogueParticipant(AActor* CharacterActor,
        ULocalLLMCharacterSheet* CharacterSheet);

    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    bool RegisterDialogueParticipant(ULocalLLMCharacterComponent* Character);

    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    bool UnregisterDialogueParticipant(ULocalLLMCharacterComponent* Character);

    UFUNCTION(BlueprintPure, Category = "Local LLM|Conversation")
    bool FindBestRecipientFromView(FLocalLLMDialogueParticipant& OutParticipant) const;

    UFUNCTION(BlueprintPure, Category = "Local LLM|Conversation")
    TArray<FLocalLLMDialogueParticipant> GetRegisteredParticipants() const;

    UFUNCTION(BlueprintPure, Category = "Local LLM|Conversation")
    ULocalLLMMicrophoneComponent* GetConversationMicrophone() const { return MicrophoneComponent; }

    UFUNCTION(BlueprintPure, Category = "Local LLM|Conversation")
    FLocalLLMDialogueParticipant GetCurrentRecipient() const;

    static ULocalLLMConversationRouterComponent* FindRouterInWorld(const UWorld* World);
    void NotifyCharacterSpeechEvent(ULocalLLMCharacterComponent* Character, const FLocalLLMEvent& Event);

private:
    ULocalLLMMicrophoneComponent* EnsureMicrophoneComponent();
    void DiscoverCharacters();
    void CreatePendingSessions();
    void CreateSessionFor(ULocalLLMCharacterComponent* Character);
    void LogReadinessSummaryIfComplete() const;
    bool BeginPushToTalkForParticipant(ULocalLLMCharacterComponent* Character);
    bool GetAttentionView(FVector& OutLocation, FVector& OutForward) const;
    FString DescribeRecipientSelectionFailure() const;
    float ScoreParticipant(const ULocalLLMCharacterComponent* Character, const FVector& ViewLocation,
        const FVector& ViewForward, float& OutFacing, float& OutProximity, float& OutDistance) const;
    FLocalLLMDialogueParticipant MakeParticipantInfo(const ULocalLLMCharacterComponent* Character) const;
    ULocalLLMCharacterComponent* FindCharacterBySession(const FGuid& SessionId) const;
    ULocalLLMCharacterComponent* FindCharacterById(FName CharacterId) const;
    void BroadcastHearingEvents(const FString& Transcript);

    UFUNCTION()
    void HandleSubsystemEvent(const FLocalLLMEvent& Event);

    UFUNCTION()
    void HandleUserSpeechCaptured(const FString& RawTranscript, float MeasuredNoiseFloorDb,
        float VoiceThresholdDb, float SpeakerSimilarity);

    UPROPERTY(Transient)
    TObjectPtr<ULocalLLMMicrophoneComponent> MicrophoneComponent;

    UPROPERTY(Transient)
    TArray<TObjectPtr<ULocalLLMCharacterComponent>> Participants;

    UPROPERTY(Transient)
    TObjectPtr<ULocalLLMCharacterComponent> FrozenRecipient;

    UPROPERTY(Transient)
    TObjectPtr<ULocalLLMCharacterComponent> FocusedRecipient;

    TWeakObjectPtr<ULocalLLMSubsystem> Subsystem;
    bool bModelReady = false;
};
