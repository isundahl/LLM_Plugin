// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Dialogue/LocalLLMConversationDiagnostics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMConversationDiagnosticsTest,"LocalMultimodalLLM.Diagnostics.GroupHandoff",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMConversationDiagnosticsTest::RunTest(const FString&)
{
    using namespace LocalLLMConversationDiagnostics;
    FString Previous;double Changed=0,Logged=0;
    TestTrue(TEXT("First state is visible"),Poll(TEXT("waiting-player"),10,Previous,Changed,Logged));
    for(int32 I=1;I<500;++I)
        TestFalse(TEXT("No per-frame repeat"),Poll(TEXT("waiting-player"),10+I*.01,Previous,Changed,Logged));
    TestTrue(TEXT("Unchanged wait has a five-second heartbeat"),Poll(TEXT("waiting-player"),15,Previous,Changed,Logged));
    TestEqual(TEXT("Heartbeat preserves time since real state change"),Changed,10.0);
    TestTrue(TEXT("New request/state reports immediately"),Poll(TEXT("planning-next"),15.01,Previous,Changed,Logged));
    TestEqual(TEXT("Transition resets change age"),Changed,15.01);
    TestEqual(TEXT("Dialogue cannot inject extra log lines"),SingleLine(TEXT("Ada\r\nTaro\t?")),FString(TEXT("Ada  Taro ?")));
    TestTrue(TEXT("Long text is bounded and explicitly marked"),SingleLine(FString::ChrN(5000,'x')).Len()<1100);
    TestTrue(TEXT("Truncation marker"),SingleLine(TEXT("123456"),3).EndsWith(TEXT("[truncated]")));
    FLocalLLMScenePlan P;P.Floor=ELocalLLMSceneFloor::WaitForPlayer;
    TestTrue(TEXT("Player floor with no backup is explicit"),PlanSummary(P).Contains(TEXT("floor=Player responder=None backup=None")));
    P.PlayerSilenceBackup=TEXT("Ada");
    TestTrue(TEXT("Backup is not mislabeled as primary responder"),PlanSummary(P).Contains(TEXT("floor=Player responder=None backup=Ada")));
    P.Floor=ELocalLLMSceneFloor::Respond;P.PrimaryResponder=TEXT("Taro");P.PlayerSilenceBackup=NAME_None;
    TestTrue(TEXT("NPC choice is named"),PlanSummary(P).Contains(TEXT("floor=NPC responder=Taro")));
    P.Floor=ELocalLLMSceneFloor::End;P.PrimaryResponder=NAME_None;
    TestTrue(TEXT("End differs from Player wait"),PlanSummary(P).Contains(TEXT("floor=End")));
    return !HasAnyErrors();
}
#endif
