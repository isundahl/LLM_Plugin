// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Speech/LocalLLMSpeechTextUtils.h"

namespace
{
int32 FindSentenceEnd(const FString& Text)
{
    for(int32 I=0;I<Text.Len()-1;++I)
    {
        const TCHAR C=Text[I];
        if(C!='.'&&C!='!'&&C!='?')continue;
        if(C=='.')
        {
            // Decimal points, initials and common titles are not sentence ends.
            int32 Start=I;while(Start>0&&FChar::IsAlpha(Text[Start-1]))--Start;
            const FString Word=Text.Mid(Start,I-Start).ToLower();
            if(Word.Len()==1||Word==TEXT("mr")||Word==TEXT("mrs")||Word==TEXT("ms")||
                Word==TEXT("dr")||Word==TEXT("prof")||Word==TEXT("st")||Word==TEXT("vs")||Word==TEXT("etc"))continue;
        }
        int32 End=I+1;
        while(End<Text.Len()&&(Text[End]=='.'||Text[End]=='!'||Text[End]=='?'||Text[End]=='"'||Text[End]=='\''||Text[End]==0x201d))++End;
        if(End<Text.Len()&&FChar::IsWhitespace(Text[End]))return End;
    }
    return INDEX_NONE;
}

int32 FindNaturalSplit(const FString& Text, const float PreferredFraction)
{
    constexpr int32 MinimumPartCharacters = 24;
    if (Text.Len() < MinimumPartCharacters * 2) return INDEX_NONE;

    const int32 Target = FMath::Clamp(
        FMath::RoundToInt(Text.Len() * FMath::Clamp(PreferredFraction, 0.5f, 0.7f)),
        MinimumPartCharacters, Text.Len() - MinimumPartCharacters);
    const int32 SearchStart = FMath::Max(MinimumPartCharacters, FMath::RoundToInt(Text.Len() * 0.35f));
    const int32 SearchEnd = FMath::Min(Text.Len() - MinimumPartCharacters,
        FMath::RoundToInt(Text.Len() * 0.75f));

    TArray<int32> Candidates;
    for (int32 Index = SearchStart; Index <= SearchEnd; ++Index)
    {
        const TCHAR Ch = Text[Index];
        if (Ch == TEXT(',') || Ch == TEXT(';') || Ch == TEXT(':') ||
            Ch == TEXT('-') || Ch == static_cast<TCHAR>(0x2013) ||
            Ch == static_cast<TCHAR>(0x2014))
        {
            Candidates.Add(Index + 1);
        }
    }

    static const TCHAR* Boundaries[] =
    {
        TEXT(" and "), TEXT(" but "), TEXT(" because "), TEXT(" while "),
        TEXT(" although "), TEXT(" who "), TEXT(" which "), TEXT(" so "), TEXT(" or ")
    };
    for (const TCHAR* Boundary : Boundaries)
    {
        int32 SearchAt = SearchStart;
        while (SearchAt <= SearchEnd)
        {
            const int32 Index = Text.Find(Boundary, ESearchCase::IgnoreCase,
                ESearchDir::FromStart, SearchAt);
            if (Index == INDEX_NONE || Index > SearchEnd) break;
            Candidates.Add(Index + 1); // Preserve the conjunction on the following spoken segment.
            SearchAt = Index + 1;
        }
    }

    if (Candidates.IsEmpty())
    {
        int32 BestWhitespace = INDEX_NONE;
        int32 BestDistance = MAX_int32;
        for (int32 Index = SearchStart; Index <= SearchEnd; ++Index)
        {
            if (!FChar::IsWhitespace(Text[Index])) continue;
            const int32 Distance = FMath::Abs(Index - Target);
            if (Distance < BestDistance)
            {
                BestDistance = Distance;
                BestWhitespace = Index;
            }
        }
        return BestWhitespace;
    }

    int32 Best = Candidates[0];
    int32 BestDistance = FMath::Abs(Best - Target);
    for (const int32 Candidate : Candidates)
    {
        const int32 Distance = FMath::Abs(Candidate - Target);
        if (Distance < BestDistance)
        {
            Best = Candidate;
            BestDistance = Distance;
        }
    }
    return Best;
}
}

TArray<FString> LocalLLMSpeechTextUtils::SplitQueuedSpeech(
    const FString& Text, const int32 MaxCharacters, const float PreferredSplitFraction)
{
    TArray<FString> Pending = { Text.TrimStartAndEnd() };
    TArray<FString> Result;
    while (!Pending.IsEmpty())
    {
        FString Segment = MoveTemp(Pending[0]);
        Pending.RemoveAt(0, EAllowShrinking::No);
        // A balanced character split can otherwise combine a complete sentence
        // with half of the next one, which provokes Pocket tail drift. Preserve
        // complete sentences first, even when their combined length fits.
        const int32 SentenceEnd=MaxCharacters>0?FindSentenceEnd(Segment):INDEX_NONE;
        if(SentenceEnd!=INDEX_NONE)
        {
            Pending.Insert(Segment.Mid(SentenceEnd).TrimStartAndEnd(),0);
            Pending.Insert(Segment.Left(SentenceEnd).TrimStartAndEnd(),0);
            continue;
        }
        if (MaxCharacters <= 0 || Segment.Len() <= MaxCharacters)
        {
            if (!Segment.IsEmpty()) Result.Add(MoveTemp(Segment));
            continue;
        }

        const int32 SplitAt = FindNaturalSplit(Segment, PreferredSplitFraction);
        if (SplitAt == INDEX_NONE)
        {
            Result.Add(MoveTemp(Segment));
            continue;
        }

        FString First = Segment.Left(SplitAt).TrimStartAndEnd();
        FString Second = Segment.Mid(SplitAt).TrimStartAndEnd();
        if (First.IsEmpty() || Second.IsEmpty())
        {
            Result.Add(MoveTemp(Segment));
            continue;
        }
        Pending.Insert(MoveTemp(Second), 0);
        Pending.Insert(MoveTemp(First), 0);
    }
    return Result;
}

FString LocalLLMSpeechTextUtils::PreparePocketSynthesisText(const FString& Text)
{
    FString Result = Text.TrimStartAndEnd();
    const auto IsWrapperQuote = [](TCHAR C)
    {
        return C == TEXT('"') || C == 0x201c || C == 0x201d;
    };
    // Sentence/clause splitting can leave an opening or closing dialogue quote
    // on only one segment. These are formatting, not spoken words or end cues.
    int32 Start = 0;
    int32 End = Result.Len();
    while (Start < End && (IsWrapperQuote(Result[Start]) || FChar::IsWhitespace(Result[Start]))) ++Start;
    while (End > Start && (IsWrapperQuote(Result[End - 1]) || FChar::IsWhitespace(Result[End - 1]))) --End;
    Result = Result.Mid(Start, End - Start);
    if (!Result.IsEmpty() && !Result.EndsWith(TEXT(".")) &&
        !Result.EndsWith(TEXT("!")) && !Result.EndsWith(TEXT("?")))
        Result += TEXT(".");
    return Result;
}

double LocalLLMSpeechTextUtils::SynthesisDurationBudget(
    const FName Provider, const float MaximumSeconds, const int32 TextCharacters, const float SpeakingRate)
{
    const double AbsoluteMaximum = FMath::Clamp(static_cast<double>(MaximumSeconds), 1.0, 60.0);
    // Pocket already bounds native callback samples and its final waveform.
    // Short text may have slow delivery/pauses: a second, shorter estimate is
    // neither a reliable runaway detector nor the limit developers configured.
    if (Provider == FName(TEXT("pocket-tts"))) return AbsoluteMaximum;
    const double Expected = FMath::Max(1.0, TextCharacters / (12.0 * FMath::Max(0.25f, SpeakingRate)));
    const double Headroom = FMath::Min(AbsoluteMaximum, FMath::Clamp(AbsoluteMaximum * 0.5, 3.5, 7.0));
    return FMath::Min(AbsoluteMaximum, FMath::Max(Headroom, Expected * 2.0 + 1.5));
}

bool LocalLLMSpeechTextUtils::ValidateBatchDuration(
    const int32 SampleCount, const int32 SampleRate, const int32 NumChannels,
    const double MaximumSeconds, double& OutDurationSeconds)
{
    OutDurationSeconds = 0.0;
    if (SampleCount <= 0 || SampleRate <= 0 || NumChannels <= 0 || MaximumSeconds <= 0.0) return false;
    OutDurationSeconds = static_cast<double>(SampleCount) /
        (static_cast<double>(SampleRate) * NumChannels);
    return OutDurationSeconds <= MaximumSeconds + UE_DOUBLE_SMALL_NUMBER;
}
