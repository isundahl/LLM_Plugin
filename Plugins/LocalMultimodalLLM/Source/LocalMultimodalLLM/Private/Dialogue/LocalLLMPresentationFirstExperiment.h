// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "Dialogue/LocalLLMScenePlanner.h"
#include "Dom/JsonObject.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "LocalLLMCompactSceneExperiment.h"
inline FString LocalLLMPresentationCode(int32 I)
{ return FString::Chr(TCHAR(I<26?'A'+I:'a'+I-26)); }
struct FLocalLLMPresentationFirstInput
{
    struct FOption { int32 Actor=INDEX_NONE,Action=INDEX_NONE; };
    FString Stable,Delivered;
    TArray<FOption> Options;
};
struct FLocalLLMFactoredSceneInput
{
    FString Stable,Delivered;
    TArray<FLocalLLMSceneTransition> Bundles;
    TArray<TMap<int32,int32>> Actions; // bundle code -> authored transition index+1
    TArray<int32> ActorOrder; // canonical code position -> request participant index
};
inline FLocalLLMFactoredSceneInput MakeLocalLLMFactoredSceneInput(const FLocalLLMSceneRequest& Scene)
{
    FLocalLLMFactoredSceneInput Out;
    for(int32 I=0;I<Scene.Participants.Num();++I)
    {
        Out.ActorOrder.Add(I);
        for(const auto& A:Scene.Participants[I].Transitions)
        {
            if(A.bIncludesAudio && Scene.MaximumAudibleReactions==0) continue;
            if(!Out.Bundles.ContainsByPredicate([&](const auto& B){return A.Id==B.Id && A.Meaning==B.Meaning &&
                A.bIncludesAudio==B.bIncludesAudio && A.DurationSeconds==B.DurationSeconds;})) Out.Bundles.Add(A);
        }
    }
    Out.ActorOrder.Sort([&](int32 A,int32 B){return Scene.Participants[A].CharacterId.ToString()<Scene.Participants[B].CharacterId.ToString();});
    Out.Bundles.Sort([](const auto& A,const auto& B){
        if(A.Id!=B.Id) return A.Id.ToString()<B.Id.ToString();
        if(A.Meaning!=B.Meaning) return A.Meaning<B.Meaning;
        if(A.bIncludesAudio!=B.bIncludesAudio) return A.bIncludesAudio<B.bIncludesAudio;
        return A.DurationSeconds<B.DurationSeconds;
    });
    auto Root=MakeShared<FJsonObject>(); Root->SetStringField(TEXT("topic"),Scene.Topic);
    Root->SetStringField(TEXT("world"),Scene.PublicWorldContext); Root->SetNumberField(TEXT("audio_limit"),Scene.MaximumAudibleReactions);
    Out.Actions.SetNum(Scene.Participants.Num()); TArray<TSharedPtr<FJsonValue>> People,Bundles,Lines;
    for(int32 Original:Out.ActorOrder)
    {
        const auto& P=Scene.Participants[Original]; auto O=MakeShared<FJsonObject>();
        O->SetStringField(TEXT("id"),P.CharacterId.ToString()); O->SetStringField(TEXT("profile"),P.PublicDescription);
        O->SetStringField(TEXT("state"),P.CurrentState.ToString()); O->SetBoolField(TEXT("may_reply"),P.bMayRespond);
        FString Available=TEXT("A");
        for(int32 Code=1;Code<=Out.Bundles.Num();++Code)
        {
            const auto& A=Out.Bundles[Code-1];
            const int32 J=P.Transitions.IndexOfByPredicate([&](const auto& B){return A.Id==B.Id && A.Meaning==B.Meaning &&
                A.bIncludesAudio==B.bIncludesAudio && A.DurationSeconds==B.DurationSeconds;});
            if(J!=INDEX_NONE) {Out.Actions[Original].Add(Code,J+1);Available+=LocalLLMPresentationCode(Code);}
        }
        O->SetStringField(TEXT("available_bundles"),Available); People.Add(MakeShared<FJsonValueObject>(O));
    }
    Root->SetArrayField(TEXT("people"),People);
    for(int32 I=0;I<Out.Bundles.Num();++I)
    {
        const auto& B=Out.Bundles[I]; auto O=MakeShared<FJsonObject>();
        O->SetStringField(TEXT("code"),LocalLLMPresentationCode(I+1)); O->SetStringField(TEXT("id"),B.Id.ToString());
        O->SetStringField(TEXT("meaning"),B.Meaning); O->SetBoolField(TEXT("audio"),B.bIncludesAudio); O->SetNumberField(TEXT("seconds"),B.DurationSeconds);
        Bundles.Add(MakeShared<FJsonValueObject>(O));
    }
    Root->SetArrayField(TEXT("atomic_bundles"),Bundles);
    FJsonSerializer::Serialize(Root,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.Stable));
    for(const auto& L:Scene.Delivered)
    {auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("who"),L.SpeakerId.ToString());O->SetStringField(TEXT("said"),L.Text);Lines.Add(MakeShared<FJsonValueObject>(O));}
    auto Transcript=MakeShared<FJsonObject>();Transcript->SetArrayField(TEXT("delivered"),Lines);
    TArray<TSharedPtr<FJsonValue>> Future;
    for(const auto& L:Scene.Conditional)
    {auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("who"),L.SpeakerId.ToString());O->SetStringField(TEXT("said"),L.Text);Future.Add(MakeShared<FJsonValueObject>(O));}
    if(!Future.IsEmpty()) Transcript->SetArrayField(TEXT("conditional_rehearsal_NOT_heard"),Future);
    Transcript->SetBoolField(TEXT("player_available"),Scene.bPlayerAvailable);
    Transcript->SetBoolField(TEXT("player_participating"),Scene.bPlayerParticipating);
    TArray<TSharedPtr<FJsonValue>> Detected;
    for(FName Id:Scene.PlayerDetectedBy) Detected.Add(MakeShared<FJsonValueString>(Id.ToString()));
    Transcript->SetArrayField(TEXT("player_detected_by"),Detected);
    Transcript->SetBoolField(TEXT("player_may_take_next_turn"),LocalLLMScenePlanner::MayYieldToPlayer(Scene));
    Transcript->SetStringField(TEXT("just_spoke_not_next_npc"),LocalLLMScenePlanner::InputSpeaker(Scene).ToString());
    if(Scene.ExpectedParent.IsSet())
    {
        auto Parent=MakeShared<FJsonObject>();Parent->SetStringField(TEXT("who"),Scene.ExpectedParent.CharacterId.ToString());
        Parent->SetStringField(TEXT("said"),Scene.ExpectedParent.Text);
        Transcript->SetObjectField(TEXT("expected_parent_if_fully_delivered"),Parent);
    }
    TArray<TSharedPtr<FJsonValue>> Geometry;
    for(const auto& S:Scene.SpatialRelations)
    {
        TArray<TSharedPtr<FJsonValue>> Row={MakeShared<FJsonValueString>(S.From.ToString()),MakeShared<FJsonValueString>(S.To.ToString()),
            MakeShared<FJsonValueNumber>(S.DistanceCentimeters),MakeShared<FJsonValueNumber>(S.FromFacingTo),MakeShared<FJsonValueNumber>(S.ToFacingFrom)};
        Geometry.Add(MakeShared<FJsonValueArray>(Row));
    }
    Transcript->SetStringField(TEXT("geometry_columns"),TEXT("from,to,distance_cm,from_facing_to,to_facing_from; +1 toward,0 sideways,-1 away; cues, not speaker rankings"));
    Transcript->SetArrayField(TEXT("geometry"),Geometry);
    FJsonSerializer::Serialize(Transcript,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Out.Delivered));
    Out.Stable+=TEXT("\n");Out.Delivered=TEXT("DELIVERED SPEECH: ")+Out.Delivered+TEXT("\n");
    for(FString* S:{&Out.Stable,&Out.Delivered}) {S->ReplaceInline(TEXT("<"),TEXT("\\u003c"));S->ReplaceInline(TEXT(">"),TEXT("\\u003e"));}
    return Out;
}
#if WITH_DEV_AUTOMATION_TESTS
inline FLocalLLMPresentationFirstInput MakeLocalLLMPresentationFirstInput(const FLocalLLMSceneRequest& Scene,bool bGrounded=false)
{
    FLocalLLMPresentationFirstInput Out; Out.Options.Add({});
    auto Compact=MakeLocalLLMCompactSceneInput(Scene,true);
    // Reuse the deduplicated definitions, but move the mutable transcript after
    // stable roster/assets. This retains the genuine shared prefix across turns.
    TSharedPtr<FJsonObject> Root;
    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Compact.Cue.Left(Compact.Cue.Find(TEXT("\nROUTE:")))),Root);
    auto Stable=MakeShared<FJsonObject>();
    if(bGrounded) for(const auto& P:Root->GetArrayField(TEXT("people")))
    {P->AsObject()->RemoveField(TEXT("route"));P->AsObject()->RemoveField(TEXT("allowed_bundles"));}
    for(const FString Key:{TEXT("topic"),TEXT("world"),TEXT("people"),TEXT("bundles"),TEXT("audio_limit")})
        if(!bGrounded || Key!=TEXT("bundles")) Stable->SetField(Key,Root->TryGetField(Key));
    FString Json;
    FJsonSerializer::Serialize(Stable,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
    Out.Stable=Json+(bGrounded?TEXT("\nATOMIC PAIR CATALOG:\nA: No additional change.\n"):TEXT("\nATOMIC PAIR CATALOG: A=no additional change; "));
    for(int32 I=0;I<Scene.Participants.Num();++I) for(int32 J=0;J<Scene.Participants[I].Transitions.Num();++J)
    {
        const auto& P=Scene.Participants[I]; const auto& A=P.Transitions[J];
        if(A.bIncludesAudio && Scene.MaximumAudibleReactions==0) continue;
        const int32 Code=Out.Options.Add({I,J});
        int32 BundleCode=0;
        for(const auto& Pair:Compact.Actions[I]) if(Pair.Value==J+1) {BundleCode=Pair.Key;break;}
        Out.Stable+=bGrounded?LocalLLMPresentationCode(Code)+TEXT(": ")+P.CharacterId.ToString()+TEXT(" performs ")+A.Meaning+
            (A.bIncludesAudio?TEXT(" [audio]\n"):TEXT(" [silent]\n")):
            LocalLLMPresentationCode(Code)+TEXT("=")+P.CharacterId.ToString()+TEXT("/")+FString::Chr(TCHAR('A'+BundleCode))+TEXT("; ");
    }
    auto Transcript=MakeShared<FJsonObject>(); Transcript->SetField(TEXT("delivered"),Root->TryGetField(TEXT("delivered")));
    FJsonSerializer::Serialize(Transcript,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
    Out.Delivered=TEXT("\nDELIVERED SPEECH: ")+Json+TEXT("\n");
    Out.Stable.ReplaceInline(TEXT("<"),TEXT("\\u003c")); Out.Stable.ReplaceInline(TEXT(">"),TEXT("\\u003e"));
    Out.Delivered.ReplaceInline(TEXT("<"),TEXT("\\u003c")); Out.Delivered.ReplaceInline(TEXT(">"),TEXT("\\u003e"));
    return Out;
}
#endif
