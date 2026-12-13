// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Policies/CondensedJsonPrintPolicy.h"

// Maintainer experiment only. No runtime routing, generated canon or Blueprint API.
namespace LocalLLMBriefExperiment
{
inline FString Encode(const TSharedRef<FJsonObject>& Object)
{
    FString Text;
    FJsonSerializer::Serialize(Object,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
    Text.ReplaceInline(TEXT("<"),TEXT("\\u003c"));Text.ReplaceInline(TEXT(">"),TEXT("\\u003e"));
    return Text;
}
inline const TMap<FString,FString>& Angles()
{
    static const TMap<FString,FString> Values={
        {TEXT("status"),TEXT("Explain the relevant confirmed state concisely.")},
        {TEXT("unknown"),TEXT("Admit only the specific missing detail; do not invent a yes or a no.")},
        {TEXT("preference"),TEXT("Ask a useful preference or purpose question only when its answer changes the next step.")},
        {TEXT("hypothesis"),TEXT("Discuss an explicitly hypothetical possibility without claiming it occurred or promising an action.")},
        {TEXT("personality"),TEXT("Add a brief opinion or feeling without inventing biography or local events.")}};
    return Values;
}
struct FBrief
{
    int32 Revision=0;
    FName Character;
    TArray<FString> Facts, Angles;
};
inline bool Parse(const FString& Raw,const int32 Revision,const FName Character,
    const TMap<FString,FString>& Available,FBrief& Out,FString& Error)
{
    Out={};Error.Reset();
    if(Raw.Len()>2048){Error=TEXT("oversized brief");return false;}
    TSharedPtr<FJsonObject> Json;
    if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw),Json)||!Json.IsValid())
    {Error=TEXT("brief is not one JSON object");return false;}
    if(Json->Values.Num()!=2||!Json->HasField(TEXT("facts"))||!Json->HasField(TEXT("angles")))
    {Error=TEXT("only facts and angles are allowed; no invented summary/script");return false;}
    auto Read=[&](const TCHAR* Key,const int32 Maximum,const TMap<FString,FString>& Allowed,TArray<FString>& Values)
    {
        const TArray<TSharedPtr<FJsonValue>>* Array=nullptr;
        if(!Json->TryGetArrayField(Key,Array)||Array->Num()>Maximum) return false;
        TSet<FString> Seen;
        for(const auto& Value:*Array)
        {
            FString Id;
            if(!Value->TryGetString(Id)||!Allowed.Contains(Id)||Seen.Contains(Id)) return false;
            Seen.Add(Id);Values.Add(Id);
        }
        return true;
    };
    if(!Read(TEXT("facts"),6,Available,Out.Facts)||!Read(TEXT("angles"),3,Angles(),Out.Angles))
    {Out={};Error=TEXT("unknown, duplicate, non-string or excessive ID");return false;}
    Out.Revision=Revision;Out.Character=Character;return true;
}
inline FString Render(const FBrief& Brief,const int32 Revision,const FName Character,
    const TMap<FString,FString>& Current)
{
    if(Brief.Revision!=Revision||Brief.Character!=Character) return {};
    auto Json=MakeShared<FJsonObject>();auto Facts=MakeShared<FJsonObject>();
    TArray<TSharedPtr<FJsonValue>> Moves;
    for(const auto& Id:Brief.Facts)
    {
        const FString* Text=Current.Find(Id);if(!Text) return {};
        Facts->SetStringField(Id,*Text);
    }
    for(const auto& Id:Brief.Angles)
    {
        const FString* Text=Angles().Find(Id);if(!Text) return {};
        Moves.Add(MakeShared<FJsonValueString>(*Text));
    }
    Json->SetObjectField(TEXT("selected_verbatim_game_facts"),Facts);
    Json->SetArrayField(TEXT("optional_conversation_angles"),Moves);
    return TEXT("[OPTIONAL PRE-CONVERSATION BRIEF - NOT SPEECH OR NEW FACTS]\n")+Encode(Json)+
        TEXT("\nThis is a fallible topic selection made BEFORE the player spoke, not a script. "
        "Answer the ACTUAL player question. The full current game context has authority; this selection is incomplete. "
        "A topic prediction neither creates player intent nor excludes other topics. General knowledge, opinions and warmth remain allowed. "
        "Do not repeat facts irrelevant to the question, invent missing personal history, promise an unprovided capability, "
        "or turn a hypothetical angle into an actual event. No candidate line has been spoken.\n[END OPTIONAL BRIEF]");
}
inline FString DirectorContract()
{
    return TEXT("You prepare an optional concise briefing for a speaking NPC, not dialogue. "
        "Select up to SIX relevant fact IDs and up to THREE angle IDs from the supplied catalogs. "
        "Anticipate likely questions from the approach hint, but the hint is a guess, never player intent. "
        "When an actual question is present, select for it instead. Preserve facts about unknowns and failed actions. "
        "Return ONLY {\"facts\":[\"F1\"],\"angles\":[\"status\"]}. Use only existing IDs. "
        "No prose, markdown, invented facts, summaries, player lines, new fields or proposed executed actions. "
        "Empty arrays are allowed when no supplied fact/angle is relevant.");
}
}
