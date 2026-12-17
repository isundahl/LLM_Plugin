// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "Misc/ScopeExit.h"
#include "Sound/SoundWaveProcedural.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FLocalLLMTextToSpeechPlaybackTest,
    "LocalMultimodalLLM.Speech.TextToSpeechProceduralPlayback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMTextToSpeechPlaybackTest::RunTest(const FString&)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Transient playback test world is created"), World)) return false;

    AActor* Actor = World->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("Playback owner is created"), Actor))
    {
        World->DestroyWorld(false);
        return false;
    }
    ULocalLLMTextToSpeechComponent* Component = NewObject<ULocalLLMTextToSpeechComponent>(Actor);
    Actor->AddInstanceComponent(Component);
    Component->RegisterComponent();

    TestTrue(TEXT("Automatic playback is the default"), Component->bAutoPlayAudio);
    FLocalLLMAudioChunk Chunk;
    Chunk.SampleRate = 24000;
    Chunk.NumChannels = 1;
    Chunk.SequenceNumber = 0;
    Chunk.Samples = {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f};
    TestTrue(TEXT("Valid float PCM is accepted for playback"), Component->PlayAudioChunk(Chunk));
    TestNotNull(TEXT("Procedural sound wave is created lazily"), Component->GetSpeechSoundWave());
    TestNotNull(TEXT("Actor-attached audio component is created lazily"), Component->GetSpeechAudioComponent());
    if (USoundWaveProcedural* Wave = Component->GetSpeechSoundWave())
    {
        TestEqual(TEXT("Playback sample rate follows the chunk"), Wave->GetSampleRateForCurrentPlatform(), 24000.0f);
        TestEqual(TEXT("Float samples are queued as 16-bit PCM"), Wave->GetAvailableAudioByteCount(),
            Chunk.Samples.Num() * static_cast<int32>(sizeof(int16)));
    }

    Component->StopSpeechPlayback();
    Component->DestroyComponent();
    World->DestroyWorld(false);
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FLocalLLMTwoRequestPlaybackTest,
    "LocalMultimodalLLM.Speech.TwoRequestPlaybackAfterStop",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMTwoRequestPlaybackTest::RunTest(const FString&)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Playback test world"), World)) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    // Drive the procedural render callbacks ourselves to check the exact PCM order.
    World->bAllowAudioPlayback = false;
    AActor* Actor = World->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("Playback owner"), Actor)) return false;
    auto* Speech = NewObject<ULocalLLMTextToSpeechComponent>(Actor);
    Actor->AddInstanceComponent(Speech);
    Speech->RegisterComponent();

    constexpr int32 FrameSamples = 1024;
    FLocalLLMAudioChunk Audio;
    Audio.SampleRate = 24000;
    Audio.NumChannels = 1;
    Audio.SequenceNumber = 0;
    Audio.Samples.Init(0.125f, 2 * FrameSamples);
    if (!TestTrue(TEXT("Previous utterance queues"), Speech->PlayAudioChunk(Audio))) return false;
    USoundWaveProcedural* OldWave = Speech->GetSpeechSoundWave();
    if (!TestNotNull(TEXT("Previous utterance has a wave"), OldWave)) return false;
    TArray<int16> Rendered;
    Rendered.SetNumZeroed(FrameSamples);
    auto RenderAndCheck = [&](USoundWaveProcedural* Wave, float Expected, const TCHAR* Label)
    {
        TestEqual(Label, Wave->GeneratePCMData(reinterpret_cast<uint8*>(Rendered.GetData()), FrameSamples),
            FrameSamples * static_cast<int32>(sizeof(int16)));
        const int16 ExpectedSample = static_cast<int16>(FMath::RoundToInt(Expected * MAX_int16));
        TestTrue(Label, !Rendered.ContainsByPredicate([ExpectedSample](int16 Sample) {
            return Sample != ExpectedSample;
        }));
    };

    RenderAndCheck(OldWave, 0.125f, TEXT("Half of the interrupted utterance renders"));
    Speech->StopSpeechPlayback();

    Audio.Samples.Init(0.25f, 2 * FrameSamples);
    if (!TestTrue(TEXT("First sentence queues after stop"), Speech->PlayAudioChunk(Audio))) return false;
    USoundWaveProcedural* NewWave = Speech->GetSpeechSoundWave();
    if (!TestNotNull(TEXT("First sentence has a wave"), NewWave)) return false;
    TestNotEqual(TEXT("A real stop does not reuse the reset wave"), NewWave, OldWave);
    RenderAndCheck(NewWave, 0.25f, TEXT("First half of sentence one renders"));

    Audio.Samples.Init(-0.25f, 2 * FrameSamples);
    if (!TestTrue(TEXT("Second sentence queues as a new request"), Speech->PlayAudioChunk(Audio))) return false;
    if (!TestEqual(TEXT("The request boundary keeps the playing wave"), Speech->GetSpeechSoundWave(), NewWave))
        return false;
    RenderAndCheck(NewWave, 0.25f, TEXT("Second half of sentence one survives"));
    RenderAndCheck(NewWave, -0.25f, TEXT("First half of sentence two follows"));
    RenderAndCheck(NewWave, -0.25f, TEXT("Second half of sentence two follows"));
    Speech->StopSpeechPlayback();
    return !HasAnyErrors();
}

#endif
