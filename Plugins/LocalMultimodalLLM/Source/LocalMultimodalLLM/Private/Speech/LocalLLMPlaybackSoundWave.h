// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "Sound/SoundWaveProcedural.h"
#include "LocalLLMPlaybackSoundWave.generated.h"

/** Counts real PCM handed to the audio renderer. Underrun silence is never counted. */
UCLASS(Transient)
class ULocalLLMPlaybackSoundWave final : public USoundWaveProcedural
{
    GENERATED_BODY()
public:
    void QueueTrackedAudio(const uint8* Data, int32 Bytes);
    void ResetTrackedAudio();
    int64 GetConsumedSampleCount() const;
    int64 GetQueuedSampleCount() const;
    bool GetRecentRenderedAudio(TArray<float>& OutSamples, int32 MaxSamples = 96000) const;
    virtual int32 GeneratePCMData(uint8* Data, int32 SamplesNeeded) override;
private:
    mutable FCriticalSection AudioMutex;
    bool bResetPending = false;
    int64 ConsumedSamples = 0;
    int64 QueuedSamples = 0;
    // Fixed-size ring, filled only with PCM actually consumed by the renderer.
    TArray<int16> EchoReference;
    int32 EchoWriteIndex = 0;
    int32 EchoSampleCount = 0;
    double LastRenderTime = 0;
};
