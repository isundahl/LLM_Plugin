// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"
#include "LocalLLMConversationTypes.generated.h"

class AActor;
class ULocalLLMCharacterSheet;

UENUM(BlueprintType)
enum class ELocalLLMConversationAttentionTier : uint8
{
    PrimaryAddressee,
    SecondaryParticipant,
    Bystander
};

/** Lightweight public identity for one registered embodied character. */
USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMDialogueParticipant
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") TObjectPtr<AActor> CharacterActor;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") TObjectPtr<ULocalLLMCharacterSheet> CharacterSheet;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") FGuid SessionId;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") FName CharacterId;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") FString DisplayName;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") FString VoiceProfileId;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") bool bReady = false;
};

/** Explainable routing result emitted once for each character who could hear an utterance. */
USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMParticipantHeardDialogue
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") FLocalLLMDialogueParticipant Participant;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") ELocalLLMConversationAttentionTier Tier = ELocalLLMConversationAttentionTier::Bystander;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") FString Transcript;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") float Score = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") float FacingScore = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") float ProximityScore = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") float DistanceCentimeters = 0.0f;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") bool bMayRespond = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FLocalLLMDialogueParticipantDelegate,
    const FLocalLLMDialogueParticipant&, Participant);

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FLocalLLMParticipantHeardDialogueDelegate,
    const FLocalLLMParticipantHeardDialogue&, Hearing);

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FLocalLLMNoRecipientDelegate);

/** Explicit group membership with bounded autonomous reply bursts; never started by proximity alone. */
USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMGroupConversationState
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") FGuid ConversationId;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") TArray<FName> CharacterIds;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") FName CurrentSpeakerId;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") int32 CompletedTurns = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") int32 MaximumTurns = 0;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") bool bActive = false;
    /** Membership/transcript retained, but no autonomous turns are scheduled. Actual player input resumes this group. */
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") bool bExchangeIdle = false;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") bool bCoordinatingScene = false;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") bool bWaitingForPlayer = false;
    UPROPERTY(BlueprintReadOnly, Category = "Local LLM|Conversation") FString StopReason;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLocalLLMGroupConversationDelegate,
    const FLocalLLMGroupConversationState&, State);
