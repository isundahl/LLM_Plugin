// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"

/** Conservative generated-PCM onset gate, not microphone VAD. Only the initial
 * quiet prefix is eligible. After opening, every sample passes unchanged.
 * One second without a clear onset fails open with the original prefix intact.
 * This bounds scratch/waiting and preserves all-quiet or very soft utterances. */
class FLocalLLMLeadingSilenceGate
{
public:
    explicit FLocalLLMLeadingSilenceGate(int32 Rate=24000)
        : WindowSamples(FMath::Max(1,Rate/200)), PreRollSamples(FMath::Max(1,Rate*40/1000)),
          MaximumSamples(FMath::Max(1,Rate)) {}

    void Append(const float* Samples,int32 Count,TArray<float>& Output)
    {
        while(Count>0 && !bOpen)
        {
            const int32 Take=FMath::Min(Count,FMath::Min(WindowSamples-WindowFill,MaximumSamples-Prefix.Num()));
            Prefix.Append(Samples,Take);Samples+=Take;Count-=Take;WindowFill+=Take;
            PeakBufferedSamples=FMath::Max(PeakBufferedSamples,Prefix.Num());
            if(WindowFill==WindowSamples)
            {
                const int32 Begin=Prefix.Num()-WindowFill;
                if(HasOnset(Begin,WindowFill))
                {
                    if(ActiveWindows++==0)CandidateBegin=Begin;
                    // Reject short codec startup impulses. Preserve the first
                    // candidate plus pre-roll once 30 ms of onset is confirmed.
                    if(ActiveWindows>=6)Open(FMath::Max(0,CandidateBegin-PreRollSamples),Output);
                }
                else {ActiveWindows=0;CandidateBegin=INDEX_NONE;}
                WindowFill=0;
            }
            if(!bOpen && Prefix.Num()>=MaximumSamples) {bFellBack=true;Open(0,Output);}
        }
        if(Count>0)Output.Append(Samples,Count);
    }

    void Finish(TArray<float>& Output)
    {
        if(bOpen)return;
        // Unconfirmed short/soft clips are retained whole, never guessed at EOF.
        Open(0,Output);
    }
    int32 GetTrimmedSamples() const {return TrimmedSamples;}
    int32 GetPeakBufferedSamples() const {return PeakBufferedSamples;}
    bool FellBack() const {return bFellBack;}

private:
    bool HasOnset(int32 Begin,int32 Count) const
    {
        double Power=0;float Peak=0;
        for(int32 I=Begin;I<Begin+Count;++I)
        {
            // Preserve suspicious PCM rather than silently classifying it as quiet.
            if(!FMath::IsFinite(Prefix[I]))return true;
            Power+=double(Prefix[I])*Prefix[I];Peak=FMath::Max(Peak,FMath::Abs(Prefix[I]));
        }
        // -75 dBFS RMS / -60 dBFS peak: deliberately below ordinary soft speech.
        return Power/FMath::Max(1,Count)>=3.162277660168379e-8 || Peak>=0.001f;
    }
    void Open(int32 First,TArray<float>& Output)
    {
        TrimmedSamples=First;
        if(Prefix.Num()>First)Output.Append(Prefix.GetData()+First,Prefix.Num()-First);
        Prefix.Reset();bOpen=true;
    }
    TArray<float> Prefix;
    int32 WindowSamples,PreRollSamples,MaximumSamples,WindowFill=0;
    int32 TrimmedSamples=0,PeakBufferedSamples=0;
    int32 ActiveWindows=0,CandidateBegin=INDEX_NONE;
    bool bOpen=false,bFellBack=false;
};
