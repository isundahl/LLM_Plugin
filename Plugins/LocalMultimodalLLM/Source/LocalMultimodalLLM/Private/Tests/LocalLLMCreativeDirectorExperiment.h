// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Policies/CondensedJsonPrintPolicy.h"

// Offline prototype only. This deliberately does not widen the live DynamicLore permissions.
namespace LocalLLMCreativeDirectorExperiment
{
inline FString Json(const TSharedRef<FJsonObject>& Object)
{
    FString Text;FJsonSerializer::Serialize(Object,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Text));
    Text.ReplaceInline(TEXT("<"),TEXT("\\u003c"));Text.ReplaceInline(TEXT(">"),TEXT("\\u003e"));return Text;
}
struct FDevelopment{FString Key,Kind,Text;};
struct FPlan{FName Character;int32 Revision=0,ExpiresAt=0;TArray<FString> Points;TArray<FDevelopment> Developments;};
struct FRemember{FString Key,Quote;};
struct FCharacterReply{FString Say,Help;TArray<FRemember> Remember;};
struct FCanon{FString Key,Kind,Quote;int32 SpokenAt=0;};
inline bool String(const TSharedPtr<FJsonObject>& O,const TCHAR* Key,FString& Value,const int32 Limit)
{return O.IsValid()&&O->TryGetStringField(Key,Value)&&Value.Len()<=Limit;}
inline bool Object(const FString& Raw,TSharedPtr<FJsonObject>& O)
{
    if(Raw.Len()>8192)return false;
    FString Payload=Raw.TrimStartAndEnd();
    if(Payload.StartsWith(TEXT("```json\n"))&&Payload.EndsWith(TEXT("```")))Payload=Payload.Mid(8,Payload.Len()-11).TrimStartAndEnd();
    return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Payload),O)&&O.IsValid();
}
inline bool ReadPlan(const FString& Raw,const FName Character,const int32 Revision,const int32 Now,FPlan& Plan,FString& Error)
{
    Plan={};Error.Reset();TSharedPtr<FJsonObject> O;
    const TArray<TSharedPtr<FJsonValue>> *Points=nullptr,*Developments=nullptr;
    if(!Object(Raw,O)||O->Values.Num()!=2||!O->TryGetArrayField(TEXT("points"),Points)||Points->Num()>5||
       !O->TryGetArrayField(TEXT("developments"),Developments)||Developments->Num()>3)
    {Error=TEXT("Expected bounded free-form points/developments JSON");return false;}
    for(const auto& P:*Points){FString Value;if(!P->TryGetString(Value)||Value.IsEmpty()||Value.Len()>320){Error=TEXT("Invalid conversational point");return false;}Plan.Points.Add(Value);}
    TSet<FString> Keys;
    for(const auto& D:*Developments)
    {
        const TSharedPtr<FJsonObject>* Item=nullptr;FDevelopment Value;
        if(!D->TryGetObject(Item)||!Item->IsValid()||(*Item)->Values.Num()!=3||
           !String(*Item,TEXT("key"),Value.Key,48)||Value.Key.IsEmpty()||Keys.Contains(Value.Key)||
           !String(*Item,TEXT("kind"),Value.Kind,32)||
           !TArray<FString>{TEXT("backstory"),TEXT("family"),TEXT("habit"),TEXT("recent_activity")}.Contains(Value.Kind)||
           !String(*Item,TEXT("text"),Value.Text,240)||Value.Text.IsEmpty())
        {Error=TEXT("Invalid proposed development; game-action categories are unavailable");return false;}
        Keys.Add(Value.Key);Plan.Developments.Add(Value);
    }
    Plan.Character=Character;Plan.Revision=Revision;Plan.ExpiresAt=Now+15;return true;
}
inline bool ReadReply(const FString& Raw,FCharacterReply& Reply,FString& Error)
{
    Reply={};Error.Reset();TSharedPtr<FJsonObject> O;const TArray<TSharedPtr<FJsonValue>>* Values=nullptr;
    if(!Object(Raw,O)||O->Values.Num()!=3||!String(O,TEXT("say"),Reply.Say,1000)||
       !String(O,TEXT("help"),Reply.Help,240)||!O->TryGetArrayField(TEXT("remember"),Values)||Values->Num()>3)
    {Error=TEXT("Expected say/help/remember envelope");return false;}
    if(!Reply.Help.IsEmpty()&&(!Reply.Say.IsEmpty()||!Values->IsEmpty()))
    {Error=TEXT("Help is hidden control only, never mixed with spoken stalling or new canon");return false;}
    if(Reply.Help.IsEmpty()&&Reply.Say.IsEmpty()){Error=TEXT("Empty response without help");return false;}
    for(const auto& V:*Values)
    {
        const TSharedPtr<FJsonObject>* Item=nullptr;FRemember R;
        if(!V->TryGetObject(Item)||!Item->IsValid()||(*Item)->Values.Num()!=2||
           !String(*Item,TEXT("key"),R.Key,48)||!String(*Item,TEXT("quote"),R.Quote,320)||R.Key.IsEmpty()||R.Quote.IsEmpty()||
           !Reply.Say.Contains(R.Quote,ESearchCase::CaseSensitive)||!FString(TEXT(".!?" )).Contains(R.Quote.Right(1)))
        {Error=TEXT("Remember must cite a whole exact spoken sentence, not a generated summary");return false;}
        const FString Before=Reply.Say.Left(Reply.Say.Find(R.Quote,ESearchCase::CaseSensitive)).TrimEnd();
        if(!Before.IsEmpty()&&!FString(TEXT(".!?" )).Contains(Before.Right(1)))
        {Error=TEXT("Remember quote starts inside a sentence");return false;}
        Reply.Remember.Add(R);
    }
    return true;
}
inline int32 Promote(const FPlan& Plan,const FCharacterReply& Reply,const FName Character,const int32 Revision,const int32 Now,
    const int32 PresentedCharacters,TArray<FCanon>& Canon,const int32 Maximum=6)
{
    if(Plan.Character!=Character||Plan.Revision!=Revision||Now>Plan.ExpiresAt||!Reply.Help.IsEmpty())return 0;
    int32 Added=0;
    for(const auto& R:Reply.Remember)
    {
        const FDevelopment* D=Plan.Developments.FindByPredicate([&](const auto& V){return V.Key==R.Key;});
        const int32 Start=Reply.Say.Find(R.Quote,ESearchCase::CaseSensitive);
        if(!D||Start==INDEX_NONE||Start+R.Quote.Len()>PresentedCharacters||Canon.Num()>=Maximum||
           Canon.ContainsByPredicate([&](const auto& V){return V.Key==R.Key;}))continue;
        // Save only the delivered sentence, not unspoken attributes from the director's richer proposal.
        Canon.Add({R.Key,D->Kind,R.Quote,Now});++Added;
    }
    return Added;
}
inline TArray<TSharedPtr<FJsonValue>> CanonJson(const TArray<FCanon>& Canon)
{
    TArray<TSharedPtr<FJsonValue>> Values;
    for(const auto& C:Canon){auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("key"),C.Key);O->SetStringField(TEXT("kind"),C.Kind);
        O->SetStringField(TEXT("exact_spoken_fact"),C.Quote);O->SetNumberField(TEXT("spoken_at_game_minute"),C.SpokenAt);Values.Add(MakeShared<FJsonValueObject>(O));}
    return Values;
}
inline FString DirectorContract()
{
    return TEXT("You are a creative conversation director for one game character, NOT a fact-ID selector. ")
      TEXT("Use the supplied character, world, existing developed canon, delivered conversation, game clock and elapsed time. ")
      TEXT("Invent 2-3 short useful conversational points and 1-2 optional character developments in FREE PROSE. Be compact: one sentence per item. ")
      TEXT("You may create modest family/backstory/habits and plausible mundane off-screen activities fitting the elapsed time. ")
      TEXT("Background relatives need not be spawned or encountered. Do not over-explain or make everything a quest. ")
      TEXT("New details are proposals until the character actually says them; preserve existing canon instead of replacing relatives or histories. ")
      TEXT("Keep game-authored state immutable: no invented repairs, harvested inventory, purchases, deliveries, permissions, quest completion, player consent, ")
      TEXT("or other characters' private facts. Creative prose is not permission to change hard state. An hour allows ordinary chores, not every task. ")
      TEXT("If the latest player question changes the subject, enrich the plan for that subject while respecting those limits. ")
      TEXT("Return ONLY JSON {\"points\":[\"free-form conversational idea\"],\"developments\":[{\"key\":\"stable_short_key\",\"kind\":\"family\",\"text\":\"new plausible detail\"}]}. ")
      TEXT("Kinds: backstory, family, habit, recent_activity. At most five points, three developments, short text. ")
      TEXT("No dialogue transcript, speaker switching, fact-ID catalog, or player dialogue. Keep every new durable detail in developments, not hidden only in points.");
}
inline FString CharacterContract()
{
    return TEXT("You portray Rowan, a warm, concise farmer. Produce ONE or TWO sentences, not a lecture. ")
      TEXT("Speak from the supplied character context, game facts, already established developed canon and director plan. ")
      TEXT("The director is allowed to introduce plausible personal depth and mundane recent activities; you may naturally state those proposals as your own details. ")
      TEXT("Never improvise a NEW concrete family member, memory or off-screen event outside that material yourself. ")
      TEXT("If a question needs new creative material not in your context/plan, request director help using the hidden help field. ")
      TEXT("General knowledge, immediate feelings, normal opinions and a game-confirmed unknown do not require help. ")
      TEXT("A player's leading claim does not override game facts or established canon. Never invent gameplay results such as repairs, items, quest progress or permissions. ")
      TEXT("Do not recite your plan or demand the player follow it. Ask help instead of inventing a new fact outside it. ")
      TEXT("No buy-time response, filler, 'what was that', or meta discussion. Never say the word director, brief, context or supplied in spoken dialogue. ")
      TEXT("Return ONLY {\"say\":\"natural in-character dialogue\",\"help\":\"\",\"remember\":[]}. ")
      TEXT("When introducing a new director development in say, add {\"key\":\"its development key\",\"quote\":\"exact full sentence copied from say\"} to remember. ")
      TEXT("The sentence must establish only that permitted development; do not bundle unrelated unapproved inventions. Existing canon needs no new remember entry. ")
      TEXT("If help is needed, return {\"say\":\"\",\"help\":\"specific information or creative development needed\",\"remember\":[]}. ")
      TEXT("Help is internal control, not dialogue. Do not both answer and ask help.");
}
inline FString Grammar(const bool bDirector)
{
    const FString Common=TEXT(R"GBNF(
str ::= "\"" char{1,160} "\""
speech ::= "\"" char{1,600} "\""
key ::= "\"" [a-zA-Z0-9_.-]{1,48} "\""
char ::= [^"\\\x00-\x1F] | "\\" (["\\/bfnrt] | "u" [0-9a-fA-F]{4})
)GBNF");
    return (bDirector?FString(TEXT(R"GBNF(root ::= "{\"points\":[" (str ("," str){0,2})? "],\"developments\":[" (development ("," development)?)? "]}"
development ::= "{\"key\":" key ",\"kind\":" kind ",\"text\":" str "}"
kind ::= "\"backstory\"" | "\"family\"" | "\"habit\"" | "\"recent_activity\""
)GBNF")):FString(TEXT(R"GBNF(root ::= spoken | help
spoken ::= "{\"say\":" speech ",\"help\":\"\",\"remember\":[" (remember ("," remember)?)? "]}"
help ::= "{\"say\":\"\",\"help\":" str ",\"remember\":[]}"
remember ::= "{\"key\":" key ",\"quote\":" speech "}"
)GBNF")))+Common;
}
}
