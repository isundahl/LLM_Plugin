// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"

// Text-only Bailing V3 format. XML tools remain disabled in the local profile.
inline FString FormatLocalLLMLingChat(const TArray<TPair<FString, FString>>& Messages, bool bThinking)
{
    FString Result;
    if (Messages.IsEmpty() || Messages[0].Key != TEXT("system"))
        Result = TEXT("<role>SYSTEM</role>detailed thinking ") + FString(bThinking ? TEXT("on") : TEXT("off")) + TEXT("<|role_end|>");
    for (int32 Index = 0; Index < Messages.Num(); ++Index)
    {
        const auto& Message = Messages[Index];
        const FString Role = Message.Key == TEXT("user") ? TEXT("HUMAN") : Message.Key.ToUpper();
        FString Content = Message.Value;
        if (Index == 0 && Message.Key == TEXT("system") &&
            !Content.Contains(TEXT("detailed thinking on")) && !Content.Contains(TEXT("detailed thinking off")))
            Content += TEXT("\ndetailed thinking ") + FString(bThinking ? TEXT("on") : TEXT("off"));
        if (Message.Key == TEXT("assistant")) Content = TEXT("\n<think></think>") + Content;
        Result += TEXT("<role>") + Role + TEXT("</role>") + Content + TEXT("<|role_end|>");
    }
    return Result + TEXT("<role>ASSISTANT</role>") + FString(bThinking ? TEXT("\n<think>") : TEXT("\n<think></think>"));
}
