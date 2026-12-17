// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
// Maintainer-only dependency prototype. Not wired into the live router.
#pragma once
#include "CoreMinimal.h"

namespace LocalLLMLookaheadSimulation
{
struct FBoundary
{
    FGuid ConversationId, ParentId, CandidateSessionId;
    FName CandidateId;
    uint64 ContextRevision = 1, HistoryRevision = 0;
    bool bEligible = true, bHeardCompleteParent = true, bPlayerHasFloor = false;
};

class FSlot
{
public:
    enum class EState { Empty, Generating, Ready, Invalidated, Promoted };
    EState State = EState::Empty;
    FString Text, Reason;
    FGuid GenerationId;

    bool Begin(const FBoundary& InBase, const FString& InParentText)
    {
        if (State == EState::Generating || State == EState::Ready ||
            !InBase.ConversationId.IsValid() || !InBase.ParentId.IsValid() ||
            !InBase.CandidateSessionId.IsValid() || InBase.CandidateId.IsNone() || !InBase.bEligible ||
            InBase.bPlayerHasFloor || InParentText.TrimStartAndEnd().IsEmpty() || InParentText.Len() > 8192)
            return false;
        Base = InBase; ParentText = InParentText;
        Text.Reset(); Reason.Reset(); GenerationId = FGuid::NewGuid(); State = EState::Generating;
        return true;
    }
    bool Complete(const FGuid& RequestId, const FString& Generated)
    {
        if (State != EState::Generating || RequestId != GenerationId) return false;
        if (Generated.TrimStartAndEnd().IsEmpty() || Generated.Len() > 4096)
        { Discard(TEXT("Invalid/over-budget generated reply")); return false; }
        Text = Generated; State = EState::Ready;
        return true;
    }
    void Discard(const FString& Why)
    {
        Text.Reset(); Reason = Why; State = EState::Invalidated;
    }
    bool Promote(const FBoundary& Now, const FString& DeliveredParent, const bool bParentCompleted)
    {
        if (State != EState::Ready) return false;
        if (Now.ConversationId != Base.ConversationId || Now.ParentId != Base.ParentId)
            Discard(TEXT("Stale conversation or parent"));
        else if (Now.CandidateId != Base.CandidateId || Now.CandidateSessionId != Base.CandidateSessionId)
            Discard(TEXT("Selected character/session changed"));
        else if (Now.bPlayerHasFloor) Discard(TEXT("Player has the floor"));
        else if (!Now.bEligible || !Now.bHeardCompleteParent) Discard(TEXT("Speaker/hearing eligibility changed"));
        else if (Now.ContextRevision != Base.ContextRevision) Discard(TEXT("External context changed"));
        else if (Now.HistoryRevision != Base.HistoryRevision + 1) Discard(TEXT("Unexpected heard-history mutation"));
        else if (!bParentCompleted || DeliveredParent != ParentText) Discard(TEXT("Parent did not finish as planned"));
        else { State = EState::Promoted; return true; }
        return false;
    }
private:
    FBoundary Base;
    FString ParentText;
};
}
