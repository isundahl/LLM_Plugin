// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "LocalLLMSceneTypes.h"
namespace LocalLLMScenePlanner
{
    FName InputSpeaker(const FLocalLLMSceneRequest& Request);
    FName KnownNpcReplyAddressee(const FLocalLLMSceneRequest& Request,FName Responder);
    FName PlayerFollowupPartner(const FLocalLLMSceneRequest& Request);
    bool MayYieldToPlayer(const FLocalLLMSceneRequest& Request);
    bool MayEnd(const FLocalLLMSceneRequest& Request);
    bool MayRespond(const FLocalLLMSceneRequest& Request, const FLocalLLMSceneParticipant& Participant);
    bool ValidateRequest(const FLocalLLMSceneRequest& Request, FString& Error);
    FString Encode(const FLocalLLMSceneRequest& Request);
    /**
     * The two wordings of the role/contribution clause. Defined here so the arm
     * probe's integrity check compares against the same literals the planner
     * emits and cannot silently drift from them.
     */
    inline const TCHAR* StandingContributionClause()
    {
        return TEXT("\nKeep the topic, but respond from your own role. If a proposal assumes you have someone else's duties, knowledge or goals, clarify your part in character and continue with a useful question, suggestion or relevant contribution. An invitation to help is not a change of identity. ");
    }
    inline const TCHAR* ClosurePermittingClause()
    {
        return TEXT("\nKeep the topic, but respond from your own role. If a proposal assumes you have someone else's duties, knowledge or goals, clarify your part in character. An invitation to help is not a change of identity. If nothing is unresolved, a brief acknowledgement or goodbye is a complete turn; add a question or suggestion only when something still needs settling. ");
    }

    /**
     * bAllowClosure swaps the standing "continue with a useful question, suggestion or
     * relevant contribution" clause for one that accepts a bare acknowledgement when
     * nothing is unresolved. Offline experiment switch; the shipping path passes false
     * until the arm probe justifies a change.
     */
    FString SpokenContext(const FLocalLLMSceneRequest& Request, FName Speaker, bool bRehearsal=false,
        bool bAllowClosure=false);
    FString DecisionCue(const FLocalLLMSceneRequest& Request, const FString& Question,
        const TArray<FString>& Options, const TArray<int32>& Order, const FString& SelectedTrace);
    // Pure score remapping/aggregation, not game-authored semantic classification.
    bool NormalizeScores(const TArray<double>& Logits, const TArray<int32>& Order, TArray<double>& Out);
    int32 BestScore(const TArray<double>& Scores);
    bool Parse(const FString& Json, const FLocalLLMSceneRequest& Request, FLocalLLMScenePlan& Plan, FString& Error, bool bAllowPrimaryReaction=false);
    bool ValidatePlan(const FLocalLLMScenePlan& Plan, const FLocalLLMSceneRequest& Request, FString& Error, bool bAllowPrimaryReaction=false);
}
