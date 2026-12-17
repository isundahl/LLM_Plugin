// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"

namespace LocalLLMSpeechTextUtils
{
/** Splits long queued speech at the natural boundary nearest the preferred fraction. */
TArray<FString> SplitQueuedSpeech(const FString& Text, int32 MaxCharacters, float PreferredSplitFraction);

/** Synthesis-only cleanup of dialogue wrapper quotes and missing end punctuation. Never use for receipts/subtitles. */
FString PreparePocketSynthesisText(const FString& Text);

/** Pocket uses its configured ceiling, not an unreliable character-count duration estimate. */
double SynthesisDurationBudget(FName Provider, float MaximumSeconds, int32 TextCharacters, float SpeakingRate);

/** Validates a completed batch before any PCM is published to playback or facial animation. */
bool ValidateBatchDuration(int32 SampleCount, int32 SampleRate, int32 NumChannels,
    double MaximumSeconds, double& OutDurationSeconds);
}
