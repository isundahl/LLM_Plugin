// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_POCKET_NATIVE
#include "ILocalTextToSpeechBackend.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMPocket18MTest, "LocalMultimodalLLM.Native.Pocket18M",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMPocket18MTest::RunTest(const FString&)
{
    FLocalLLMTextToSpeechConfig Config;
    Config.Provider = TEXT("pocket-tts");
    Config.ModelPath = TEXT("Models/PocketTTS/english_18m_refl_2026-10");
    Config.ChunkMilliseconds = 20;
    auto Backend = FLocalTextToSpeechBackendRegistry::Create(Config.Provider);
    auto Shared = FLocalTextToSpeechBackendRegistry::Create(Config.Provider);
    FString Error;
    if (!TestTrue(TEXT("Embedded runtime loads"), Backend && Backend->Load(Config, Error))) { AddError(Error); return false; }
    if (!TestTrue(TEXT("Second NPC shares compatible runtime"), Shared && Shared->Load(Config, Error))) { AddError(Error); return false; }
    for (const TCHAR* Voice : { TEXT("pocket-caro-davy"), TEXT("pocket-bill-boerst"),
        TEXT("pocket-peter-yearsley"), TEXT("pocket-stuart-bell") })
    {
        FLocalLLMTextToSpeechRequest Request;
        Request.Text = TEXT("The parcel arrived this morning.");
        Request.VoiceId = Voice;
        Request.SpeakerReferencePath = FString::Printf(TEXT("Plugin:/Content/LocalMultimodalLLM/Voices/%s.wav"), Voice);
        TestTrue(TEXT("Voice prewarms without publishing audio"), Backend->PrewarmVoice(Request, Error, {}));
        FLocalTextToSpeechResult Result;
        TArray<float> Stream;
        int32 Sequence = 0;
        const double Start = FPlatformTime::Seconds();
        double First = -1;
        const bool Ok = Backend->Synthesize(Request, Result, Error, {},
            [&](const FLocalLLMAudioChunk& Chunk)
            {
                if (First < 0) First = FPlatformTime::Seconds() - Start;
                TestEqual(TEXT("Contiguous PCM sequence"), Chunk.SequenceNumber, Sequence++);
                TestEqual(TEXT("Native 24k output"), Chunk.SampleRate, 24000);
                Stream.Append(Chunk.Samples);
            });
        TestTrue(TEXT("Bundled voice speaks"), Ok);
        if (!Ok) AddError(Error);
        TestTrue(TEXT("Valid final PCM"), Result.Audio.IsValid());
        TestEqual(TEXT("PCM stream equals final sample count"), Stream.Num(), Result.Audio.Samples.Num());
        TestTrue(TEXT("Streaming and final waveform are identical"), Stream == Result.Audio.Samples);
        if (!Stream.IsEmpty())
        {
            TestTrue(TEXT("First sample is faded"), FMath::Abs(Stream[0]) < 1.e-6f);
            TestTrue(TEXT("Final sample is faded"), FMath::Abs(Stream.Last()) < 1.e-6f);
        }
        AddInfo(FString::Printf(TEXT("%s first chunk %.1f ms; total %.1f ms"), Voice,
            First * 1000, (FPlatformTime::Seconds() - Start) * 1000));
        bool Cancel = false;
        FLocalTextToSpeechResult Interrupted;
        TestFalse(TEXT("Mid-stream interruption fails cleanly"), Backend->Synthesize(Request, Interrupted, Error,
            [&]() { return Cancel; }, [&](const FLocalLLMAudioChunk&) { Cancel = true; }));
        TestTrue(TEXT("Cancellation reason preserved"), Error.Contains(TEXT("cancelled")));
        TestFalse(TEXT("Cancelled request does not return complete PCM"), Interrupted.Audio.IsValid());
    }
    Backend->Unload();
    FLocalLLMTextToSpeechRequest Request;
    Request.Text = TEXT("We can continue after the interruption.");
    Request.SpeakerReferencePath = TEXT("Plugin:/Content/LocalMultimodalLLM/Voices/pocket-caro-davy.wav");
    FLocalTextToSpeechResult Result;
    TestTrue(TEXT("Remaining owner still synthesizes after peer unload"), Shared->Synthesize(Request, Result, Error, {}, {}));
    int32 CancelChecks=0,EarlyCallbacks=0;
    TestFalse(TEXT("Cancellation before onset does not publish a finished clip"),Shared->Synthesize(Request,Result,Error,
        [&](){return ++CancelChecks>1;},[&](const FLocalLLMAudioChunk&){++EarlyCallbacks;}));
    TestEqual(TEXT("No early PCM escapes pre-onset cancellation"),EarlyCallbacks,0);
    TestFalse(TEXT("Early cancellation returns no complete waveform"),Result.Audio.IsValid());
    TestTrue(TEXT("Recovery after pre-onset cancellation"),Shared->Synthesize(Request,Result,Error,{},{}));
    TestTrue(TEXT("Resampling config loads"), [&]() { Config.OutputSampleRate = 16000; return Backend->Load(Config, Error); }());
    TArray<float> Resampled;
    TestTrue(TEXT("Explicit rate override succeeds"), Backend->Synthesize(Request, Result, Error, {},
        [&](const FLocalLLMAudioChunk& C) { Resampled.Append(C.Samples); }));
    TestEqual(TEXT("Override output rate"), Result.Audio.SampleRate, 16000);
    TestTrue(TEXT("Resampled stream equals final PCM"), Resampled == Result.Audio.Samples);
    Config.MaxGeneratedSeconds = 1;
    TestTrue(TEXT("Duration guard config loads"), Backend->Load(Config, Error));
    Request.Text = TEXT("This deliberately long sentence should exceed its one second safety budget.");
    TestFalse(TEXT("Audio duration guard rejects truncated output"), Backend->Synthesize(Request, Result, Error, {}, {}));
    TestTrue(TEXT("Duration failure is actionable"), Error.Contains(TEXT("safety budget")));
    return !HasAnyErrors();
}
#endif
