// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
namespace LocalLLMSceneHandoff
{
    constexpr double GapSeconds=0.08;
    constexpr double CueCooldownSeconds=8.0;
    inline bool MayUseCue(bool bHasHeardSpeech,bool bCanOverlapReply,double LastStarted,double Now)
    {return bHasHeardSpeech && bCanOverlapReply && (LastStarted<0.0 || Now-LastStarted>=CueCooldownSeconds);}
    inline double AfterCue(double Now){return FMath::IsFinite(Now)?Now+GapSeconds:DBL_MAX;}
    inline bool CueFinishedNaturally(double Elapsed,double Duration,float Percent)
    {
        // Some cooked UE codecs never report playback percent. OnAudioFinished
        // also fires on voice rejection/stop, so an early callback is not a receipt.
        return FMath::IsFinite(Elapsed) && FMath::IsFinite(Duration) && Duration>0.0 &&
            (Percent>=0.98f || Elapsed>=Duration-FMath::Min(0.05,Duration*0.1));
    }
    inline bool CanStartAudio(bool bCueActive,double NotBefore,double Now)
    {return !bCueActive&&FMath::IsFinite(NotBefore)&&FMath::IsFinite(Now)&&Now>=NotBefore;}
}
