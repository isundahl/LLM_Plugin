// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"

/** Bounded energy/duration gate. This is speech activity, not semantic intent or speaker recognition. */
class FLocalLLMSoftInterruptionDetector
{
public:
    void Reset() { ActiveSeconds = 0.0f; NoiseFloorDb = -60.0f; bTriggered = false; }
    bool Process(float LevelDb, float Seconds, bool bEcho, float Sensitivity, float Motivation);
    float GetRequiredSeconds(float Sensitivity, float Motivation) const;
    float GetThresholdDb(float Sensitivity, float Motivation) const;
    static bool IsPlaybackEcho(const TArray<float>& Microphone, int32 MicrophoneRate, int32 MicrophoneChannels,
        const TArray<float>& Reference, int32 ReferenceRate, int32 ReferenceChannels);
private:
    float ActiveSeconds = 0.0f;
    float NoiseFloorDb = -60.0f;
    bool bTriggered = false;
};
