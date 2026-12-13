// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#include "Models/LocalLLMLingChatFormat.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMLingChatFormatTest, "LocalMultimodalLLM.Models.LingChatFormat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMLingChatFormatTest::RunTest(const FString&)
{
    TArray<TPair<FString,FString>> Turns = {{TEXT("system"),TEXT("You are Taro.")},
        {TEXT("user"),TEXT("Hello")}, {TEXT("assistant"),TEXT("Welcome")}, {TEXT("user"),TEXT("Continue")}};
    const FString Expected = TEXT("<role>SYSTEM</role>You are Taro.\ndetailed thinking off<|role_end|>")
        TEXT("<role>HUMAN</role>Hello<|role_end|><role>ASSISTANT</role>\n<think></think>Welcome<|role_end|>")
        TEXT("<role>HUMAN</role>Continue<|role_end|><role>ASSISTANT</role>\n<think></think>");
    TestEqual(TEXT("No-think directive, attributed history, and generation prefix"), FormatLocalLLMLingChat(Turns,false), Expected);
    Turns.RemoveAt(0);
    TestTrue(TEXT("Missing system gets thinking directive"), FormatLocalLLMLingChat(Turns,true).StartsWith(
        TEXT("<role>SYSTEM</role>detailed thinking on<|role_end|>")));
    TestTrue(TEXT("Thinking generation prefix"), FormatLocalLLMLingChat(Turns,true).EndsWith(TEXT("<role>ASSISTANT</role>\n<think>")));
    return !HasAnyErrors();
}
#endif
