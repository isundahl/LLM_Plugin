// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/PlatformProcess.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Backends/LocalLLMNativeThreadpools.h"
#include <algorithm>
THIRD_PARTY_INCLUDES_START
#include "llama.h"
#include "ggml-backend.h"
THIRD_PARTY_INCLUDES_END
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMRuntimeLatencyTest,"LocalMultimodalLLM.Native.RuntimeLatency",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMRuntimeLatencyTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunRuntimeLatency"))){AddInfo(TEXT("Skipped opt-in ABI/runtime diagnostic"));return true;}
    FLocalLLMModelInfo Info;
    if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),Info)){AddError(TEXT("Gemma absent"));return false;}
    llama_log_set([](ggml_log_level,const char*,void*){},nullptr);
    llama_backend_init();
    const FString Bin=FPaths::Combine(IPluginManager::Get().FindPlugin(TEXT("LocalMultimodalLLM"))->GetBaseDir(),TEXT("Source/ThirdParty/LlamaCpp/Bin/Win64"));
    ggml_backend_load_all_from_path(TCHAR_TO_UTF8(*Bin));
    ggml_backend_dev_t Devices[]={ggml_backend_dev_by_name("CUDA0"),nullptr};
    if(!Devices[0]){AddError(TEXT("CUDA0 absent"));return false;}
    auto MP=llama_model_default_params();MP.devices=Devices;MP.n_gpu_layers=-1;MP.load_mode=LLAMA_LOAD_MODE_MMAP;MP.load_mtp=false;
    auto* Model=llama_model_load_from_file(TCHAR_TO_UTF8(*Info.Config.ModelPath),MP);
    if(!Model){AddError(TEXT("Raw model load failed"));return false;}
    auto CP=llama_context_default_params();CP.n_ctx=8192;CP.n_batch=512;CP.n_ubatch=256;CP.n_threads=12;CP.n_threads_batch=12;
    CP.flash_attn_type=LLAMA_FLASH_ATTN_TYPE_ENABLED;CP.offload_kqv=true;CP.no_perf=false;CP.type_k=GGML_TYPE_F16;CP.type_v=GGML_TYPE_F16;
    auto* Context=llama_init_from_model(Model,CP);
    if(!Context){llama_model_free(Model);AddError(TEXT("Raw context failed"));return false;}
    FLocalLLMNativeThreadpools Pools;
    if(FParse::Param(FCommandLine::Get(),TEXT("LocalLLMScenePersistentPool")))
        TestTrue(TEXT("Attach persistent pool"),Pools.Initialize(Context,12,12));
    using FGetFlags=int(__cdecl*)(unsigned int*);
    using FProfiler=int(__cdecl*)();FProfiler StartProfiler=nullptr,StopProfiler=nullptr;
    void* Cuda=FPlatformProcess::GetDllHandle(TEXT("cudart64_12.dll"));
    if(Cuda){auto Fn=(FGetFlags)FPlatformProcess::GetDllExport(Cuda,TEXT("cudaGetDeviceFlags"));
        unsigned int Flags=999; if(Fn){int Status=Fn(&Flags);AddInfo(FString::Printf(TEXT("cuda_flags=%u status=%d"),Flags,Status));}
        StartProfiler=(FProfiler)FPlatformProcess::GetDllExport(Cuda,TEXT("cudaProfilerStart"));
        StopProfiler=(FProfiler)FPlatformProcess::GetDllExport(Cuda,TEXT("cudaProfilerStop"));}
    FString Text;
    FFileHelper::LoadFileToString(Text,*FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Benchmarks/scene-runtime-prompt.txt")));
    const FTCHARToUTF8 Utf8(*Text);TArray<llama_token> Tokens;Tokens.SetNum(Utf8.Length()+16);
    int32 Count=llama_tokenize(llama_model_get_vocab(Model),Utf8.Get(),Utf8.Length(),Tokens.GetData(),Tokens.Num(),true,true);
    if(Count<256 || Count>7000){Pools.Detach();llama_free(Context);Pools.Reset();llama_model_free(Model);AddError(TEXT("Raw input size invalid"));return false;}
    Tokens.SetNum(Count);
    auto Decode=[&](int32 Start,int32 End){for(int32 O=Start;O<End;O+=512){auto B=llama_batch_get_one(Tokens.GetData()+O,FMath::Min(512,End-O));if(llama_decode(Context,B))return false;}llama_synchronize(Context);return true;};
    TestTrue(TEXT("Prime"),Decode(0,Count));
    UE_LOG(LogTemp,Display,TEXT("Raw runtime probe ready"));
    if(StartProfiler)StartProfiler();
    FString CSV=TEXT("rep,cold_ms,suffix_ms,refresh_ms,decode_64_ms\n");
    for(int32 I=0;I<7;++I){
        llama_memory_clear(llama_get_memory(Context),true);
        double T=FPlatformTime::Seconds();TestTrue(TEXT("Cold"),Decode(0,Count));double Cold=(FPlatformTime::Seconds()-T)*1000;
        TestTrue(TEXT("Partial rollback"),llama_memory_seq_rm(llama_get_memory(Context),0,Count-256,-1));
        T=FPlatformTime::Seconds();TestTrue(TEXT("Suffix"),Decode(Count-256,Count));double Suffix=(FPlatformTime::Seconds()-T)*1000;
        TestTrue(TEXT("Last rollback"),llama_memory_seq_rm(llama_get_memory(Context),0,Count-1,-1));
        T=FPlatformTime::Seconds();TestTrue(TEXT("Refresh"),Decode(Count-1,Count));double Refresh=(FPlatformTime::Seconds()-T)*1000;
        T=FPlatformTime::Seconds();
        for(int32 J=0;J<64;++J){
            const float* Logits=llama_get_logits_ith(Context,-1);
            llama_token Next=static_cast<llama_token>(std::max_element(Logits,Logits+llama_vocab_n_tokens(llama_model_get_vocab(Model)))-Logits);
            auto B=llama_batch_get_one(&Next,1);TestEqual(TEXT("Raw decode token"),llama_decode(Context,B),0);
        }
        llama_synchronize(Context);double Generation=(FPlatformTime::Seconds()-T)*1000;
        CSV+=FString::Printf(TEXT("%d,%.4f,%.4f,%.4f,%.4f\n"),I,Cold,Suffix,Refresh,Generation);
    }
    if(StopProfiler)StopProfiler();
    if(Cuda)FPlatformProcess::FreeDllHandle(Cuda);
    const FString Path=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Benchmarks/RuntimeLatencyProbe-20261013/raw-ue-")+FDateTime::UtcNow().ToString(TEXT("%H%M%S"))+TEXT(".csv"));
    TestTrue(TEXT("Retain result"),FFileHelper::SaveStringToFile(CSV,*Path));AddInfo(CSV);
    Pools.Detach();llama_free(Context);Pools.Reset();llama_model_free(Model);llama_backend_free();return !HasAnyErrors();
}
#endif
