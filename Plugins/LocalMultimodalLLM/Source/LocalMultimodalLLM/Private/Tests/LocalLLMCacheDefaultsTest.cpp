// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Models/LocalLLMModelRegistry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMCacheDefaultsTest,"LocalMultimodalLLM.Models.CacheDefaults",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMCacheDefaultsTest::RunTest(const FString&)
{
    FLocalLLMModelLoadParameters Default;
    TestEqual(TEXT("New context default is 16K"),Default.ContextSize,16384);
    TestEqual(TEXT("New preset default is Extended16K"),Default.ContextPreset,ELocalLLMContextPreset::Extended16K);
    TestEqual(TEXT("New cache default is Q8"),Default.KVCacheType,ELocalLLMKVCacheType::Q8_0);
    TestEqual(TEXT("Legacy path-only API also inherits Q8"),FLocalLLMModelRegistry::MakeLegacyConfig(TEXT("absent.gguf")).Load.KVCacheType,ELocalLLMKVCacheType::Q8_0);
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Automation")/(TEXT("CacheDefaults-")+FGuid::NewGuid().ToString());
    IFileManager::Get().MakeDirectory(*Dir,true);
    auto Parse=[&](const FString& Load)
    {
        const FString File=Dir/TEXT("fixture.localllm.json");
        const FString Json=TEXT("{\"schemaVersion\":1,\"id\":\"cache-test\",\"architecture\":\"llama\",\"files\":{\"model\":\"absent.gguf\"},\"load\":")+Load+TEXT("}");
        TestTrue(TEXT("Small parser fixture written"),FFileHelper::SaveStringToFile(Json,*File));
        FLocalLLMModelInfo M;FLocalLLMModelRegistry::LoadManifest(File,M);
        IFileManager::Get().Delete(*File);return M;
    };
    auto M=Parse(TEXT("{}"));TestEqual(TEXT("Omitted manifest context preserves new preset"),M.Config.Load.ContextPreset,ELocalLLMContextPreset::Extended16K);
    TestEqual(TEXT("Omitted manifest context is 16K"),M.Config.Load.ContextSize,16384);
    TestEqual(TEXT("Omitted manifest cache is Q8"),M.Config.Load.KVCacheType,ELocalLLMKVCacheType::Q8_0);
    M=Parse(TEXT("{\"contextPreset\":\"standard\",\"cacheType\":\"f16\"}"));
    TestEqual(TEXT("Explicit older 8K is preserved"),M.Config.Load.ContextSize,8192);
    TestEqual(TEXT("Explicit F16 is preserved"),M.Config.Load.KVCacheType,ELocalLLMKVCacheType::F16);
    M=Parse(TEXT("{\"contextSize\":6144}"));TestEqual(TEXT("Size-only legacy manifest stays custom"),M.Config.Load.ContextPreset,ELocalLLMContextPreset::Custom);
    TestEqual(TEXT("Explicit custom size preserved"),M.Config.Load.ContextSize,6144);
    M=Parse(TEXT("{\"cacheType\":\"invalid\"}"));TestTrue(TEXT("Unknown cache name is diagnosed"),M.Status.Contains(TEXT("load.cacheType")));
    M=Parse(TEXT("{\"cacheType\":true}"));TestTrue(TEXT("Non-string cache is diagnosed"),M.Status.Contains(TEXT("load.cacheType")));
    IFileManager::Get().DeleteDirectory(*Dir,false,false);return !HasAnyErrors();
}
#endif
