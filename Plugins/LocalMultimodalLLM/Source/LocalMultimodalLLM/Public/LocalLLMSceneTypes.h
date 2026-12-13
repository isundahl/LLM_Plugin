// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "LocalLLMSceneTypes.generated.h"
class UAnimMontage;
class USoundBase;

UENUM(BlueprintType)
enum class ELocalLLMSceneFloor : uint8 { Respond, WaitForPlayer, End };

/** Authored presentation action. Model sees only ID/meaning, never an object path. */
USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMSceneReactionDefinition
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene") FName Id;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene") FString Meaning;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene") TArray<FName> AllowedFromStates;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene") TObjectPtr<UAnimMontage> Montage;
    /** Short, nonlooping SoundWave only; unsupported assets are not offered to the model. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene") TObjectPtr<USoundBase> Audio;
    /** Optional transcript/description of the prerecorded clip; never synthesized. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene") FString AudibleDescription;
    /** Enable for a custom silent AnimBP reaction handled through OnSceneReactionRequested. Do not launch untracked audio. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene") bool bBlueprintHandled = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene", meta=(ClampMin="0.1", ClampMax="3.0")) float MaximumSeconds = 2.0f;
};

USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMSceneTransition
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName Id;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FString Meaning;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") bool bIncludesAudio = false;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") float DurationSeconds = 0.0f;
};
USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMSceneParticipant
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName CharacterId;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FGuid SessionId;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FString PublicDescription;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName CurrentState;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") bool bMayRespond = true;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") TArray<FLocalLLMSceneTransition> Transitions;
};
USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMSceneLine
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName SpeakerId;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FString Text;
};
USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMExpectedDialogueParent
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FGuid SessionId;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FGuid GenerationRequestId;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName CharacterId;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FString Text;
    bool IsSet() const { return GenerationRequestId.IsValid(); }
};

USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMSceneSpatialRelation
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName From;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName To;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") float DistanceCentimeters = 0;
    /** Cosine: +1 faces the other participant, 0 sideways, -1 faces away. */
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") float FromFacingTo = 0;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") float ToFacingFrom = 0;
};
USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMSceneRequest
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FGuid ConversationId;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") int64 Revision = 0;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FString Topic;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FString PublicWorldContext;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") TArray<FLocalLLMSceneLine> Delivered;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") TArray<FLocalLLMSceneParticipant> Participants;
    /** Player is known to this scene and within shared hearing range, not merely nearby. */
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") bool bPlayerAvailable = false;
    /** Actual shared hearing eligibility. Runtime-only: never reveals a hidden listener to the model. */
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") bool bPlayerInHearingRange = false;
    /** Joined through actual submitted speech; sight alone does not join the conversation. */
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") bool bPlayerParticipating = false;
    /** NPCs with game-confirmed/current sight of an otherwise unjoined observer. */
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") TArray<FName> PlayerDetectedBy;
    /** Coarse public geometry, not a code-authored semantic ranking. No Player animation catalog. */
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") TArray<FLocalLLMSceneSpatialRelation> SpatialRelations;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") int32 MaximumAudibleReactions = 1;
    /** Optional silence-contingent NPC, chosen only after the model yields to Player. */
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") bool bAllowPlayerSilenceBackup = false;
    /** Conditional input, not delivered transcript. Native runtime verifies the originating draft. */
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FLocalLLMExpectedDialogueParent ExpectedParent;
    /** Rehearsal-only dependencies. Never delivered history or authoritative facts. */
    TArray<FLocalLLMSceneLine> Conditional;
};
USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMSceneReactionChoice
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName CharacterId;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName ReactionId;
};
USTRUCT(BlueprintType)
struct LOCALMULTIMODALLLM_API FLocalLLMScenePlan
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FGuid ConversationId;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") int64 Revision = 0;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") ELocalLLMSceneFloor Floor = ELocalLLMSceneFloor::WaitForPlayer;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName PrimaryResponder;
    /** Not the next speaker: may be released only after the player's response window. */
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") FName PlayerSilenceBackup;
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") TArray<FLocalLLMSceneReactionChoice> Reactions;
    /** Model-selected order; all audio is performed before the next full reply. */
    UPROPERTY(BlueprintReadOnly, Category="Local LLM|Scene") TArray<FName> AudibleOrder;
};
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FLocalLLMScenePlanDelegate, const FLocalLLMScenePlan&, Plan);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FLocalLLMSceneReactionDelegate, FName, ReactionId, bool, bCancelled);
