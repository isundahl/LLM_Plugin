// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ILocalTextToSpeechBackend.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Speech/LocalLLMSpeechTextUtils.h"
#include "UObject/Package.h"

#if PLATFORM_WINDOWS && LOCAL_MULTIMODAL_LLM_WITH_EXTERNAL_PROCESS_TTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMKittenNanoTest, "LocalMultimodalLLM.Speech.KittenNano",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMKittenNanoTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("LocalLLMRunKittenNano"))) return true;
    auto Backend = FLocalTextToSpeechBackendRegistry::Create(TEXT("kitten-nano"));
    if (!TestTrue(TEXT("Kitten Nano provider is registered"), Backend.IsValid())) return false;
    FLocalLLMTextToSpeechConfig Config;
    Config.Provider = TEXT("kitten-nano");
    Config.ModelPath = TEXT("Saved/Benchmarks/Kitten2Tiny/nano");
    Config.Threads = 4;
    Config.VoiceId = TEXT("Eleanor");
    Config.SpeakerReferencePath.Reset();
    FString Error;
    if (!Backend->Load(Config, Error)) { AddError(Error); return false; }
    FLocalLLMTextToSpeechRequest Request;
    Request.Text = TEXT("Take the spare lamp by the door.");
    FLocalTextToSpeechResult Result;
    for (const TCHAR* Voice : {TEXT("Eleanor"), TEXT("Vincent")})
    {
        Request.VoiceId = Voice;
        int32 StreamedSamples = 0;
        if (!Backend->Synthesize(Request, Result, Error, {}, [&](const FLocalLLMAudioChunk& Chunk)
            { StreamedSamples += Chunk.Samples.Num(); }))
        {
            AddError(Error);
            return false;
        }
        TestEqual(TEXT("Preset voice retains request identity"), Result.VoiceId, FString(Voice));
        TestEqual(TEXT("Native sample rate"), Result.Audio.SampleRate, 24000);
        TestTrue(TEXT("Nonempty mono PCM"), Result.Audio.IsValid() && Result.Audio.NumChannels == 1);
        TestEqual(TEXT("Streamed and final sample counts agree"), StreamedSamples, Result.Audio.Samples.Num());
    }
    Request.VoiceId = TEXT("unknown-voice");
    TestFalse(TEXT("Unknown voice rejected without fallback"), Backend->Synthesize(Request, Result, Error, {}, {}));
    Request.VoiceId = TEXT("Eleanor");
    Request.SpeakerReferencePath = TEXT("unused-reference.wav");
    TestFalse(TEXT("Reference audio is not silently ignored"), Backend->Synthesize(Request, Result, Error, {}, {}));
    Request.SpeakerReferencePath.Reset();
    int32 CancelChecks = 0;
    bool bPublishedCancelledPcm = false;
    TestFalse(TEXT("Cancelled request fails without PCM"), Backend->Synthesize(Request, Result, Error,
        [&]() { return ++CancelChecks >= 3; }, [&](const FLocalLLMAudioChunk&) { bPublishedCancelledPcm = true; }));
    TestFalse(TEXT("No PCM callback on cancellation"), bPublishedCancelledPcm);
    if (!Backend->Synthesize(Request, Result, Error, {}, {})) AddError(Error);
    Backend->Unload();
    return !HasAnyErrors();
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FLocalLLMTextToSpeechMockProviderTest,
    "LocalMultimodalLLM.Speech.TextToSpeechMockProvider",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMTextToSpeechMockProviderTest::RunTest(const FString&)
{
    const FLocalLLMTextToSpeechConfig DefaultConfig;
    TestEqual(TEXT("Default synthesis watchdog is finite"),
        DefaultConfig.SynthesisTimeoutSeconds, 30.0f);
    TestEqual(TEXT("Default audio ceiling gives healthy segments more headroom"),
        DefaultConfig.MaxGeneratedSeconds, 12.0f);
    TestEqual(TEXT("Short Pocket clauses honor the full configured audio budget"),
        LocalLLMSpeechTextUtils::SynthesisDurationBudget(TEXT("pocket-tts"), 12.0f, 12, 1.0f), 12.0);
    TestEqual(TEXT("Explicit smaller Pocket limits are preserved"),
        LocalLLMSpeechTextUtils::SynthesisDurationBudget(TEXT("pocket-tts"), 8.0f, 58, 1.0f), 8.0);
    TestEqual(TEXT("Non-Pocket text-sensitive budgets are unchanged"),
        LocalLLMSpeechTextUtils::SynthesisDurationBudget(TEXT("neutts-2e"), 12.0f, 12, 1.0f), 6.0);
    TestEqual(TEXT("Pocket duration is still bounded at the supported maximum"),
        LocalLLMSpeechTextUtils::SynthesisDurationBudget(TEXT("pocket-tts"), 100.0f, 12, 1.0f), 60.0);
    TestTrue(TEXT("Conversational loudness leveling is enabled by default"),
        DefaultConfig.bNormalizeOutputLoudness);
    TestEqual(TEXT("Default conversational loudness target remains bounded"),
        DefaultConfig.TargetOutputRmsDbfs, -24.0f);
    TestEqual(TEXT("Default loudness boost is bounded"),
        DefaultConfig.MaxOutputGainDb, 8.0f);
    TestEqual(TEXT("Default TTS sampling temperature favors stable speech"),
        DefaultConfig.SamplingTemperature, 0.70f);
    TestEqual(TEXT("Default TTS top-k limits token drift"),
        DefaultConfig.SamplingTopK, 30);
    TestEqual(TEXT("Default onset fade suppresses stream-boundary transients"),
        DefaultConfig.OutputFadeInMilliseconds, 40);
    TestEqual(TEXT("Default queued sentence pacing remains conversational"),
        DefaultConfig.InterSegmentPauseMilliseconds, 160);
    TestEqual(TEXT("Default queued speech is bounded before provider synthesis"),
        DefaultConfig.MaxQueuedSegmentCharacters, 96);
    TestTrue(TEXT("The provider-neutral voice catalog is optional by default"),
        DefaultConfig.Voices.IsEmpty());

    FLocalLLMTextToSpeechVoice CatalogVoice;
    CatalogVoice.VoiceId = TEXT("npc_voice");
    CatalogVoice.ReferencePath = TEXT("Voices/npc.wav");
    CatalogVoice.Language = TEXT("en");
    TestEqual(TEXT("Voice catalog entries retain stable IDs"), CatalogVoice.VoiceId,
        FString(TEXT("npc_voice")));

    ULocalLLMTextToSpeechComponent* VoiceComponent =
        NewObject<ULocalLLMTextToSpeechComponent>(GetTransientPackage());
    VoiceComponent->Config.Provider = TEXT("pocket-tts");
    const TArray<FString> BundledVoiceIds = VoiceComponent->GetConfiguredVoiceIds();
    TestEqual(TEXT("Pocket exposes four bundled voices without manual catalog entries"),
        BundledVoiceIds.Num(), 4);
    TestTrue(TEXT("Bundled Pocket female voice is discoverable"),
        BundledVoiceIds.Contains(TEXT("pocket-caro-davy")));
    TestTrue(TEXT("Bundled Pocket male voice is discoverable"),
        BundledVoiceIds.Contains(TEXT("pocket-stuart-bell")));
    FLocalLLMTextToSpeechRequest UnknownPocketVoice;
    UnknownPocketVoice.Text = TEXT("This must not use the wrong speaker.");
    UnknownPocketVoice.VoiceId = TEXT("missing-pocket-voice");
    TestFalse(TEXT("Unknown Pocket voices fail before provider dispatch"),
        VoiceComponent->SynthesizeSpeech(UnknownPocketVoice, {}, TEXT("test-character")).IsValid());

    const FString LongSentence =
        TEXT("That's the reward notice for two notorious outlaws: Laura Bullion and Harry Longbaugh, ")
        TEXT("who are wanted by the Marshal's office.");
    const TArray<FString> Segments =
        LocalLLMSpeechTextUtils::SplitQueuedSpeech(LongSentence, 100, 0.58f);
    TestEqual(TEXT("Long batch speech is split once"), Segments.Num(), 2);
    if (Segments.Num() == 2)
    {
        TestTrue(TEXT("The first balanced clause is slightly longer"),
            Segments[0].Len() > Segments[1].Len());
        TestTrue(TEXT("The split preserves the first fugitive"),
            Segments[0].Contains(TEXT("Laura Bullion")));
        TestTrue(TEXT("The split preserves the second fugitive"),
            Segments[1].Contains(TEXT("Harry Longbaugh")));
        TestEqual(TEXT("Natural splitting preserves the complete text"),
            FString::Join(Segments, TEXT(" ")), LongSentence);
    }
    TestEqual(TEXT("Short speech remains one segment"),
        LocalLLMSpeechTextUtils::SplitQueuedSpeech(TEXT("Why do you ask?"), 100, 0.58f).Num(), 1);
    TestEqual(TEXT("Zero segment limit disables splitting"),
        LocalLLMSpeechTextUtils::SplitQueuedSpeech(LongSentence, 0, 0.58f).Num(), 1);

    const FString AliasSentence =
        TEXT("Those are reward notices for two fugitives: Laura Bullion, alias Della Rose, ")
        TEXT("is a woman wanted for $500, and Harry Longbaugh, alias the Sundance Kid, ")
        TEXT("is a man wanted for $4,000.");
    const TArray<FString> AliasSegments =
        LocalLLMSpeechTextUtils::SplitQueuedSpeech(AliasSentence, 100, 0.58f);
    TestEqual(TEXT("Long alias sentence is kept in bounded synthesis segments"), AliasSegments.Num(), 3);
    if (AliasSegments.Num() == 3)
    {
        TestEqual(TEXT("Alias sentence text is preserved"),
            FString::Join(AliasSegments, TEXT(" ")), AliasSentence);
    }

    const FString DriftProneSentence =
        TEXT("It's quiet here, but I know the way to keep the ledger straight and protect your secrets from prying eyes.");
    const TArray<FString> DriftProneSegments =
        LocalLLMSpeechTextUtils::SplitQueuedSpeech(DriftProneSentence, 100, 0.58f);
    TestEqual(TEXT("A request just over the limit is split to prevent TTS tail drift"),
        DriftProneSegments.Num(), 2);
    TestEqual(TEXT("Tail-drift sentence text is preserved"),
        FString::Join(DriftProneSegments, TEXT(" ")), DriftProneSentence);

    const FString CutoffRegressionSentence =
        TEXT("One is for Laura Bullion, who is wanted for train and bank robbery, and the U.S. Marshal's office offers a reward of five hundred dollars for her capture.");
    const TArray<FString> CutoffRegressionSegments =
        LocalLLMSpeechTextUtils::SplitQueuedSpeech(CutoffRegressionSentence, 96, 0.58f);
    TestTrue(TEXT("The sentence that previously hit the eight-second Pocket ceiling is split"),
        CutoffRegressionSegments.Num() > 1);
    TestEqual(TEXT("Cutoff-regression splitting preserves the complete sentence"),
        FString::Join(CutoffRegressionSegments, TEXT(" ")), CutoffRegressionSentence);
    for (const FString& Segment : CutoffRegressionSegments)
    {
        TestTrue(TEXT("Every cutoff-regression segment stays inside the configured character bound"),
            Segment.Len() <= 96);
    }

    double BatchSeconds = 0.0;
    const FString GroupRegression=TEXT("I will check the bridge structure now. It needs to be sound before we move the mail.");
    for(int32 Limit:{64,96})
    {
        const auto Parts=LocalLLMSpeechTextUtils::SplitQueuedSpeech(GroupRegression,Limit,0.58f);
        TestEqual(TEXT("Complete sentences precede balanced clause splitting"),Parts.Num(),2);
        if(Parts.Num()==2)TestEqual(TEXT("First request has no dangling next-sentence prefix"),Parts[0],FString(TEXT("I will check the bridge structure now.")));
        TestEqual(TEXT("Delivered text offsets remain reproducible"),FString::Join(Parts,TEXT(" ")),GroupRegression);
    }
    TestEqual(TEXT("Initials and titles are not artificial sentence boundaries"),
        LocalLLMSpeechTextUtils::SplitQueuedSpeech(TEXT("Dr. Taro works for the U.S. Marshal."),96,0.58f).Num(),1);
    const FString QuotedGroup = TEXT("\"Ada, starting with the westbound parcels makes sense given the quiet start to the day. Shall we check the labels before we begin sorting them?\"");
    const auto QuotedParts = LocalLLMSpeechTextUtils::SplitQueuedSpeech(QuotedGroup, 96, 0.58f);
    TestEqual(TEXT("Quoted group reply is split into whole sentences"), QuotedParts.Num(), 2);
    TestEqual(TEXT("Synthesis preparation never changes original receipt text"), FString::Join(QuotedParts, TEXT(" ")), QuotedGroup);
    TestEqual(TEXT("A closing quote is not a terminal punctuation cue"),
        LocalLLMSpeechTextUtils::PreparePocketSynthesisText(TEXT("The labels are ready\"")), FString(TEXT("The labels are ready.")));
    TestEqual(TEXT("Opening wrapper quote from a split reply is not synthesized"),
        LocalLLMSpeechTextUtils::PreparePocketSynthesisText(TEXT("\"Ada, the mail is ready.")), FString(TEXT("Ada, the mail is ready.")));
    TestEqual(TEXT("Curly wrapper quotes retain question prosody"),
        LocalLLMSpeechTextUtils::PreparePocketSynthesisText(TEXT("\u201cShall we check the labels?\u201d")), FString(TEXT("Shall we check the labels?")));
    TestEqual(TEXT("Internal quotes and apostrophes are preserved"),
        LocalLLMSpeechTextUtils::PreparePocketSynthesisText(TEXT("Taro's note says \"ready\" now.")), FString(TEXT("Taro's note says \"ready\" now.")));
    TestTrue(TEXT("Formatting-only input does not become spoken punctuation"),
        LocalLLMSpeechTextUtils::PreparePocketSynthesisText(TEXT(" \"\u201d ")).IsEmpty());
    TestTrue(TEXT("A ten-second waveform fits the new default"),
        LocalLLMSpeechTextUtils::ValidateBatchDuration(240000, 24000, 1, DefaultConfig.MaxGeneratedSeconds, BatchSeconds));
    TestFalse(TEXT("The new default still rejects audio beyond twelve seconds"),
        LocalLLMSpeechTextUtils::ValidateBatchDuration(288480, 24000, 1, DefaultConfig.MaxGeneratedSeconds, BatchSeconds));
    TestTrue(TEXT("A completed batch inside its limit is accepted"),
        LocalLLMSpeechTextUtils::ValidateBatchDuration(192000, 24000, 1, 8.0, BatchSeconds));
    TestEqual(TEXT("Accepted batch duration is measured"), BatchSeconds, 8.0);
    TestFalse(TEXT("An oversized completed batch is rejected before publication"),
        LocalLLMSpeechTextUtils::ValidateBatchDuration(192480, 24000, 1, 8.0, BatchSeconds));
    TestTrue(TEXT("Rejected batch reports its actual duration"), BatchSeconds > 8.0);

    TestTrue(TEXT("Mock TTS provider is registered"),
        FLocalTextToSpeechBackendRegistry::GetRegisteredProviders().Contains(TEXT("mock")));
#if LOCAL_MULTIMODAL_LLM_WITH_SHERPA
    TestTrue(TEXT("Native Pocket TTS provider is registered"),
        FLocalTextToSpeechBackendRegistry::GetRegisteredProviders().Contains(TEXT("pocket-tts")));
#endif

    TUniquePtr<ILocalTextToSpeechBackend> Backend = FLocalTextToSpeechBackendRegistry::Create(TEXT("mock"));
    TestNotNull(TEXT("Mock TTS provider can be created"), Backend.Get());
    if (!Backend) return false;

    FLocalLLMTextToSpeechConfig Config;
    Config.Provider = TEXT("mock");
    Config.VoiceId = TEXT("default_voice");
    Config.OutputSampleRate = 16000;
    Config.ChunkMilliseconds = 50;

    FString Error;
    TestTrue(TEXT("Mock TTS provider loads"), Backend->Load(Config, Error));
    TestTrue(TEXT("Load has no error"), Error.IsEmpty());

    FLocalLLMTextToSpeechRequest Request;
    Request.Text = TEXT("Hello from the provider-neutral text-to-speech test.");
    Request.VoiceId = TEXT("test_voice");

    FLocalLLMTextToSpeechRequest WarmupRequest;
    WarmupRequest.Text = TEXT("Ready.");
    WarmupRequest.VoiceId = Config.VoiceId;
    FString WarmupError;
    TestTrue(TEXT("Provider-neutral silent voice prewarm succeeds"),
        Backend->PrewarmVoice(WarmupRequest, WarmupError, []() { return false; }));
    TestTrue(TEXT("Voice prewarm has no error"), WarmupError.IsEmpty());

    FLocalTextToSpeechResult Result;
    TArray<FLocalLLMAudioChunk> Chunks;
    const bool bSynthesized = Backend->Synthesize(Request, Result, Error,
        []() { return false; },
        [&Chunks](const FLocalLLMAudioChunk& Chunk) { Chunks.Add(Chunk); });

    TestTrue(TEXT("Mock synthesis succeeds"), bSynthesized);
    TestTrue(TEXT("Synthesis has no error"), Error.IsEmpty());
    TestTrue(TEXT("Complete PCM is valid"), Result.Audio.IsValid());
    TestEqual(TEXT("Requested sample rate is honored"), Result.Audio.SampleRate, 16000);
    TestEqual(TEXT("Mock output is mono"), Result.Audio.NumChannels, 1);
    TestEqual(TEXT("Per-request voice overrides config"), Result.VoiceId, FString(TEXT("test_voice")));
    TestTrue(TEXT("Synthesis emits streaming chunks"), Chunks.Num() > 1);

    int32 StreamedSampleCount = 0;
    for (int32 Index = 0; Index < Chunks.Num(); ++Index)
    {
        TestEqual(TEXT("Chunk sequence is contiguous"), Chunks[Index].SequenceNumber, Index);
        TestEqual(TEXT("Chunk sample rate is stable"), Chunks[Index].SampleRate, Result.Audio.SampleRate);
        TestEqual(TEXT("Chunk channel count is stable"), Chunks[Index].NumChannels, Result.Audio.NumChannels);
        StreamedSampleCount += Chunks[Index].Samples.Num();
    }
    TestEqual(TEXT("Streamed chunks cover complete output"), StreamedSampleCount, Result.Audio.Samples.Num());

    FLocalTextToSpeechResult CancelledResult;
    FString CancelError;
    const bool bCancelledSucceeded = Backend->Synthesize(Request, CancelledResult, CancelError,
        []() { return true; }, {});
    TestFalse(TEXT("Cancellation stops synthesis"), bCancelledSucceeded);
    TestTrue(TEXT("Cancellation reports its reason"), CancelError.Contains(TEXT("cancelled")));

    Backend->Unload();
    return true;
}

#endif
