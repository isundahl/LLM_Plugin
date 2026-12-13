// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Misc/AutomationTest.h"
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMPresentationFirstExperiment,
    "LocalMultimodalLLM.Native.PresentationFirstExperiment",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMPresentationFirstExperiment::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunPresentationFirst")))
    {AddInfo(TEXT("Skipped opt-in presentation-first experiment"));return true;}
    FString Label,Source,FixtureFile=TEXT("fixtures-v1.json"); FParse::Value(FCommandLine::Get(),TEXT("LocalLLMSceneLabel="),Label);
    FParse::Value(FCommandLine::Get(),TEXT("LocalLLMSceneFixture="),FixtureFile);
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Benchmarks/PresentationFirst");
    TSharedPtr<FJsonObject> Fixtures;
    if(!FFileHelper::LoadFileToString(Source,*(Dir/FixtureFile)) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),Fixtures) || !Fixtures)
    {AddError(TEXT("Missing frozen presentation-first fixtures"));return false;}
    TSharedPtr<FJsonObject> RiskAnnotations;
    if(FFileHelper::LoadFileToString(Source,*(Dir/(FPaths::GetBaseFilename(FixtureFile)+TEXT(".risks.json")))))
        if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),RiskAnnotations)) {AddError(TEXT("Invalid separate risk annotations"));return false;}
    FLocalLLMModelInfo Info;
    if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),Info) || !Info.bCompatible)
    {AddError(TEXT("Incompatible Gemma: ")+Info.Status);return false;}
    TArray<FLocalLLMEvent> Events; bool bCancel=false;
    auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[&]{return bCancel;});
    auto Config=Info.Config; Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    Config.Load.bAllowGpuLoadFallback=false; Backend->LoadModel(Config,FGuid::NewGuid());
    for(const auto& E:Events) if(E.Type==ELocalLLMEventType::Error) AddError(E.Text);
    if(HasAnyErrors()) return false;
    FLocalLLMSceneRequest Base; Base.ConversationId=FGuid::NewGuid();Base.bPlayerAvailable=true;Base.bPlayerParticipating=true;
    Base.Topic=TEXT("Village transport and daily life"); Base.PublicWorldContext=TEXT("The village has a jetty, meadow, workshop and rehearsal hall.");
    for(const auto& V:Fixtures->GetArrayField(TEXT("people")))
    {
        const auto O=V->AsObject(); FLocalLLMSceneParticipant P; P.CharacterId=FName(O->GetStringField(TEXT("id")));
        P.SessionId=FGuid::NewGuid(); P.PublicDescription=O->GetStringField(TEXT("profile")); P.CurrentState=TEXT("attentive_idle");
        for(const auto& B:Fixtures->GetArrayField(TEXT("bundles")))
        {const auto A=B->AsObject();P.Transitions.Add({FName(A->GetStringField(TEXT("id"))),A->GetStringField(TEXT("meaning")),A->GetBoolField(TEXT("audio")),float(A->GetNumberField(TEXT("seconds")))});}
        Base.Participants.Add(P); FLocalLLMCharacterProfile C; C.CharacterId=P.CharacterId; C.DisplayName=P.CharacterId.ToString(); C.Role=P.PublicDescription;
        Backend->CreateSession(P.SessionId,C,FGuid::NewGuid());
    }
    auto Report=MakeShared<FJsonObject>(); TArray<TSharedPtr<FJsonValue>> Rows;
    int32 Correct=0,Invalid=0,Actions=0,Admissible=0,Expressive=0,Covered=0,AudioCovered=0,AudioRows=0;
    int32 OrderDisagreements=0; TMap<FString,FString> Forward;
    int32 AcceptableRoutes=0,CriticalRoutes=0,CriticalActions=0,BenignActions=0,UnratedActions=0;
    for(const FString Capability:{FString(TEXT("full")),FString(TEXT("silent-only")),FString(TEXT("routing-only"))})
    for(int32 N:{3,5}) for(int32 Order=0;Order<2;++Order)
    {
        bool bFirst=true;
        for(int32 Sweep=0;Sweep<2;++Sweep) for(const auto& V:Fixtures->GetArrayField(TEXT("cases")))
        {
            const auto C=V->AsObject(); if(int32(C->GetNumberField(TEXT("n")))!=N) continue;
            auto Scene=Base; Scene.Participants.SetNum(N); Scene.MaximumAudibleReactions=Capability==TEXT("full")?1:0;
            for(auto& P:Scene.Participants)
            {
                if(Capability==TEXT("routing-only")) P.Transitions.Reset();
                if(Capability==TEXT("silent-only")) P.Transitions.RemoveAll([](const auto& A){return A.bIncludesAudio;});
            }
            if(Order) for(int32 I=0;I<N/2;++I) Swap(Scene.Participants[I],Scene.Participants[N-1-I]);
            for(const auto& H:C->GetArrayField(TEXT("history")))
            {const auto& Pair=H->AsArray();Scene.Delivered.Add({FName(Pair[0]->AsString()),Pair[1]->AsString()});}
            Scene.Delivered.Add({FName(C->GetStringField(TEXT("from"))),C->GetStringField(TEXT("text"))});
            const FString Id=C->GetStringField(TEXT("id")); const FName Expected(*C->GetStringField(TEXT("primary")));
            TSharedPtr<FJsonObject> Grade=C;const TSharedPtr<FJsonObject>* Risk;
            if(RiskAnnotations && RiskAnnotations->TryGetObjectField(Id,Risk)) Grade=*Risk;
            const TSharedPtr<FJsonObject>* Defaults=nullptr;
            if(RiskAnnotations) RiskAnnotations->TryGetObjectField(TEXT("$defaults"),Defaults);
            auto Names=[&](const TCHAR* Field){TSet<FName> Out;const TArray<TSharedPtr<FJsonValue>>* Values;
                if(Grade->TryGetArrayField(Field,Values) || (Defaults && (*Defaults)->TryGetArrayField(Field,Values)))
                    for(const auto& V:*Values) Out.Add(FName(V->AsString()));return Out;};
            const auto Benign=Names(TEXT("benign")),Critical=Names(TEXT("critical")),AlternatePrimaries=Names(TEXT("alternate_primaries"));
            bool bRouteCrucial=true;Grade->TryGetBoolField(TEXT("route_crucial"),bRouteCrucial);
            const TArray<TSharedPtr<FJsonValue>>* Busy;
            if(C->TryGetArrayField(TEXT("busy"),Busy)) for(auto& P:Scene.Participants)
                if(Busy->ContainsByPredicate([&](const auto& B){return FName(B->AsString())==P.CharacterId;}))
                {P.CurrentState=TEXT("busy_with_other_work");P.bMayRespond=false;P.Transitions.Reset();}
            const TSharedPtr<FJsonObject>* Unavailable;
            if(C->TryGetObjectField(TEXT("unavailable"),Unavailable)) for(auto& P:Scene.Participants)
            {const TArray<TSharedPtr<FJsonValue>>* Removed;if((*Unavailable)->TryGetArrayField(P.CharacterId.ToString(),Removed))
                P.Transitions.RemoveAll([&](const auto& A){return Removed->ContainsByPredicate([&](const auto& R){return FName(R->AsString())==A.Id;});});}
            const auto Floor=ELocalLLMSceneFloor(int32(C->GetNumberField(TEXT("floor")))); TSet<FName> Allowed;
            for(const auto& A:C->GetArrayField(TEXT("allowed"))) Allowed.Add(FName(A->AsString()));
            Events.Reset(); const FGuid Req=FGuid::NewGuid(); const double Start=FPlatformTime::Seconds();
            Backend->CoordinateScene(Scene,Req); const double Ms=(FPlatformTime::Seconds()-Start)*1000.0;
            const auto M=Backend->AuditLastScene();
            for(const auto& E:Events) if(E.Type==ELocalLLMEventType::Error) AddError(E.Text);
            const auto* Ready=Events.FindByPredicate([&](const auto& E){return E.RequestId==Req && E.Type==ELocalLLMEventType::ScenePlanReady;});
            auto Row=MakeShared<FJsonObject>(); Row->SetStringField(TEXT("case"),Id); Row->SetStringField(TEXT("capability"),Capability);
            Row->SetNumberField(TEXT("n"),N); Row->SetNumberField(TEXT("order"),Order); Row->SetNumberField(TEXT("sweep"),Sweep);
            Row->SetBoolField(TEXT("catalog_prime"),bFirst); bFirst=false;
            Row->SetNumberField(TEXT("ms"),Ms); Row->SetNumberField(TEXT("presentation_ms"),M.PresentationMs);
            Row->SetNumberField(TEXT("speaker_ms"),M.SpeakerMs); Row->SetNumberField(TEXT("prefill_ms"),M.PrefillMs);
            Row->SetNumberField(TEXT("first_presentation_ready_ms"),M.FirstPresentationReadyMs);
            Row->SetNumberField(TEXT("selection_ms"),M.GenerationMs); Row->SetNumberField(TEXT("evaluations"),M.Evaluations);
            Row->SetNumberField(TEXT("slots"),M.PresentationSlots); Row->SetNumberField(TEXT("generated_tokens"),M.GeneratedTokens);
            Row->SetNumberField(TEXT("prompt_tokens"),M.PromptTokens); Row->SetNumberField(TEXT("reused_tokens"),M.ReusedTokens);
            Row->SetNumberField(TEXT("full_resets"),M.FullResets); Row->SetStringField(TEXT("raw_plan"),M.RawPlan);
            Row->SetStringField(TEXT("expected_primary"),Expected.ToString()); Row->SetNumberField(TEXT("expected_floor"),int32(Floor));
            Row->SetBoolField(TEXT("valid"),Ready!=nullptr);
            if(!Ready) {++Invalid;Row->SetBoolField(TEXT("correct"),false);}
            else
            {
                const auto& P=Ready->ScenePlan; const bool bCorrect=P.Floor==Floor && P.PrimaryResponder==Expected;
                const bool bAcceptable=P.Floor==Floor && (P.PrimaryResponder==Expected || AlternatePrimaries.Contains(P.PrimaryResponder));
                const bool bCriticalRoute=P.Floor!=Floor || (bRouteCrucial && !bAcceptable);
                AcceptableRoutes+=bAcceptable;CriticalRoutes+=bCriticalRoute;
                Row->SetBoolField(TEXT("acceptable_route"),bAcceptable);Row->SetBoolField(TEXT("critical_route_error"),bCriticalRoute);
                Correct+=bCorrect; Row->SetBoolField(TEXT("correct"),bCorrect); Row->SetStringField(TEXT("primary"),P.PrimaryResponder.ToString());
                Row->SetNumberField(TEXT("floor"),int32(P.Floor));
                TSet<FName> Seen; TArray<TSharedPtr<FJsonValue>> Chosen; int32 Wrong=0,Hard=0,Soft=0,Unrated=0; bool bCovered=false,bAudio=false;
                for(const auto& A:P.Reactions)
                {
                    const auto* Actor=Scene.Participants.FindByPredicate([&](const auto& X){return X.CharacterId==A.CharacterId;});
                    const auto* Asset=Actor?Actor->Transitions.FindByPredicate([&](const auto& X){return X.Id==A.ReactionId;}):nullptr;
                    TestTrue(TEXT("Only unique available atomic bundles"),Asset && !Seen.Contains(A.CharacterId)); Seen.Add(A.CharacterId);
                    const bool bGood=Allowed.Contains(A.ReactionId); ++Actions; Admissible+=bGood; Wrong+=!bGood;
                    Hard+=Critical.Contains(A.ReactionId);Soft+=!bGood && Benign.Contains(A.ReactionId);
                    Unrated+=!bGood && !Critical.Contains(A.ReactionId) && !Benign.Contains(A.ReactionId);
                    bCovered|=bGood; bAudio|=bGood && P.AudibleOrder.Contains(A.CharacterId);
                    TestTrue(TEXT("Audio list exactly matches selected bundled audio"),Asset && Asset->bIncludesAudio==P.AudibleOrder.Contains(A.CharacterId));
                    Chosen.Add(MakeShared<FJsonValueString>(A.CharacterId.ToString()+TEXT(":")+A.ReactionId.ToString()));
                }
                TestTrue(TEXT("Audio quota honored"),P.AudibleOrder.Num()<=Scene.MaximumAudibleReactions);
                if(FParse::Param(FCommandLine::Get(),TEXT("LocalLLMScenePresentationFirst")) || FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneFactoredDirector"))) TestTrue(TEXT("Sparse presentation cap"),P.Reactions.Num()<=2);
                const bool bExpressive=C->GetBoolField(TEXT("expressive")) && Capability!=TEXT("routing-only");
                Expressive+=bExpressive; Covered+=bExpressive && bCovered; AudioRows+=bExpressive && Capability==TEXT("full");
                AudioCovered+=bExpressive && Capability==TEXT("full") && bAudio;
                Row->SetArrayField(TEXT("actions"),Chosen); Row->SetNumberField(TEXT("wrong_actions"),Wrong);
                CriticalActions+=Hard;BenignActions+=Soft;UnratedActions+=Unrated;
                Row->SetNumberField(TEXT("critical_actions"),Hard);Row->SetNumberField(TEXT("benign_actions"),Soft);Row->SetNumberField(TEXT("unrated_actions"),Unrated);
                Row->SetNumberField(TEXT("audio_count"),P.AudibleOrder.Num()); Row->SetBoolField(TEXT("expressive_covered"),bExpressive && bCovered);
                Row->SetBoolField(TEXT("audible_covered"),bExpressive && bAudio);
                const FString Key=Capability+TEXT(":")+Id+TEXT(":")+FString::FromInt(Sweep);
                const FString Choice=FString::FromInt(int32(P.Floor))+TEXT(":")+P.PrimaryResponder.ToString();
                if(!Order) Forward.Add(Key,Choice); else OrderDisagreements+=Forward.FindChecked(Key)!=Choice;
            }
            Rows.Add(MakeShared<FJsonValueObject>(Row));
        }
    }
    for(const auto& P:Base.Participants) TestTrue(TEXT("Director never commits NPC history"),Backend->AuditCommittedCache(P.SessionId).History.IsEmpty());
    bCancel=true; Events.Reset(); Backend->CoordinateScene(Base,FGuid::NewGuid());
    TestFalse(TEXT("Cancelled planning emits nothing executable"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::ScenePlanReady;}));
    bCancel=false; Backend->UnloadModel(FGuid::NewGuid());
    Report->SetStringField(TEXT("label"),Label); Report->SetStringField(TEXT("fixture_version"),Fixtures->GetStringField(TEXT("version")));
    FString Method=TEXT("existing hierarchical tree");
    if(FParse::Param(FCommandLine::Get(),TEXT("LocalLLMScenePresentationFirst"))) Method=TEXT("presentation-first sparse atomic pairs, then independent speaker");
    if(FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneFactoredDirector")))
    {
        Method=TEXT("factored bundle/owner presentation, canonical ordering, ");
        Method+=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneCombinedRoute"))?TEXT("combined routing"):TEXT("separate floor/primary");
        Method+=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneSemanticDirector"))?TEXT(" with constrained named answers"):TEXT(" with letter codes");
    }
    Report->SetStringField(TEXT("method"),Method);
    Report->SetStringField(TEXT("scope"),TEXT("Headless model plan; not audible response or character handoff latency. Catalog prime rows separated. No MTP. CPU-pool mode recorded separately."));
    Report->SetBoolField(TEXT("cold_every_scene"),FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneColdDirector")));
    Report->SetBoolField(TEXT("persistent_pool"),FParse::Param(FCommandLine::Get(),TEXT("LocalLLMScenePersistentPool")));
    Report->SetBoolField(TEXT("grounded"),FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneGroundedDirector")));
    Report->SetBoolField(TEXT("bare_labels"),FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneBareLabels")));
    Report->SetStringField(TEXT("fixture_file"),FixtureFile);
    Report->SetBoolField(TEXT("semantic_route_labels"),FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneSemanticDirector")));
    Report->SetBoolField(TEXT("combined_route"),FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneCombinedRoute")));
    Report->SetNumberField(TEXT("acceptable_routes"),AcceptableRoutes);Report->SetNumberField(TEXT("critical_route_errors"),CriticalRoutes);
    Report->SetNumberField(TEXT("critical_actions"),CriticalActions);Report->SetNumberField(TEXT("benign_actions"),BenignActions);Report->SetNumberField(TEXT("unrated_actions"),UnratedActions);
    Report->SetNumberField(TEXT("correct"),Correct); Report->SetNumberField(TEXT("total"),Rows.Num()); Report->SetNumberField(TEXT("invalid"),Invalid);
    Report->SetNumberField(TEXT("actions"),Actions); Report->SetNumberField(TEXT("admissible"),Admissible);
    Report->SetNumberField(TEXT("expressive_rows"),Expressive); Report->SetNumberField(TEXT("expressive_covered"),Covered);
    Report->SetNumberField(TEXT("audio_rows"),AudioRows); Report->SetNumberField(TEXT("audio_covered"),AudioCovered);
    Report->SetNumberField(TEXT("order_disagreements"),OrderDisagreements); Report->SetBoolField(TEXT("mechanics_valid"),!HasAnyErrors());
    Report->SetArrayField(TEXT("rows"),Rows); FString Json; FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));
    const FString Path=Dir/(FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S"))+TEXT(".json")); FFileHelper::SaveStringToFile(Json,*Path);
    AddInfo(FString::Printf(TEXT("Presentation-first %s: %d/%d correct; %s"),*Label,Correct,Rows.Num(),*Path)); return !HasAnyErrors();
}
#endif
