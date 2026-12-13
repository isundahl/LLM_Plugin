// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "Dialogue/LocalLLMLexicalTerms.h"
#include "LocalLLMSceneTypes.h"
#include "LocalLLMTypes.h"

// An intentionally small selection baseline. No fact extraction, semantic
// verification, persistence, or access to other characters' private context.
namespace LocalLLMAnswerCardExperiment
{
enum class EPolicy { Bundle, SingleOrNone };

using LocalLLMLexicalTerms::Terms;

inline FString Select(const FString& Query,FName Addressee,const FLocalLLMCharacterProfile& Self,
    const FLocalLLMWorldContext& World,const TArray<FLocalLLMSceneLine>& DeliveredToSelf,
    EPolicy Policy=EPolicy::Bundle,FString* Decision=nullptr)
{
    const bool bSingle=Policy==EPolicy::SingleOrNone;
    auto QueryTerms=Terms(Query);
    if(bSingle)
        for(const TCHAR* Weak:{TEXT("like"),TEXT("look"),TEXT("does"),TEXT("think"),TEXT("some"),TEXT("will"),
            TEXT("have"),TEXT("anything"),TEXT("something"),TEXT("mean"),TEXT("were"),TEXT("going"),TEXT("trying")})
            QueryTerms.Remove(Weak);
    auto Abstain=[&](const TCHAR* Why)->FString
    {
        if(Decision) *Decision=Why;
        return {};
    };
    if(bSingle && QueryTerms.IsEmpty()) return Abstain(TEXT("no salient query terms"));
    const auto AddresseeTerms=Terms(Addressee.IsNone()?FString():Addressee.ToString());
    struct FCandidate {FString Row;int32 Score;int32 Recent;int32 Matches;};
    TArray<FCandidate> Candidates;
    auto Add=[&](const FString& Label,const FString& Text,int32 Recent)
    {
        if(Text.IsEmpty() || Text.Len()>264 || (bSingle && Recent!=INDEX_NONE && Text.Contains(TEXT("?")))) return;
        const auto Words=Terms(Text);
        int32 Matches=0;
        for(const FString& W:QueryTerms) if(Words.Contains(W)) ++Matches;
        int32 Score=4*Matches;
        for(const FString& W:AddresseeTerms) if(Words.Contains(W)) ++Score;
        // "Player" is omitted from query terms, but can be an explicit referent
        // of a delivered line (e.g. someone assigns the player a task).
        if(Addressee==TEXT("Player") && Text.Contains(TEXT("Player"))) ++Score;
        if(Score>0) Candidates.Add({Label+TEXT(": ")+Text,Score,Recent,Matches});
    };
    Add(TEXT("Your authored role"),Self.Role,INDEX_NONE);
    Add(TEXT("Your authored backstory"),Self.Backstory,INDEX_NONE);
    for(const auto& Fact:Self.KnownFacts) Add(TEXT("Your authored fact (")+Fact.Key+TEXT(")"),Fact.Value,INDEX_NONE);
    for(const auto& Fact:World.CanonicalFacts) Add(TEXT("Game fact (")+Fact.Key+TEXT(")"),Fact.Value,INDEX_NONE);
    for(int32 I=0;I<DeliveredToSelf.Num();++I)
    {
        const auto& Line=DeliveredToSelf[I];
        Add(FString::Printf(TEXT("Delivered line %d, %s said"),I+1,*Line.SpeakerId.ToString()),Line.Text,I);
    }
    Candidates.StableSort([bSingle](const auto& L,const auto& R)
    {
        if(bSingle && L.Matches!=R.Matches) return L.Matches>R.Matches;
        return L.Score!=R.Score?L.Score>R.Score:L.Recent>R.Recent;
    });
    if(bSingle)
    {
        // A name or newer timestamp can rank a bundle, but cannot establish
        // that a single line answers this question rather than merely sharing its topic.
        if(Candidates.IsEmpty()) return Abstain(TEXT("no matching evidence"));
        const auto& Winner=Candidates[0];
        if(Winner.Matches<FMath::Min(2,QueryTerms.Num())) return Abstain(TEXT("only partial overlap"));
        if(Candidates.Num()>1 && Winner.Matches==Candidates[1].Matches) return Abstain(TEXT("multiple equally relevant lines"));
        if(Decision) *Decision=FString::Printf(TEXT("selected: %d distinct query matches"),Winner.Matches);
        return Winner.Row;
    }
    if(Candidates.Num()>3) Candidates.SetNum(3);
    // When two selected quotes conflict, preserve which one came later.
    Candidates.StableSort([](const auto& L,const auto& R){return L.Recent<R.Recent;});
    FString Card;
    for(const auto& Candidate:Candidates)
        if(Card.Len()+Candidate.Row.Len()+1<=900) Card+=Candidate.Row+TEXT("\n");
    return Card;
}
}
