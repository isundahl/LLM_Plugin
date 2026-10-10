// Copyright 2026 Ian Sundahl, Volley Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMSettings.h"

#include "Models/LocalLLMModelRegistry.h"
#include "ILocalSpeechToTextBackend.h"
#include "ILocalTextToSpeechBackend.h"
#include "LocalMultimodalLLMModule.h"
#include "UObject/UnrealType.h"

ULocalLLMSettings::ULocalLLMSettings()
{
    // Self-contained Starter package defaults. Project config can override every
    // field, but a new integration must not silently fall back to Mock/none.
    Backend = ELocalLLMBackend::LlamaCpp;
    DefaultModelId = TEXT("gemma-4-e2b-it-qat");
    AudioInputStrategy = ELocalLLMAudioInputStrategy::Auto;

    SpeechToText.Provider = TEXT("sherpa-onnx");
    SpeechToText.ModelPath =
        TEXT("Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8");
    SpeechToText.Language = TEXT("en");
    SpeechToText.DecodingMethod = TEXT("modified_beam_search");
    SpeechToText.MaxActivePaths = 4;
    SpeechToText.FinalSilencePaddingMilliseconds = 640;

    TextToSpeech.Provider = TEXT("pocket-tts");
    TextToSpeech.ModelPath =
        TEXT("Models/PocketTTS/sherpa-onnx-pocket-tts-int8-2026-01-26");
    TextToSpeech.VoiceId = TEXT("pocket-caro-davy");
    TextToSpeech.SpeakerReferencePath =
        TEXT("Plugin:/Content/LocalMultimodalLLM/Voices/pocket-caro-davy.wav");
    TextToSpeech.Language = TEXT("en");
}

TArray<FString> ULocalLLMSettings::GetAvailableModelIds() const
{
    TArray<FString> Result;
    for (const FLocalLLMModelInfo& Info : FLocalLLMModelRegistry::Discover())
    {
        if (Info.bCompatible) Result.Add(Info.Config.Id);
    }
    return Result;
}

TArray<FString> ULocalLLMSettings::GetAvailableSpeechToTextProviders() const
{
    TArray<FString> Result{TEXT("none")};
    for (const FName Provider : FLocalSpeechToTextBackendRegistry::GetRegisteredProviders())
        Result.Add(Provider.ToString());
    return Result;
}

TArray<FString> ULocalLLMSettings::GetAvailableTextToSpeechProviders() const
{
    TArray<FString> Result{TEXT("none")};
    for (const FName Provider : FLocalTextToSpeechBackendRegistry::GetRegisteredProviders())
        Result.Add(Provider.ToString());
    return Result;
}

#if WITH_EDITOR
void ULocalLLMSettings::PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent)
{
    Super::PostEditChangeProperty(PropertyChangedEvent);
    if (PropertyChangedEvent.GetPropertyName() ==
        GET_MEMBER_NAME_CHECKED(ULocalLLMSettings, LogDetail))
    {
        ApplyLocalLLMConfiguredLogVerbosity();
    }
}
#endif
