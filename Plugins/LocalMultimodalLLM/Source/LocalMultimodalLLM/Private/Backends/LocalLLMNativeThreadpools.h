// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#if LOCAL_MULTIMODAL_LLM_WITH_LLAMA
THIRD_PARTY_INCLUDES_START
#include "llama.h"
#include "ggml-backend.h"
#include "ggml-cpu.h"
THIRD_PARTY_INCLUDES_END
// One owner per native context, following the pinned upstream common_threadpools.
// No CPU variant DLL is hard-linked. The backend serializes all context use.
// Detach before freeing its context, then Reset after context destruction.
class FLocalLLMNativeThreadpools
{
public:
    FLocalLLMNativeThreadpools()=default;
    FLocalLLMNativeThreadpools(const FLocalLLMNativeThreadpools&)=delete;
    FLocalLLMNativeThreadpools& operator=(const FLocalLLMNativeThreadpools&)=delete;
    ~FLocalLLMNativeThreadpools(){Reset();}
    static ggml_threadpool_params WorkerParams(int Threads)
    {
        auto Params=ggml_threadpool_params_default(Threads);
        Params.prio=GGML_SCHED_PRIO_LOW;
        Params.poll=0; // Sleep between graphs: do not burn game CPU while idle.
        Params.paused=true;
        return Params;
    }
    bool IsAttached() const {return AttachedContext!=nullptr;}
    bool Initialize(llama_context* Context,int DecodeThreads,int BatchThreads)
    {
        if(!Context || Pool || BatchPool || AttachedContext || DecodeThreads<1 || BatchThreads<1 ||
            DecodeThreads>GGML_MAX_N_THREADS || BatchThreads>GGML_MAX_N_THREADS ||
            DecodeThreads!=llama_n_threads(Context) || BatchThreads!=llama_n_threads_batch(Context))return false;
        auto Device=ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU);
        if(!Device) return false;
        auto Registry=ggml_backend_dev_backend_reg(Device);
        auto New=(decltype(ggml_threadpool_new)*)ggml_backend_reg_get_proc_address(Registry,"ggml_threadpool_new");
        Free=(decltype(ggml_threadpool_free)*)ggml_backend_reg_get_proc_address(Registry,"ggml_threadpool_free");
        if(!New || !Free) return false;
        auto Decode=WorkerParams(DecodeThreads);
        auto Batch=WorkerParams(BatchThreads);
        if(DecodeThreads!=BatchThreads){
            BatchPool=New(&Batch);if(!BatchPool){Reset();return false;}
        }
        Pool=New(&Decode);if(!Pool){Reset();return false;}
        llama_attach_threadpool(Context,Pool,BatchPool);AttachedContext=Context;return true;
    }
    void Detach()
    {
        if(AttachedContext){llama_synchronize(AttachedContext);llama_detach_threadpool(AttachedContext);AttachedContext=nullptr;}
    }
    void Reset()
    {
        Detach();
        if(Free){if(Pool)Free(Pool);if(BatchPool)Free(BatchPool);}
        Pool=nullptr;BatchPool=nullptr;Free=nullptr;
    }
private:
    llama_context* AttachedContext=nullptr;
    ggml_threadpool_t Pool=nullptr,BatchPool=nullptr;
    decltype(ggml_threadpool_free)* Free=nullptr;
};
#endif
