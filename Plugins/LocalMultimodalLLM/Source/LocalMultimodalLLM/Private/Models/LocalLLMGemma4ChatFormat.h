// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"

// Canonical text-turn framing for Gemma 4. The caller's tokenizer supplies BOS.
// No native tool declarations: this adapter uses its existing validated JSON
// tool protocol as text. Media placeholders are already embedded in the input.
inline FString FormatLocalLLMGemma4Chat(const TArray<TPair<FString,FString>>& Messages,bool bThinking)
{
    FString Result;
    if(bThinking && (Messages.IsEmpty() || Messages[0].Key!=TEXT("system")))
        Result=TEXT("<|turn>system\n<|think|>\n<turn|>\n");
    for(int32 I=0;I<Messages.Num();++I)
    {
        const auto& Message=Messages[I];
        const FString Role=Message.Key==TEXT("assistant")?TEXT("model"):Message.Key;
        Result+=TEXT("<|turn>")+Role+TEXT("\n");
        if(I==0 && Role==TEXT("system") && bThinking) Result+=TEXT("<|think|>\n");
        Result+=Message.Value.TrimStartAndEnd()+TEXT("<turn|>\n");
    }
    return Result+TEXT("<|turn>model\n");
}
