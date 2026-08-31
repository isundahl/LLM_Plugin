// Copyright 2026 Ian Sundahl, Volley Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "Containers/Array.h"
#include "Modules/ModuleManager.h"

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
#endif
};

DECLARE_LOG_CATEGORY_EXTERN(LogLocalMultimodalLLM, Log, All);
