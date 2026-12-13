// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Speech/LocalLLMPlaybackSoundWave.h"
#include "Misc/ScopeLock.h"

void ULocalLLMPlaybackSoundWave::QueueTrackedAudio(const uint8* Data, const int32 Bytes)
{
    if (!Data || Bytes <= 0 || Bytes % sizeof(int16) != 0) return;
    FScopeLock Lock(&AudioMutex);
    if (EchoReference.IsEmpty()) EchoReference.SetNumZeroed(96000);
    Super::QueueAudio(Data, Bytes);
    QueuedSamples += Bytes / sizeof(int16);
}

void ULocalLLMPlaybackSoundWave::ResetTrackedAudio()
{
    FScopeLock Lock(&AudioMutex);
    Super::ResetAudio();
    bResetPending = true;
    // Start a fresh epoch after stop; discarded samples are not consumed samples.
    QueuedSamples = 0;
    ConsumedSamples = 0;
    EchoSampleCount = 0;
    EchoWriteIndex = 0;
    LastRenderTime = 0;
}

int64 ULocalLLMPlaybackSoundWave::GetConsumedSampleCount() const
{
    FScopeLock Lock(&AudioMutex);
    return ConsumedSamples;
}

int64 ULocalLLMPlaybackSoundWave::GetQueuedSampleCount() const
{
    FScopeLock Lock(&AudioMutex);
    return QueuedSamples;
}

int32 ULocalLLMPlaybackSoundWave::GeneratePCMData(uint8* Data, const int32 SamplesNeeded)
{
    FScopeLock Lock(&AudioMutex);
    const int32 Before = Super::GetAvailableAudioByteCount();
    const int32 Bytes = Super::GeneratePCMData(Data, SamplesNeeded);
    const int32 After = Super::GetAvailableAudioByteCount();
    // The parent only subtracts real PCM, not underrun silence. A reset is a
    // discard, not presentation. Playback creates a fresh wave after every stop.
    if (!bResetPending)
    {
        const int32 RealSamples = FMath::Min(Bytes, FMath::Max(0, Before - After)) / sizeof(int16);
        ConsumedSamples += RealSamples;
        if (Data && RealSamples > 0 && !EchoReference.IsEmpty())
        {
            const int16* Pcm = reinterpret_cast<const int16*>(Data);
            for (int32 Index = 0; Index < RealSamples; ++Index)
            {
                EchoReference[EchoWriteIndex] = Pcm[Index];
                EchoWriteIndex = (EchoWriteIndex + 1) % EchoReference.Num();
            }
            EchoSampleCount = FMath::Min(EchoReference.Num(), EchoSampleCount + RealSamples);
            LastRenderTime = FPlatformTime::Seconds();
        }
    }
    bResetPending = false;
    return Bytes;
}

bool ULocalLLMPlaybackSoundWave::GetRecentRenderedAudio(TArray<float>& OutSamples, const int32 MaxSamples) const
{
    FScopeLock Lock(&AudioMutex);
    OutSamples.Reset();
    const int32 Count = FMath::Clamp(MaxSamples, 0, EchoSampleCount);
    if (Count == 0 || FPlatformTime::Seconds() - LastRenderTime > 0.5) return false;
    OutSamples.SetNumUninitialized(Count);
    const int32 Start = (EchoWriteIndex + EchoReference.Num() - Count) % EchoReference.Num();
    for (int32 Index = 0; Index < Count; ++Index)
        OutSamples[Index] = EchoReference[(Start + Index) % EchoReference.Num()] / 32768.0f;
    return true;
}
