// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "Dialogue/LocalLLMGrounding.h"
#include "Dialogue/LocalLLMLexicalTerms.h"

// Offline ablation only; this does not summarize, mutate, or fetch other NPCs' knowledge.
namespace LocalLLMLeanReplyProbe
{
enum class ERecall : uint8 { None, Lexical, SpeakerAware };
inline TSet<FString> SalientTerms(const FString& Text)
{
    auto Words=LocalLLMLexicalTerms::Terms(Text);
    for(const TCHAR* Weak:{TEXT("like"),TEXT("look"),TEXT("does"),TEXT("think"),TEXT("some"),TEXT("will"),
        TEXT("have"),TEXT("anything"),TEXT("something"),TEXT("mean"),TEXT("were"),TEXT("going"),TEXT("trying")})
        Words.Remove(Weak);
    return Words;
}

inline int32 Score(const TSet<FString>& Query,const FString& Candidate)
{
    int32 Result=0;
    for(const auto& Word:SalientTerms(Candidate)) if(Query.Contains(Word)) ++Result;
    return Result;
}

inline TArray<int32> SelectOlder(const TArray<FLocalLLMSceneLine>& Heard,int32 RecentStart,const FString& Latest)
{
    const auto Terms=SalientTerms(Latest);
    TArray<TPair<int32,int32>> Ranked;
    for(int32 Index=FMath::Max(0,RecentStart-24);Index<RecentStart;++Index)
    {
        const auto& Line=Heard[Index];
        if(Line.Text.Len()>320 || Line.Text.Contains(TEXT("?"))) continue;
        const int32 Matches=Score(Terms,Line.Text);
        if(Matches>0) Ranked.Emplace(Index,Matches);
    }
    Ranked.Sort([](const auto& A,const auto& B){return A.Value!=B.Value?A.Value>B.Value:A.Key>B.Key;});
    TArray<int32> Selected;
    for(int32 Index=0;Index<FMath::Min(2,Ranked.Num());++Index) Selected.Add(Ranked[Index].Key);
    Selected.Sort(); // Do not reverse the ordering of an older claim and a newer correction.
    return Selected;
}

inline TSet<FString> RelatedTerms(const FString& Text)
{
    auto Words=SalientTerms(Text);
    TArray<FString> Verbs;
    for(const auto& Word:Words)
        if(Word.Len()>=7 && Word.EndsWith(TEXT("ing"))) Verbs.Add(Word.LeftChop(3));
    for(auto& Verb:Verbs) Words.Add(MoveTemp(Verb));
    return Words;
}

inline TArray<int32> SelectSpeakerAware(const TArray<FLocalLLMSceneLine>& Heard,int32 RecentStart,
    const FString& Latest,FName Responder)
{
    FString Clean=Latest.ToLower();
    for(TCHAR& C:Clean) if(!FChar::IsAlnum(C)) C=TEXT(' ');
    TArray<FString> Words;Clean.ParseIntoArrayWS(Words);
    const bool bAboutResponder=(Words.Contains(TEXT("you")) || Words.Contains(TEXT("your"))) &&
        (Latest.Contains(TEXT("?")) || Words.Contains(TEXT("who")) || Words.Contains(TEXT("why")) ||
         Words.Contains(TEXT("what")) || Words.Contains(TEXT("where")) || Words.Contains(TEXT("which")));
    if(!bAboutResponder) return SelectOlder(Heard,RecentStart,Latest);
    const auto Query=RelatedTerms(Latest);
    const int32 Start=FMath::Max(0,RecentStart-24);
    auto Eligible=[](const FLocalLLMSceneLine& Line)
    {return Line.Text.Len()<=320 && !Line.Text.Contains(TEXT("?"));};
    int32 Anchor=INDEX_NONE,AnchorMatches=0;
    for(int32 I=Start;I<Heard.Num();++I)
        if(Heard[I].SpeakerId==Responder && Eligible(Heard[I]))
        {
            const int32 Match=Score(Query,Heard[I].Text);
            if(Match>0 && Match>=AnchorMatches) {Anchor=I;AnchorMatches=Match;}
        }
    TSet<FString> Bridge;
    if(Anchor!=INDEX_NONE)
    {
        Bridge=SalientTerms(Heard[Anchor].Text);
        for(const auto& Word:Query) Bridge.Remove(Word);
        for(const TCHAR* Weak:{TEXT("there"),TEXT("maybe"),TEXT("could"),TEXT("through"),TEXT("specific"),
            TEXT("really"),TEXT("help"),TEXT("time"),TEXT("right")}) Bridge.Remove(Weak);
    }
    TArray<TPair<int32,int32>> Ranked;
    for(int32 I=Start;I<RecentStart;++I)
    {
        const auto& Line=Heard[I];
        if(!Eligible(Line)) continue;
        int32 Match=0;
        for(const auto& Term:RelatedTerms(Line.Text)) if(Query.Contains(Term)) ++Match;
        const bool bOwn=Line.SpeakerId==Responder;
        const int32 TopicOverlap=bOwn && I<Anchor?Score(Bridge,Line.Text):0;
        if(Match==0 && TopicOverlap==0) continue;
        Ranked.Emplace(I,Match*4+(bOwn?5:0)+FMath::Min(TopicOverlap,2)*3);
    }
    Ranked.Sort([](const auto& A,const auto& B){return A.Value!=B.Value?A.Value>B.Value:A.Key>B.Key;});
    TArray<int32> Selected;
    for(int32 I=0;I<FMath::Min(2,Ranked.Num());++I) Selected.Add(Ranked[I].Key);
    Selected.Sort();
    return Selected;
}

inline FString Persona(const FLocalLLMCharacterProfile& C)
{
    const FString Name=C.DisplayName.IsEmpty()?C.CharacterId.ToString():C.DisplayName;
    FString Result=TEXT("You are ")+Name+TEXT(". Speak as yourself in first person; answer the current listener directly. ")
        TEXT("Give only one or two natural spoken sentences. Use your own character facts and what you heard. A spoken claim is not a game fact, and a plan is not a completed action. ")
        TEXT("If a requested detail is not known, say so naturally. Do not invent the answer.\n");
    auto Add=[&](const TCHAR* Label,const FString& Value)
    {
        if(!Value.IsEmpty()) Result+=FString(Label)+TEXT(": ")+LocalLLMGrounding::SceneQuote(Value.Left(384))+TEXT("\n");
    };
    Add(TEXT("Your role"),C.Role);Add(TEXT("Your backstory"),C.Backstory);
    Add(TEXT("Your personality"),FString::Join(C.PersonalityTraits,TEXT("; ")));
    Add(TEXT("Your goals"),FString::Join(C.Goals,TEXT("; ")));
    Add(TEXT("How you speak"),FString::Join(C.SpeechPatterns,TEXT("; ")));
    Add(TEXT("Limits on your knowledge"),FString::Join(C.KnowledgeBoundaries,TEXT("; ")));
    return Result;
}

inline FString TurnFacts(const FString& Latest,const FLocalLLMCharacterProfile& Self,const FLocalLLMWorldContext& World)
{
    FString Result;
    const auto Query=SalientTerms(Latest);
    using FFact=TPair<FString,FString>;
    TArray<FFact> Candidates;
    auto AddFact=[&](const FString& Label,const FString& Key,const FString& Value)
    {
        if(Value.Len()<=320 && Score(Query,Key+TEXT(" ")+Value)>0)
            Candidates.Emplace(Label+Key,Value);
    };
    for(const auto& F:Self.KnownFacts) AddFact(TEXT("Personal fact — "),F.Key,F.Value);
    for(const auto& F:World.CanonicalFacts) AddFact(TEXT("Game fact — "),F.Key,F.Value);
    if(!Candidates.IsEmpty())
    {
        Result+=TEXT("Relevant established facts:\n");
        for(int32 Index=0;Index<FMath::Min(3,Candidates.Num());++Index)
            Result+=LocalLLMGrounding::SceneQuote(Candidates[Index].Key)+TEXT(": ")+
                LocalLLMGrounding::SceneQuote(Candidates[Index].Value)+TEXT("\n");
    }
    return Result;
}

inline TArray<int32> Older(const TArray<FLocalLLMSceneLine>& Heard,int32 RecentStart,const FString& Latest,
    FName Responder,ERecall Recall)
{
    if(Recall==ERecall::None) return {};
    return Recall==ERecall::SpeakerAware?SelectSpeakerAware(Heard,RecentStart,Latest,Responder):SelectOlder(Heard,RecentStart,Latest);
}

inline FString Turn(FName Listener,FName Source,const FString& Latest,const TArray<FLocalLLMSceneLine>& Heard,
    const FLocalLLMCharacterProfile& Self,const FLocalLLMWorldContext& World,ERecall Recall,bool bLabelOwnSpeech=false)
{
    const int32 RecentStart=FMath::Max(0,Heard.Num()-3);
    FString Result=TEXT("You are speaking to: ")+LocalLLMGrounding::SceneQuote(Listener.ToString())+TEXT("\n")+
        TurnFacts(Latest,Self,World);
    auto Quote=[&](const FLocalLLMSceneLine& Line)
    {
        Result+=bLabelOwnSpeech && Line.SpeakerId==Self.CharacterId
            ? FString(TEXT("You said earlier: "))
            : LocalLLMGrounding::SceneQuote(Line.SpeakerId.ToString())+TEXT(" said: ");
        Result+=LocalLLMGrounding::SceneQuote(Line.Text.Left(320))+TEXT("\n");
    };
    const auto OlderIndices=Older(Heard,RecentStart,Latest,Self.CharacterId,Recall);
    if(!OlderIndices.IsEmpty()) Result+=TEXT("Relevant earlier dialogue:\n");
    for(int32 Index:OlderIndices) Quote(Heard[Index]);
    if(RecentStart<Heard.Num()) Result+=TEXT("Recent dialogue, in order:\n");
    for(int32 Index=RecentStart;Index<Heard.Num();++Index) Quote(Heard[Index]);
    Result+=TEXT("Current line — ")+LocalLLMGrounding::SceneQuote(Source.ToString())+TEXT(" said: ")+
        LocalLLMGrounding::SceneQuote(Latest);
    return Result;
}

using FChatTurn=TPair<FString,FString>; // role, text passed to the native model's template
inline TArray<FChatTurn> TranscriptTurns(FName Listener,FName Source,const FString& Latest,
    const TArray<FLocalLLMSceneLine>& Heard,const FLocalLLMCharacterProfile& Self,const FLocalLLMWorldContext& World,bool bSplit,
    const FString& SceneState=FString(),bool bAuthoritativeState=false,const FString& TurnObjective=FString())
{
    FString History=TurnFacts(Latest,Self,World)+TEXT("[Earlier delivered dialogue]\n");
    for(const auto& Line:Heard)
        History+=LocalLLMGrounding::SceneQuote(Line.SpeakerId.ToString())+TEXT(": ")+
            LocalLLMGrounding::SceneQuote(Line.Text)+TEXT("\n");
    History+=TEXT("[End earlier dialogue]");
    // Two framings of the same sentence. The plain block states the state; the
    // authoritative block also says it outranks the transcript, which is the
    // distinction the runtime evidence packet draws and the plain block does not.
    if(!SceneState.IsEmpty())
        History+=bAuthoritativeState
            ? TEXT("\n[VERIFIED GAME STATE - established fact, outranks anything said above]\n")+SceneState+
              TEXT("\nThis is the current physical situation. Where a spoken line disagrees with it, this wins.\n[END VERIFIED GAME STATE]")
            : TEXT("\n[Game scene state]\n")+SceneState+TEXT("\n[End game scene state]");
    // Diagnostic upper bound only. The correct decision is handed to the model so
    // the run measures whether it can voice a known objective, not whether it can
    // infer one. Nothing in the runtime path produces this.
    if(!TurnObjective.IsEmpty())
        History+=TEXT("\n[Your goal for this turn]\n")+TurnObjective+
            TEXT("\nSay this in your own words as part of the conversation.\n[End goal]");
    const FString Trigger=TEXT("Reply to ")+LocalLLMGrounding::SceneQuote(Listener.ToString())+TEXT(".\n")+
        LocalLLMGrounding::SceneQuote(Source.ToString())+TEXT(": ")+LocalLLMGrounding::SceneQuote(Latest);
    if(bSplit) return {{TEXT("user"),MoveTemp(History)},{TEXT("user"),Trigger}};
    return {{TEXT("user"),History+TEXT("\n")+Trigger}};
}

inline TArray<FChatTurn> NativeTurns(FName Listener,FName Source,const FString& Latest,const TArray<FLocalLLMSceneLine>& Heard,
    const FLocalLLMCharacterProfile& Self,const FLocalLLMWorldContext& World)
{
    const int32 RecentStart=FMath::Max(0,Heard.Num()-3);
    auto Selected=Older(Heard,RecentStart,Latest,Self.CharacterId,ERecall::SpeakerAware);
    for(int32 Index=RecentStart;Index<Heard.Num();++Index) Selected.Add(Index);
    bool bNeedsNames=Listener!=Source;
    for(int32 Index:Selected)
        if(Heard[Index].SpeakerId!=Self.CharacterId && Heard[Index].SpeakerId!=Source) bNeedsNames=true;
    TArray<FChatTurn> Turns;
    auto Append=[&](const TCHAR* Role,FString Body)
    {
        if(!Turns.IsEmpty() && Turns.Last().Key==Role)
        {
            Turns.Last().Value+=TEXT("\n")+Body;
            return;
        }
        Turns.Emplace(Role,MoveTemp(Body));
    };
    auto Incoming=[bNeedsNames](FName Speaker,const FString& Body)
    {
        return (bNeedsNames?LocalLLMGrounding::SceneQuote(Speaker.ToString())+TEXT(": "):FString())+
            LocalLLMGrounding::SceneQuote(Body);
    };
    for(int32 Index:Selected)
    {
        const auto& Line=Heard[Index];const FString Text=Line.Text.Left(320);
        if(Line.SpeakerId==Self.CharacterId)
        {
            // The retained prefix can start in the middle of a chat. Do not invent a
            // historical question just to satisfy the user/model alternation.
            if(Turns.IsEmpty()) Append(TEXT("user"),TEXT("[Earlier conversation]"));
            Append(TEXT("assistant"),LocalLLMGrounding::SceneQuote(Text));
        }
        else
            Append(TEXT("user"),Incoming(Line.SpeakerId,Text));
    }
    FString Current=TurnFacts(Latest,Self,World);
    if(bNeedsNames) Current+=TEXT("Reply to: ")+LocalLLMGrounding::SceneQuote(Listener.ToString())+TEXT("\n");
    Current+=Incoming(Source,Latest);
    Append(TEXT("user"),MoveTemp(Current));
    return Turns;
}
}
