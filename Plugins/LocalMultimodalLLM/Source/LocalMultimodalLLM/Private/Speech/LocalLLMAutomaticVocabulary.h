// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "LocalLLMTypes.h"

// Fast lexical harvesting, not semantic lore generation. No LLM call, asset
// crawling, guessed ASR correction or private-to-global vocabulary promotion.
namespace LocalLLMAutomaticVocabulary
{
inline TArray<FLocalLLMSpeechVocabularyEntry> Build(const FLocalLLMCharacterProfile& Character,
    const FLocalLLMWorldContext& World,const TArray<FLocalLLMDynamicLoreFact>& VisibleLore)
{
    TMap<FString,FLocalLLMSpeechVocabularyEntry> Terms;
    int32 Remaining=65536;
    auto Add=[&](FString Text,int32 Priority)
    {
        Text.TrimStartAndEndInline();
        if(Text.IsEmpty()||Text.Len()>64||Text.Contains(TEXT("/"))||Text.Contains(TEXT(":"))||
            Text.Contains(TEXT("\n"))||Text.Contains(TEXT("\r"))||Text.Contains(TEXT("<"))||Text.Contains(TEXT(">")))return;
        const FString Key=Text.ToLower();
        if(auto* Existing=Terms.Find(Key)){Existing->Priority=FMath::Max(Existing->Priority,Priority);return;}
        if(Terms.Num()>=512)return;
        FLocalLLMSpeechVocabularyEntry E;E.CanonicalText=MoveTemp(Text);E.Priority=Priority;
        // Deliberately no KnownAsrVariants or bAllowBodyCorrection.
        Terms.Add(Key,MoveTemp(E));
    };
    Add(Character.DisplayName,100);if(!Character.CharacterId.IsNone())Add(Character.CharacterId.ToString(),95);
    Add(World.WorldName,90);Add(World.CurrentLocation,90);
    const FString Common=TEXT("|the|and|but|his|her|our|you|your|they|them|that|this|with|from|into|for|not|are|was|has|have|about|after|again|against|almost|along|already|always|another|around|asked|because|before|being|below|between|could|current|during|early|enough|every|first|follow|found|friend|going|great|having|hello|house|inside|known|later|little|might|morning|never|night|nothing|often|other|outside|people|person|please|quite|rather|really|right|said|shall|should|since|small|someone|something|still|their|there|these|thing|think|those|through|today|under|until|usually|using|very|visit|wants|where|which|while|whole|whose|without|world|would|yourself|");
    auto Scan=[&](const FString& Text)
    {
        // Bound startup work. Include only whole input fields, never a truncated
        // phrase; explicit vocabulary assets remain the override for large games.
        if(Text.Len()>Remaining)return;Remaining-=Text.Len();
        FString Word,Phrase;int32 PhraseWords=0;bool SentenceStart=true,WordAtSentenceStart=true;
        auto FlushPhrase=[&](){if(PhraseWords>1)Add(Phrase,70);Phrase.Reset();PhraseWords=0;};
        auto FlushWord=[&]()
        {
            if(Word.IsEmpty())return;
            const bool Upper=FChar::IsUpper(Word[0]);
            const bool Ordinary=Common.Contains(TEXT("|")+Word.ToLower()+TEXT("|"));
            // Do not treat every long word, fact key or sentence-initial verb
            // as lore. Exact proper-name spans only; arbitrary lowercase jargon
            // belongs in the authored vocabulary override, not guessed here.
            bool InternalCapital=false;
            for(int32 I=1;I<Word.Len();++I)InternalCapital|=FChar::IsUpper(Word[I]);
            if(!Ordinary && Upper && Word.Len()>=3 && (!WordAtSentenceStart||InternalCapital))Add(Word,60);
            if(Upper&&!Ordinary&&PhraseWords<4){if(!Phrase.IsEmpty())Phrase+=TEXT(" ");Phrase+=Word;++PhraseWords;}
            else FlushPhrase();
            Word.Reset();
        };
        for(int32 I=0;I<=Text.Len();++I)
        {
            const TCHAR C=I<Text.Len()?Text[I]:0;
            if(FChar::IsAlpha(C)||(C=='\''&&!Word.IsEmpty())||(C=='-'&&!Word.IsEmpty()))
            {
                if(Word.IsEmpty()){WordAtSentenceStart=SentenceStart;SentenceStart=false;}
                Word.AppendChar(C);
            }
            else {FlushWord();if(C!=' ')FlushPhrase();if(C=='.'||C=='!'||C=='?'||C=='\n')SentenceStart=true;}
        }
        FlushPhrase();
    };
    Scan(Character.Role);Scan(Character.Backstory);Scan(Character.PhysicalDescription);
    for(const auto& F:Character.KnownFacts){Scan(F.Key);Scan(F.Value);}
    Scan(World.SettingDescription);Scan(World.CurrentSituation);Scan(World.TimeDescription);
    for(const auto& F:World.CanonicalFacts){Scan(F.Key);Scan(F.Value);}
    for(const auto& F:VisibleLore){Scan(F.Key.ToString());Scan(F.Value);}
    for(const auto& S:Character.PersonalityTraits)Scan(S);
    for(const auto& S:Character.Goals)Scan(S);
    for(const auto& S:Character.SpeechPatterns)Scan(S);
    for(const auto& S:Character.KnowledgeBoundaries)Scan(S);
    for(const auto& S:Character.BehavioralRules)Scan(S);
    for(const auto& S:Character.ExampleDialogue)Scan(S);
    for(const auto& R:Character.Relationships){Add(R.CharacterId.ToString(),80);Scan(R.Description);}
    for(const auto& S:World.WorldRules)Scan(S);
    TArray<FLocalLLMSpeechVocabularyEntry> Result;Terms.GenerateValueArray(Result);
    Result.Sort([](const auto& A,const auto& B){return A.Priority!=B.Priority?A.Priority>B.Priority:A.CanonicalText<B.CanonicalText;});
    if(Result.Num()>64)Result.SetNum(64);
    return Result;
}
inline TArray<FString> Hints(const TArray<FLocalLLMSpeechVocabularyEntry>& Entries,const TArray<FName>& Tags,int32 AuthoredCount=0)
{
    AuthoredCount=FMath::Clamp(AuthoredCount,0,Entries.Num());TArray<int32> Sorted;
    for(int32 I=0;I<Entries.Num();++I)
        if(!Entries[I].ActivationTags.ContainsByPredicate([&](FName T){return !Tags.Contains(T);}))Sorted.Add(I);
    Sorted.Sort([&](int32 A,int32 B){
        if((A<AuthoredCount)!=(B<AuthoredCount))return A<AuthoredCount;
        return Entries[A].Priority!=Entries[B].Priority?Entries[A].Priority>Entries[B].Priority:Entries[A].CanonicalText<Entries[B].CanonicalText;
    });
    TArray<FString> Out;TSet<FString> Seen;int32 Characters=0,AutomaticTerms=0;
    auto Add=[&](const FString& Text)
    {
        const FString T=Text.TrimStartAndEnd();
        if(T.IsEmpty()||T.Len()>64||Characters+T.Len()>4096||Out.Num()>=128||Seen.Contains(T.ToLower()))return;
        // '/' is sherpa's per-stream separator, ':' may inject an explicit score.
        for(TCHAR C:T)if(!(FChar::IsAlnum(C)||C==' '||C=='-'||C=='\''))return;
        Seen.Add(T.ToLower());Out.Add(T);Characters+=T.Len();
    };
    for(int32 I:Sorted)
    {
        if(I>=AuthoredCount&&AutomaticTerms>=32)continue;
        const auto& E=Entries[I];const int32 Before=Out.Num();Add(E.CanonicalText);
        if(I<AuthoredCount)for(const auto& Alias:E.SpokenAliases)Add(Alias);
        else AutomaticTerms+=Out.Num()-Before;
    }
    return Out;
}
}
