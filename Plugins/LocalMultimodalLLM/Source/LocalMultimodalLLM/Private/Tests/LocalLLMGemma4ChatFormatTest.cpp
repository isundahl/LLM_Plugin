// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#include "Models/LocalLLMGemma4ChatFormat.h"
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMGemma4ChatFormatTest,"LocalMultimodalLLM.Models.Gemma4ChatFormat",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMGemma4ChatFormatTest::RunTest(const FString&)
{
    const TArray<TPair<FString,FString>> Turns={{TEXT("system"),TEXT("Coordinate the scene.")},
        {TEXT("user"),TEXT("Hello")},{TEXT("assistant"),TEXT("Welcome")},{TEXT("user"),TEXT("Continue")}};
    TestEqual(TEXT("Canonical no-think text framing"),FormatLocalLLMGemma4Chat(Turns,false),
        FString(TEXT("<|turn>system\nCoordinate the scene.<turn|>\n<|turn>user\nHello<turn|>\n")
            TEXT("<|turn>model\nWelcome<turn|>\n<|turn>user\nContinue<turn|>\n<|turn>model\n")));
    TestFalse(TEXT("No duplicate BOS; native tokenizer adds it"),FormatLocalLLMGemma4Chat(Turns,false).Contains(TEXT("<bos>")));
    TestFalse(TEXT("E2B no-think has no thought prefix"),FormatLocalLLMGemma4Chat(Turns,false).Contains(TEXT("<|think|>")));
    TestTrue(TEXT("Explicit thinking token in first system turn"),FormatLocalLLMGemma4Chat(Turns,true).StartsWith(
        TEXT("<|turn>system\n<|think|>\nCoordinate the scene.")));
    TestTrue(TEXT("Thinking without a system message gets a system turn"),FormatLocalLLMGemma4Chat({{TEXT("user"),TEXT("Hello")}},true).StartsWith(
        TEXT("<|turn>system\n<|think|>\n<turn|>\n<|turn>user\n")));
    return !HasAnyErrors();
}
#endif
