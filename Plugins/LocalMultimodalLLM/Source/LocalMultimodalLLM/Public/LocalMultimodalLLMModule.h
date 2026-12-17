// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"
#include "Containers/Array.h"
#include "Modules/ModuleManager.h"

enum class ELocalLLMLogDetail : uint8;

class FLocalMultimodalLLMModule final : public IModuleInterface
{
public:
    virtual void StartupModule() override;
    virtual void ShutdownModule() override;

private:
    TArray<void*> LoadedLlamaDllHandles;
    bool bSherpaProviderRegistered = false;
    bool bSherpaSpeakerProviderRegistered = false;
    bool bPocketTtsProviderRegistered = false;
#if LOCAL_MULTIMODAL_LLM_WITH_EXTERNAL_PROCESS_TTS
    bool bChatterboxTtsProviderRegistered = false;
    bool bNeuTts2EProviderRegistered = false;
    bool bKittenNanoProviderRegistered = false;
#endif
};

DECLARE_LOG_CATEGORY_EXTERN(LogLocalMultimodalLLM, Log, All);
DECLARE_LOG_CATEGORY_EXTERN(LogLocalLLMCharacter, Log, All);
DECLARE_LOG_CATEGORY_EXTERN(LogLocalLLMConversationRouter, Log, All);
DECLARE_LOG_CATEGORY_EXTERN(LogLocalLLMMicrophone, Log, All);

/** Converts the Project Settings diagnostics selection into an Unreal log verbosity. */
LOCALMULTIMODALLLM_API ELogVerbosity::Type GetLocalLLMConfiguredLogVerbosity();

/** Reapplies Project Settings > Local Multimodal LLM > Diagnostics to every core category. */
LOCALMULTIMODALLLM_API void ApplyLocalLLMConfiguredLogVerbosity();
