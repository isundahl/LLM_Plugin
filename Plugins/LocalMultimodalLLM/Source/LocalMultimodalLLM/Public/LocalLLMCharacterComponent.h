// Copyright 2026 Ian Sundahl, Volley Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LocalLLMDelegates.h"
#include "LocalLLMCharacterComponent.generated.h"

class ULocalLLMCharacterSheet;
class ULocalLLMConversationRouterComponent;
class ULocalLLMTextToSpeechComponent;

/**
 * Attach to an NPC actor and assign one character sheet. The component registers
 * the embodied character, receives its session, and speaks validated output by default.
 */
UCLASS(ClassGroup = (LocalLLM), meta = (BlueprintSpawnableComponent, DisplayName = "Local LLM Character"))
class LOCALMULTIMODALLLM_API ULocalLLMCharacterComponent final : public UActorComponent
{
    GENERATED_BODY()

public:
    ULocalLLMCharacterComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    /** Persona, memory policy, world boundaries, and default voice for this actor. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Character")
    TObjectPtr<ULocalLLMCharacterSheet> CharacterSheet;

    /** Automatically joins the first conversation router in this world. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Character")
    bool bAutoRegister = true;

    /** Automatically synthesize validated TextDelta output on this actor. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Character")
    bool bAutoSpeakGeneratedDialogue = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Character")
    bool bCanRespond = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Character")
    bool bCanHear = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Character|Advanced",
        meta = (AdvancedDisplay, ClampMin = "100.0"))
    float HearingRadiusCentimeters = 1400.0f;

    /** Optional spoken forms used by advanced post-transcription routing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Character|Advanced",
        meta = (AdvancedDisplay))
    TArray<FString> SpokenAliases;

    /** Mirrors the automatically used speech stream for subtitles, facial animation, or diagnostics. */
    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Character|Events")
    FLocalLLMEventDelegate OnCharacterSpeechEvent;

    UFUNCTION(BlueprintPure, Category = "Local LLM|Character")
    FGuid GetSessionId() const { return SessionId; }

    UFUNCTION(BlueprintPure, Category = "Local LLM|Character")
    bool IsDialogueParticipantReady() const { return bSessionReady; }

    UFUNCTION(BlueprintPure, Category = "Local LLM|Character")
    FString GetVoiceProfileId() const;

    UFUNCTION(BlueprintPure, Category = "Local LLM|Character")
    ULocalLLMTextToSpeechComponent* GetCharacterSpeechComponent() const { return SpeechComponent; }

    UFUNCTION(BlueprintCallable, Category = "Local LLM|Character")
    bool RegisterWithConversationRouter(ULocalLLMConversationRouterComponent* Router);

    UFUNCTION(BlueprintCallable, Category = "Local LLM|Character")
    void UnregisterFromConversationRouter();

    /** Advanced manual path; the router calls this automatically for validated generated dialogue. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Character", meta = (AdvancedDisplay))
    bool SpeakDialogue(const FString& Text);

    void AssignConversationSession(const FGuid& InSessionId, bool bReady);
    void SetConversationSessionReady(bool bReady);
    void ClearConversationSession();
    FName ResolveCharacterId() const;
    FString ResolveDisplayName() const;

private:
    void FindAndRegisterWithRouter();
    ULocalLLMTextToSpeechComponent* EnsureSpeechComponent();

    UFUNCTION()
    void HandleSpeechEvent(const FLocalLLMEvent& Event);

    UPROPERTY(Transient)
    TObjectPtr<ULocalLLMConversationRouterComponent> ConversationRouter;

    UPROPERTY(Transient)
    TObjectPtr<ULocalLLMTextToSpeechComponent> SpeechComponent;

    FGuid SessionId;
    bool bSessionReady = false;
};
