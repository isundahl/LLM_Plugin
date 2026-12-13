// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/LocalLLMLookaheadSlot.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMLookaheadSlotTest,
    "LocalMultimodalLLM.GroupConversation.LookaheadDependencyPrototype",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMLookaheadSlotTest::RunTest(const FString&)
{
    using namespace LocalLLMLookaheadSimulation;
    FBoundary Base; Base.ConversationId = FGuid::NewGuid(); Base.ParentId = FGuid::NewGuid();
    Base.CandidateId = TEXT("Taro"); Base.CandidateSessionId = FGuid::NewGuid();
    const FString Parent = TEXT("Delivered parent.");
    FBoundary Boundary = Base; ++Boundary.HistoryRevision;
    FSlot Slot;
    TestTrue(TEXT("One draft begins"), Slot.Begin(Base, Parent));
    TestFalse(TEXT("Second pending draft refused"), Slot.Begin(Base, Parent));
    const FGuid OldRequest = Slot.GenerationId;
    Slot.Discard(TEXT("Player started speaking during generation"));
    TestFalse(TEXT("Late generation cannot resurrect cancelled draft"), Slot.Complete(OldRequest, TEXT("Stale reply")));
    TestTrue(TEXT("New plan can reuse empty capacity"), Slot.Begin(Base, Parent));
    TestFalse(TEXT("Old generation cannot complete new slot"), Slot.Complete(OldRequest, TEXT("Stale reply")));
    TestFalse(TEXT("Unfinished inference cannot be promoted"), Slot.Promote(Boundary, Parent, true));
    TestTrue(TEXT("Fresh result accepted"), Slot.Complete(Slot.GenerationId, TEXT("Ready reply")));
    TestTrue(TEXT("Matching complete receipt promotes"), Slot.Promote(Boundary, Parent, true));
    TestFalse(TEXT("Promotion is one-shot"), Slot.Promote(Boundary, Parent, true));
    auto Reject = [&](const TCHAR* Label, FBoundary Changed, FString Delivered, bool bCompleted)
    {
        FSlot Draft; Draft.Begin(Base, Parent); Draft.Complete(Draft.GenerationId, TEXT("Must not play"));
        TestFalse(Label, Draft.Promote(Changed, Delivered, bCompleted));
        TestTrue(TEXT("Rejected text is cleared"), Draft.Text.IsEmpty());
    };
    Reject(TEXT("Partial parent rejected"), Boundary, TEXT("Delivered"), false);
    FBoundary Changed = Boundary; Changed.bPlayerHasFloor = true;
    Reject(TEXT("Player floor wins"), Changed, Parent, true);
    Changed = Boundary; ++Changed.ContextRevision;
    Reject(TEXT("Changed world/profile invalidates"), Changed, Parent, true);
    Changed = Boundary; ++Changed.HistoryRevision;
    Reject(TEXT("Extra history mutation invalidates"), Changed, Parent, true);
    Changed = Boundary; Changed.bHeardCompleteParent = false;
    Reject(TEXT("Missing part of parent invalidates"), Changed, Parent, true);
    Changed = Boundary; Changed.bEligible = false;
    Reject(TEXT("Unready/out-of-range NPC invalidates"), Changed, Parent, true);
    Changed = Boundary; Changed.ConversationId = FGuid::NewGuid();
    Reject(TEXT("Old conversation rejected"), Changed, Parent, true);
    Changed = Boundary; Changed.ParentId = FGuid::NewGuid();
    Reject(TEXT("Wrong parent rejected"), Changed, Parent, true);
    Changed = Boundary; Changed.CandidateId = TEXT("Mina");
    Reject(TEXT("Reply cannot be rerouted to a different character"), Changed, Parent, true);
    Changed = Boundary; Changed.CandidateSessionId = FGuid::NewGuid();
    Reject(TEXT("Recreated session invalidates old reply"), Changed, Parent, true);
    FSlot Bounded; Bounded.Begin(Base, Parent);
    TestFalse(TEXT("Oversized reply rejected"), Bounded.Complete(Bounded.GenerationId, FString::ChrN(4097, TEXT('x'))));
    return !HasAnyErrors();
}
#endif
