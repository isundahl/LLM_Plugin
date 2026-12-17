// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#if WITH_DEV_AUTOMATION_TESTS
#include "CoreMinimal.h"
#include "LocalLLMTypes.h"
#include "Dom/JsonObject.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

// Experiment only. Bundles remain atomic: a silent nod and a nod+uh-huh are
// separate authored choices. Deduplicate identical descriptions, not meanings.
struct FLocalLLMCompactSceneInput
{
    FString Cue;
    TArray<TMap<int32,int32>> Actions; // catalog code -> original transition index+1
    bool bHasActions=false;
};
inline FLocalLLMCompactSceneInput MakeLocalLLMCompactSceneInput(const FLocalLLMSceneRequest& Scene,bool bNamedFields=false)
{
    FLocalLLMCompactSceneInput Out;
    TArray<FLocalLLMSceneTransition> Catalog;
    auto Root=MakeShared<FJsonObject>();
    Root->SetStringField(TEXT("topic"),Scene.Topic);
    Root->SetStringField(TEXT("world"),Scene.PublicWorldContext);
    TArray<TSharedPtr<FJsonValue>> Transcript,People,Actions;
    for(const auto& L:Scene.Delivered)
    {
        auto V=MakeShared<FJsonObject>(); V->SetStringField(TEXT("who"),L.SpeakerId.ToString());
        V->SetStringField(TEXT("said"),L.Text); Transcript.Add(MakeShared<FJsonValueObject>(V));
    }
    Root->SetArrayField(TEXT("delivered"),Transcript);
    for(int32 I=0;I<Scene.Participants.Num();++I)
    {
        const auto& P=Scene.Participants[I]; TMap<int32,int32> Codes; Codes.Add(0,0);
        for(int32 J=0;J<P.Transitions.Num();++J)
        {
            const auto& A=P.Transitions[J];
            if(A.bIncludesAudio && Scene.MaximumAudibleReactions==0) continue;
            int32 Index=Catalog.IndexOfByPredicate([&](const auto& B){
                return A.Id==B.Id && A.Meaning==B.Meaning && A.bIncludesAudio==B.bIncludesAudio && A.DurationSeconds==B.DurationSeconds;
            });
            if(Index==INDEX_NONE) Index=Catalog.Add(A);
            Codes.Add(Index+1,J+1); Out.bHasActions=true;
        }
        Out.Actions.Add(Codes);
        auto V=MakeShared<FJsonObject>();
        V->SetStringField(TEXT("route"),FString::Chr(TCHAR('A'+I)));
        V->SetStringField(TEXT("id"),P.CharacterId.ToString());
        V->SetStringField(TEXT("profile"),P.PublicDescription);
        V->SetStringField(TEXT("state"),P.CurrentState.ToString());
        V->SetBoolField(TEXT("can_reply"),P.bMayRespond);
        TArray<int32> Sorted; Codes.GetKeys(Sorted); Sorted.Sort();
        FString Available;
        for(int32 Code:Sorted) Available+=FString::Chr(TCHAR('A'+Code));
        V->SetStringField(TEXT("allowed_bundles"),Available);
        People.Add(MakeShared<FJsonValueObject>(V));
    }
    Root->SetArrayField(TEXT("people"),People);
    auto None=MakeShared<FJsonObject>(); None->SetStringField(TEXT("code"),TEXT("A"));
    None->SetStringField(TEXT("meaning"),TEXT("No change / no cue")); Actions.Add(MakeShared<FJsonValueObject>(None));
    for(int32 I=0;I<Catalog.Num();++I)
    {
        auto V=MakeShared<FJsonObject>(); V->SetStringField(TEXT("code"),FString::Chr(TCHAR('B'+I)));
        V->SetStringField(TEXT("meaning"),Catalog[I].Meaning);
        V->SetBoolField(TEXT("audio"),Catalog[I].bIncludesAudio);
        V->SetNumberField(TEXT("seconds"),Catalog[I].DurationSeconds);
        Actions.Add(MakeShared<FJsonValueObject>(V));
    }
    Root->SetArrayField(TEXT("bundles"),Actions);
    Root->SetNumberField(TEXT("audio_limit"),Scene.MaximumAudibleReactions);
    FString Json; FJsonSerializer::Serialize(Root,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
    Json.ReplaceInline(TEXT("<"),TEXT("\\u003c")); Json.ReplaceInline(TEXT(">"),TEXT("\\u003e"));
    Out.Cue=Json+FString::Printf(TEXT("\nROUTE: A..%c are the listed people; %c=Wait for Player; %c=End. "),
        TCHAR('A'+Scene.Participants.Num()-1),TCHAR('A'+Scene.Participants.Num()),TCHAR('B'+Scene.Participants.Num()));
    if(bNamedFields)
    {
        Out.Cue+=TEXT("Select the option code for the explicitly named CURRENT FIELD. Earlier field selections belong to this temporary plan, not delivered conversation. Bundles are indivisible animation/cue actions. Respect the audio limit for the whole plan. Prefer sparse listener changes, not synchronized reactions from everyone.");
        return Out;
    }
    Out.Cue+=Out.bHasActions?
        TEXT("Output route followed by ONE bundle code per person in roster order, separated by spaces. Example shape only: B A A A A A. Use each person's allowed_bundles. The primary responder's bundle must be A. A bundle combines its animation and cue; never split or invent it. Respect audio_limit across the entire scene. Prefer a sparse plan (zero, one or two reacting listeners), not synchronized reactions from everyone."):
        TEXT("No presentation capabilities are available. Output only the route code, with no reaction fields.");
    return Out;
}
#endif
