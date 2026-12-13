// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"

// Shared by development dialogue probes. Not a production listener or fact selector.
namespace LocalLLMLexicalTerms
{
inline TSet<FString> Terms(FString Text)
{
    Text.ToLowerInline();
    for(TCHAR& C:Text) if(!FChar::IsAlnum(C)) C=TEXT(' ');
    TArray<FString> Words;Text.ParseIntoArrayWS(Words);
    const TSet<FString> Stop={TEXT("what"),TEXT("which"),TEXT("who"),TEXT("where"),TEXT("when"),
        TEXT("would"),TEXT("should"),TEXT("could"),TEXT("your"),TEXT("their"),TEXT("that"),TEXT("this"),
        TEXT("there"),TEXT("from"),TEXT("into"),TEXT("about"),TEXT("tell"),TEXT("just"),TEXT("know"),
        TEXT("looking"),TEXT("said"),TEXT("doing"),TEXT("next"),TEXT("need"),TEXT("player")};
    TSet<FString> Result;
    for(FString& W:Words) if(W.Len()>=4 && !Stop.Contains(W))
    {
        if(W.Len()>4 && W.EndsWith(TEXT("s"))) W.LeftChopInline(1);
        Result.Add(MoveTemp(W));
    }
    return Result;
}
}
