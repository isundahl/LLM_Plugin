// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Speech/LocalLLMSoftInterruption.h"

namespace
{
float Unit(float Value) { return FMath::IsFinite(Value) ? FMath::Clamp(Value, 0.0f, 1.0f) : 0.5f; }
void Downsample(const TArray<float>& Input, int32 Rate, int32 Channels, TArray<float>& Output)
{
    // Band-limited block averages at 4 kHz, shared by 44.1/48 kHz capture and 24 kHz TTS.
    const int32 Frames = Input.Num() / Channels;
    const int32 Count = Frames * 4000LL / Rate;
    Output.SetNumZeroed(Count);
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const int32 First = Index * static_cast<int64>(Rate) / 4000;
        const int32 Last = FMath::Min(Frames, static_cast<int32>((Index + 1) * static_cast<int64>(Rate) / 4000));
        double Sum = 0;
        for (int32 Frame = First; Frame < Last; ++Frame)
            for (int32 Channel = 0; Channel < Channels; ++Channel)
                Sum += Input[Frame * Channels + Channel];
        Output[Index] = Sum / FMath::Max(1, (Last - First) * Channels);
    }
}
}

float FLocalLLMSoftInterruptionDetector::GetRequiredSeconds(float Sensitivity, float Motivation) const
{
    // Even an urgent NPC yields to sustained player speech; clicks cannot win at maximum sensitivity.
    return FMath::Lerp(0.38f, 0.14f, Unit(Sensitivity)) * FMath::Lerp(0.75f, 1.5f, Unit(Motivation));
}

float FLocalLLMSoftInterruptionDetector::GetThresholdDb(float Sensitivity, float Motivation) const
{
    return FMath::Clamp(FMath::Max(-52.0f, NoiseFloorDb + 10.0f) +
        FMath::Lerp(8.0f, -4.0f, Unit(Sensitivity)) + FMath::Lerp(-2.0f, 3.0f, Unit(Motivation)), -58.0f, -25.0f);
}

bool FLocalLLMSoftInterruptionDetector::Process(float LevelDb, float Seconds, bool bEcho,
    float Sensitivity, float Motivation)
{
    if (bTriggered || !FMath::IsFinite(LevelDb) || !FMath::IsFinite(Seconds) || Seconds <= 0) return false;
    Seconds = FMath::Min(Seconds, 0.1f); // A single capture stall/block is not sustained speech.
    const float Threshold = GetThresholdDb(Sensitivity, Motivation);
    if (bEcho)
        ActiveSeconds = 0;
    else if (LevelDb >= Threshold)
    {
        // Louder speech accumulates more evidence, with a strict bounded duration advantage.
        ActiveSeconds += Seconds * FMath::Clamp(1.0f + (LevelDb - Threshold) / 24.0f, 1.0f, 1.5f);
        if (ActiveSeconds >= GetRequiredSeconds(Sensitivity, Motivation))
        {
            bTriggered = true;
            return true;
        }
    }
    else
    {
        ActiveSeconds = FMath::Max(0.0f, ActiveSeconds - Seconds * 3.0f);
        NoiseFloorDb = FMath::Lerp(NoiseFloorDb, FMath::Clamp(LevelDb, -80.0f, -35.0f),
            1.0f - FMath::Exp(-Seconds * 2.0f));
    }
    return false;
}

bool FLocalLLMSoftInterruptionDetector::IsPlaybackEcho(const TArray<float>& Microphone,
    int32 MicrophoneRate, int32 MicrophoneChannels, const TArray<float>& Reference,
    int32 ReferenceRate, int32 ReferenceChannels)
{
    if (MicrophoneRate < 4000 || ReferenceRate < 4000 || MicrophoneChannels < 1 ||
        ReferenceChannels < 1 || Microphone.IsEmpty() || Reference.IsEmpty()) return false;
    TArray<float> Mic, Ref;
    Downsample(Microphone, MicrophoneRate, MicrophoneChannels, Mic);
    Downsample(Reference, ReferenceRate, ReferenceChannels, Ref);
    // Compare up to 40 ms against recent rendered audio, not queued/generated future speech.
    const int32 Count = FMath::Min(Mic.Num(), 160);
    if (Count < 48 || Ref.Num() < Count) return false;
    const int32 MicStart = Mic.Num() - Count;
    double MicMean = 0, MicEnergy = 0;
    for (int32 Index = 0; Index < Count; ++Index) MicMean += Mic[MicStart + Index];
    MicMean /= Count;
    for (int32 Index = 0; Index < Count; ++Index) MicEnergy += FMath::Square(Mic[MicStart + Index] - MicMean);
    if (MicEnergy < 1.e-8) return false;
    // At most 500 ms reference history; exact 4 kHz offsets accommodate output/capture device latency.
    for (int32 Start = FMath::Max(0, Ref.Num() - 2000); Start + Count <= Ref.Num(); ++Start)
    {
        double Mean = 0, Energy = 0, Dot = 0;
        for (int32 Index = 0; Index < Count; ++Index) Mean += Ref[Start + Index];
        Mean /= Count;
        for (int32 Index = 0; Index < Count; ++Index)
        {
            const double Sample = Ref[Start + Index] - Mean;
            Energy += Sample * Sample;
            Dot += Sample * (Mic[MicStart + Index] - MicMean);
        }
        if (Energy > 1.e-8 && FMath::Abs(Dot) / FMath::Sqrt(Energy * MicEnergy) >= 0.72) return true;
    }
    return false;
}
