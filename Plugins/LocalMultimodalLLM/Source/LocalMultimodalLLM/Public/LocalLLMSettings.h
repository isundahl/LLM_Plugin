// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "LocalLLMTypes.h"
#include "LocalLLMSettings.generated.h"

UENUM(BlueprintType)
enum class ELocalLLMLogDetail : uint8
{
    Quiet UMETA(DisplayName = "Quiet (Warnings and Errors)"),
    Normal UMETA(DisplayName = "Normal"),
    Debug UMETA(DisplayName = "Full Debug")
};

UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Local Multimodal LLM"))
class LOCALMULTIMODALLLM_API ULocalLLMSettings final : public UDeveloperSettings
{
    GENERATED_BODY()

public:
    ULocalLLMSettings();

    UPROPERTY(Config, EditAnywhere, Category = "Backend")
    ELocalLLMBackend Backend = ELocalLLMBackend::Mock;

    UPROPERTY(Config, EditAnywhere, Category = "Model", meta = (GetOptions = "GetAvailableModelIds"))
    FString DefaultModelId;

    UPROPERTY(Config, EditAnywhere, Category = "Model")
    TArray<FDirectoryPath> AdditionalModelDirectories;

    UPROPERTY(Config, EditAnywhere, Category = "Model", meta = (FilePathFilter = "gguf", DisplayName = "Legacy Default Model Path"))
    FFilePath DefaultModelPath;

    UPROPERTY(Config, EditAnywhere, Category = "Generation", meta = (ClampMin = "1", ClampMax = "32768"))
    int32 MaxGeneratedTokens = 256;

    /** Disabled is recommended for latency-sensitive spoken dialogue. Model Default leaves the GGUF chat template untouched. */
    UPROPERTY(Config, EditAnywhere, Category = "Generation")
    ELocalLLMReasoningMode ReasoningMode = ELocalLLMReasoningMode::Disabled;

    UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (ClampMin = "1.0", ClampMax = "30.0"))
    float MaxAudioSeconds = 30.0f;

    UPROPERTY(Config, EditAnywhere, Category = "Audio")
    ELocalLLMAudioInputStrategy AudioInputStrategy = ELocalLLMAudioInputStrategy::Auto;

    /** Optional fallback used when the loaded LLM has no native audio projector. Providers are registered by separate modules. */
    UPROPERTY(Config, EditAnywhere, Category = "Audio")
    FLocalLLMSpeechToTextConfig SpeechToText;

    /** Collect a conservative, session-scoped lore/name shortlist and apply native Parakeet hotword biasing. Missing tokenizer falls back to ordinary transcription. Never rewrites transcripts. */
    UPROPERTY(Config, EditAnywhere, Category = "Audio", meta = (DisplayName = "Automatic Lore Speech Biasing"))
    bool bAutomaticLoreVocabulary = true;

    FLocalLLMSpeechToTextConfig GetEffectiveSpeechToText() const
    {
        auto Result = SpeechToText;
        // One user-facing switch controls both collection and decoding. Ignore an
        // old serialized experimental flag in the project settings struct.
        Result.bUseVocabularyHints = bAutomaticLoreVocabulary;
        return Result;
    }

    /** Keep a bounded private memory of admitted, actually delivered personal details. No invented details, profile-asset writes or automatic SaveGame. Restart after changing. */
    UPROPERTY(Config, EditAnywhere, Category = "Conversation")
    bool bConservativeMemoryRetention = true;

    /** Experimental, nondeterministic dialogue suggestions. Script required actions and story beats in Unreal. Separate from memory retention. Restart after changing. */
    UPROPERTY(Config, EditAnywhere, Category = "Conversation", AdvancedDisplay)
    bool bBackgroundCharacterEnrichment = false;

    /** Optional provider-neutral speech synthesis defaults. Components may override this configuration per actor. */
    UPROPERTY(Config, EditAnywhere, Category = "Audio")
    FLocalLLMTextToSpeechConfig TextToSpeech;

    /** Controls all Local Multimodal LLM log categories. Unreal -LogCmds can still override this at runtime. */
    UPROPERTY(Config, EditAnywhere, Category = "Diagnostics")
    ELocalLLMLogDetail LogDetail = ELocalLLMLogDetail::Normal;

    UFUNCTION()
    TArray<FString> GetAvailableModelIds() const;

    UFUNCTION()
    TArray<FString> GetAvailableSpeechToTextProviders() const;

    UFUNCTION()
    TArray<FString> GetAvailableTextToSpeechProviders() const;

#if WITH_EDITOR
    virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;
#endif

    virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
