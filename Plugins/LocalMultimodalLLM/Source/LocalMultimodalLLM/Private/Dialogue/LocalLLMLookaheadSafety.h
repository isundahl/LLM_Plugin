// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
namespace LocalLLMLookaheadSafety
{
inline bool IsSingleSpeakerDraft(const FString& Text,const TArray<FName>& Participants)
{
    if(Text.TrimStartAndEnd().IsEmpty() || Text.Len()>8192 || Text.Contains(TEXT("```")) || Text.Contains(TEXT("<|")) || Text.Contains(TEXT("[Scene direction"))) return false;
    TArray<FString> Lines;Text.ParseIntoArrayLines(Lines);
    for(FString L:Lines)
    {
        L.TrimStartAndEndInline();L.RemoveFromStart(TEXT("\""));
        for(const auto& Id:Participants) if(L.StartsWith(Id.ToString()+TEXT(":"),ESearchCase::IgnoreCase)) return false;
        if(L.StartsWith(TEXT("Player:"),ESearchCase::IgnoreCase) || L.StartsWith(TEXT("assistant:"),ESearchCase::IgnoreCase)) return false;
    }
    return true;
}
}
