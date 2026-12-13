// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#if LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "llama.h"

#if !LOCAL_MULTIMODAL_LLM_LLAMA_PUBLIC_MTP
// Matching legacy extension ABI from llama.cpp 51ce9c11a6f2 src/llama-ext.h.
// These are C++ exports on that pin; newer llama.h declares the public C ABI.
LLAMA_API void llama_set_embeddings_nextn(llama_context*, bool, bool);
LLAMA_API float* llama_get_embeddings_nextn_ith(llama_context*, int32_t);
#endif

// Gemma 4's assistant shares target KV; it is not an independently prompted small LLM.
// Target sampling remains authoritative (including grammar and RNG). Draft tokens are
// never returned until the target sampler chooses that exact token at that position.
class FLocalLLMGemmaMtpCursor
{
public:
    FLocalLLMGemmaMtpCursor(llama_context* InTarget,llama_context* InDraft,bool Enabled=true)
        : Target(InTarget),Draft(Enabled?InDraft:nullptr)
    {
        if(Draft){Width=llama_model_n_embd_out(llama_get_model(Target));Batch=llama_batch_ext_init(Draft);}
    }
    ~FLocalLLMGemmaMtpCursor(){Finish();if(Batch)llama_batch_ext_free(Batch);}
    FLocalLLMGemmaMtpCursor(const FLocalLLMGemmaMtpCursor&)=delete;
    int32 LogitsIndex() const {return Pending.IsEmpty()?-1:Used;}
    bool Decode(llama_token Token,int32 Remaining)
    {
        if(!Pending.IsEmpty())
        {
            if(Token==Pending[Used])
            {
                ++Used;++Accepted;
                if(Used==Pending.Num())Pending.Reset();
                return true; // Already evaluated by the target, now accepted by its sampler.
            }
            if(!Trim())return false;
            // The last output embedding belongs to the rejected verification suffix.
            // Decode the target's replacement alone before asking the assistant again.
            return Single(Token);
        }
        if(!Draft||!Batch||Remaining<=1)return Single(Token);
        const float* H=llama_get_embeddings_nextn_ith(Target,-1);
        if(!H)return Single(Token);
        TArray<float> Hidden;Hidden.Append(H,Width);
        const llama_pos Pos=llama_memory_seq_pos_max(llama_get_memory(Target),0)+1;
        const int32 Count=FMath::Min(3,FMath::Min(Remaining-1,int32(llama_n_ctx(Target))-Pos-1));
        TArray<llama_token> Guesses;llama_token Last=Token;
        llama_sampler* Greedy=llama_sampler_init_greedy();
        for(int32 I=0;I<Count;++I)
        {
            llama_batch_ext_clear(Batch);const int32 Row=llama_batch_ext_add_token(Batch,0,Last);
            // Gemma's shared-KV assistant uses the same target position for every draft step.
            if(Row<0||!llama_batch_ext_set_pos(Batch,Row,&Pos)||
               !SetDraftState(Batch,Row,{Hidden.GetData(),1,size_t(Width)})||
               !llama_batch_ext_set_output_logits(Batch,Row,true)||llama_process(Draft,LLAMA_PROCESS_TYPE_DECODE,Batch)!=0)break;
            Last=llama_sampler_sample(Greedy,Draft,-1);
            if(llama_vocab_is_eog(llama_model_get_vocab(llama_get_model(Target)),Last))break;
            Guesses.Add(Last);H=llama_get_embeddings_nextn_ith(Draft,-1);if(!H)break;
            FMemory::Memcpy(Hidden.GetData(),H,Width*sizeof(float));
        }
        llama_sampler_free(Greedy);
        if(Guesses.IsEmpty())return Single(Token);
        llama_batch Verify=llama_batch_init(Guesses.Num()+1,0,1);Verify.n_tokens=Guesses.Num()+1;
        for(int32 I=0;I<Verify.n_tokens;++I)
        {
            Verify.token[I]=I==0?Token:Guesses[I-1];Verify.pos[I]=Pos+I;
            Verify.n_seq_id[I]=1;Verify.seq_id[I][0]=0;Verify.logits[I]=true;
        }
        const int32 Rc=llama_decode(Target,Verify);llama_batch_free(Verify);
        if(Rc!=0)return false;
        Base=Pos+1;Used=0;Pending=MoveTemp(Guesses);Drafted+=Pending.Num();++Batches;
        return true;
    }
    bool Finish(){return Trim();}
    int32 Drafted=0,Accepted=0,Batches=0;
private:
    static bool SetDraftState(llama_batch_ext* InBatch,int32 Row,llama_embd State)
    {
#if LOCAL_MULTIMODAL_LLM_LLAMA_PUBLIC_MTP
        return llama_batch_ext_set_embd_state(InBatch,Row,State);
#else
        return llama_batch_ext_set_embd_token(InBatch,Row,State);
#endif
    }
    bool Single(llama_token Token){llama_batch One=llama_batch_get_one(&Token,1);return llama_decode(Target,One)==0;}
    bool Trim()
    {
        if(Pending.IsEmpty())return true;
        const bool Ok=llama_memory_seq_rm(llama_get_memory(Target),0,Base+Used,-1);
        Pending.Reset();Used=0;return Ok;
    }
    llama_context* Target=nullptr;llama_context* Draft=nullptr;llama_batch_ext* Batch=nullptr;
    TArray<llama_token> Pending;int32 Used=0,Width=0;llama_pos Base=0;
};
#endif
