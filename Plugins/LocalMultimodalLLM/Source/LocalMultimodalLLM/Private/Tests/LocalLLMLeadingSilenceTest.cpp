// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Speech/LocalLLMLeadingSilenceGate.h"
#include "LocalLLMTypes.h"
#include "HAL/PlatformTime.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMLeadingSilenceTest,"LocalMultimodalLLM.Speech.LeadingSilenceGate",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMLeadingSilenceTest::RunTest(const FString&)
{
    const int32 Rate=24000;
    auto Tone=[](TArray<float>& A,int32 N,float Gain){for(int32 I=0;I<N;++I)A.Add(Gain*FMath::Sin(I*.17f));};
    TArray<float> Input;Input.AddZeroed(Rate*400/1000);Tone(Input,Rate/10,.01f);
    Input.AddZeroed(Rate/10);Tone(Input,Rate/10,.01f);Input.AddZeroed(Rate/10);
    TArray<float> Reference;
    for(int32 Chunk:{1,17,120,479,480,4800,100000})
    {
        FLocalLLMLeadingSilenceGate Gate;TArray<float> Out;
        for(int32 I=0;I<Input.Num();I+=Chunk)Gate.Append(Input.GetData()+I,FMath::Min(Chunk,Input.Num()-I),Out);
        Gate.Finish(Out);
        TestEqual(TEXT("Only the initial quiet prefix is removed; 40 ms pre-roll retained"),Gate.GetTrimmedSamples(),Rate*360/1000);
        TArray<float> Expected;Expected.Append(Input.GetData()+Gate.GetTrimmedSamples(),Input.Num()-Gate.GetTrimmedSamples());
        TestTrue(TEXT("Speech, internal pauses and entire trailing tail remain byte-identical"),Expected==Out);
        if(Reference.IsEmpty())Reference=Out;else TestTrue(TEXT("Independent of callback/chunk boundaries"),Reference==Out);
        TestTrue(TEXT("Scratch is bounded to one second"),Gate.GetPeakBufferedSamples()<=Rate);
    }
    TArray<float> Immediate;Tone(Immediate,Rate/10,.1f);
    FLocalLLMLeadingSilenceGate Fast;TArray<float> FastOut;Fast.Append(Immediate.GetData(),Immediate.Num(),FastOut);Fast.Finish(FastOut);
    TestTrue(TEXT("No fixed initial cut on immediate speech"),Immediate==FastOut);
    TArray<float> Spike;Tone(Spike,Rate*15/1000,.01f);Spike.AddZeroed(Rate*400/1000);Tone(Spike,Rate/10,.01f);
    FLocalLLMLeadingSilenceGate Transient;TArray<float> Clean;Transient.Append(Spike.GetData(),Spike.Num(),Clean);Transient.Finish(Clean);
    TestEqual(TEXT("A short codec transient does not open the onset gate"),Transient.GetTrimmedSamples(),Rate*375/1000);
    TArray<float> Soft;Soft.AddZeroed(Rate/5);Tone(Soft,Rate/10,.0003f);Tone(Soft,Rate/10,.02f);
    FLocalLLMLeadingSilenceGate Quiet;TArray<float> QuietOut;Quiet.Append(Soft.GetData(),Soft.Num(),QuietOut);Quiet.Finish(QuietOut);
    TestEqual(TEXT("Quiet initial phoneme opens the gate before a louder vowel"),Quiet.GetTrimmedSamples(),Rate*160/1000);
    TArray<float> Silent;Silent.AddZeroed(Rate*3/2);
    FLocalLLMLeadingSilenceGate Fallback;TArray<float> SilentOut;Fallback.Append(Silent.GetData(),Silent.Num(),SilentOut);Fallback.Finish(SilentOut);
    TestTrue(TEXT("No detected onset retains original audio rather than dropping an utterance"),SilentOut==Silent);
    TestTrue(TEXT("Long silence uses bounded fail-open"),Fallback.FellBack());
    TestEqual(TEXT("Maximum buffered scratch"),Fallback.GetPeakBufferedSamples(),Rate);
    FLocalLLMLeadingSilenceGate Short;TArray<float> ShortOut;Short.Append(Silent.GetData(),123,ShortOut);Short.Finish(ShortOut);
    TestEqual(TEXT("Short all-quiet clip survives final flush"),ShortOut.Num(),123);
    TestFalse(TEXT("Speaker verification remains opt-in by default"),FLocalLLMSpeakerVerificationConfig().bUseSpeakerProfile);
    const double Start=FPlatformTime::Seconds();
    for(int32 I=0;I<1000;++I){FLocalLLMLeadingSilenceGate G;TArray<float> O;G.Append(Input.GetData(),Input.Num(),O);G.Finish(O);}
    AddInfo(FString::Printf(TEXT("Leading gate only: %.4f ms/utterance over 1000 synthetic runs (not model or playback timing)"),(FPlatformTime::Seconds()-Start))); // seconds/1000*1000
    return !HasAnyErrors();
}
#endif
