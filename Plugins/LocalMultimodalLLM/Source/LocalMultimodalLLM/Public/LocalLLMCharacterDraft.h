// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#if WITH_EDITOR

#include "Async/Future.h"
#include "LocalLLMTypes.h"

struct FLocalLLMCharacterDraft
{
    FString DisplayName, Role, Age, Pronouns, Backstory;
    TArray<FString> Personality, Goals, ExampleDialogue;
    FString Error;
};

struct FLocalLLMWorldDraft
{
    FString Name, Setting;
    TArray<FString> Rules;
    FString Error;
};

/** Local, text-only authoring. Construct and poll on the editor thread. No UObject crosses threads. */
class LOCALMULTIMODALLLM_API FLocalLLMCharacterDraftJob
{
public:
    static TUniquePtr<FLocalLLMCharacterDraftJob> Start(const FLocalLLMCharacterProfile& Character,
        const FString& Idea,const FLocalLLMWorldContext* World,bool bPolishBio,FString& OutError);
    static TUniquePtr<FLocalLLMCharacterDraftJob> StartWorld(const FLocalLLMWorldContext& World,
        const FString& Idea,FString& OutError);
    ~FLocalLLMCharacterDraftJob();
    void Cancel() { bCancelled.Store(true); }
    bool IsReady() const { return Result.IsReady(); }
    FLocalLLMCharacterDraft Take();
    FLocalLLMWorldDraft TakeWorld();

    static bool Parse(const FString& Json,FLocalLLMCharacterDraft& Out);
    /** Fill blanks; polish only the bio, and only if it still matches the preview baseline. */
    static bool Merge(FLocalLLMCharacterProfile& Target,const FLocalLLMCharacterDraft& Draft,
        bool bPolishBio,const FString& OriginalBio);
    static bool ParseWorld(const FString& Json,FLocalLLMWorldDraft& Out);
    static bool MergeWorld(FLocalLLMWorldContext& Target,const FLocalLLMWorldDraft& Draft);

private:
    struct FResult
    {
        FLocalLLMCharacterDraft Character;
        FLocalLLMWorldDraft World;
        FString Error;
    };
    static TUniquePtr<FLocalLLMCharacterDraftJob> StartDraft(const FString& Input,bool bWorld,FString& OutError);
    TAtomic<bool> bCancelled{false};
    TFuture<FResult> Result;
};
#endif
