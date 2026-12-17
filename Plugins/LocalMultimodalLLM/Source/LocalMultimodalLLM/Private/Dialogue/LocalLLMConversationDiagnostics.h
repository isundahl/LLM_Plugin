// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "LocalLLMSceneTypes.h"

namespace LocalLLMConversationDiagnostics
{
inline FString SingleLine(const FString& Text, const int32 Limit = 1024)
{
    FString Result=Text.Left(FMath::Max(0,Limit));
    for(TCHAR& C:Result)if(C<32||C==127)C=' ';
    if(Text.Len()>Result.Len())Result+=TEXT(" [truncated]");
    return Result;
}
inline const TCHAR* FloorName(ELocalLLMSceneFloor Floor)
{
    switch(Floor)
    {
    case ELocalLLMSceneFloor::Respond:return TEXT("NPC");
    case ELocalLLMSceneFloor::WaitForPlayer:return TEXT("Player");
    case ELocalLLMSceneFloor::End:return TEXT("End");
    default:return TEXT("Invalid");
    }
}
inline FString PlanSummary(const FLocalLLMScenePlan& Plan)
{
    TArray<FString> Reactions;
    for(const auto& R:Plan.Reactions)Reactions.Add(R.CharacterId.ToString()+TEXT(":")+R.ReactionId.ToString());
    return SingleLine(FString::Printf(TEXT("floor=%s responder=%s backup=%s reactions=[%s] audible_cues=%d revision=%lld"),
        FloorName(Plan.Floor),*Plan.PrimaryResponder.ToString(),*Plan.PlayerSilenceBackup.ToString(),
        *FString::Join(Reactions,TEXT(",")),Plan.AudibleOrder.Num(),Plan.Revision),2048);
}
// Pure logging gate: no timers, tasks, inference or changes to dialogue state.
// A state transition logs once; unchanged state gets one heartbeat per 5 s.
inline bool Poll(const FString& State,double Now,FString& Previous,double& ChangedAt,double& LoggedAt)
{
    if(State!=Previous){Previous=State;ChangedAt=LoggedAt=Now;return true;}
    if(Now-LoggedAt>=5.0){LoggedAt=Now;return true;}
    return false;
}
}
