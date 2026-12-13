// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Misc/AutomationTest.h"
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMBundledDirectorExperiment,
    "LocalMultimodalLLM.Native.BundledDirectorExperiment",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMBundledDirectorExperiment::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunBundledDirector")))
    {AddInfo(TEXT("Skipped opt-in bundled director experiment"));return true;}
    const bool bCompact=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneCompactDirector"));
    FString Label=TEXT("unlabeled"),Source;
    FParse::Value(FCommandLine::Get(),TEXT("LocalLLMSceneLabel="),Label);
    const FString Dir=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Benchmarks/DirectorBundles"));
    TSharedPtr<FJsonObject> Fixtures;
    if(!FFileHelper::LoadFileToString(Source,*(Dir/TEXT("fixtures-v1.json"))) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),Fixtures) || !Fixtures.IsValid())
    {AddError(TEXT("Frozen bundled director fixtures are missing/invalid"));return false;}
    FLocalLLMModelInfo Info;
    if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),Info) || !Info.bCompatible)
    {AddError(TEXT("Gemma Starter model is incompatible: ")+Info.Status);return false;}
    TArray<FLocalLLMEvent> Events; bool bCancel=false;
    auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[&]{return bCancel;});
    auto Config=Info.Config; Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    Config.Load.bAllowGpuLoadFallback=false; Backend->LoadModel(Config,FGuid::NewGuid());
    for(const auto& E:Events) if(E.Type==ELocalLLMEventType::Error) AddError(E.Text);
    if(HasAnyErrors()) return false;
    FLocalLLMSceneRequest Base; Base.ConversationId=FGuid::NewGuid();Base.bPlayerAvailable=true;Base.bPlayerParticipating=true;
    Base.Topic=TEXT("Village life and plans"); Base.MaximumAudibleReactions=1;
    for(const auto& Value:Fixtures->GetArrayField(TEXT("people")))
    {
        const auto O=Value->AsObject(); FLocalLLMSceneParticipant P;
        P.CharacterId=FName(O->GetStringField(TEXT("id"))); P.SessionId=FGuid::NewGuid();
        P.PublicDescription=O->GetStringField(TEXT("profile")); P.CurrentState=TEXT("attentive_idle");
        for(const auto& Bundle:Fixtures->GetArrayField(TEXT("bundles")))
        {
            const auto B=Bundle->AsObject(); P.Transitions.Add({FName(B->GetStringField(TEXT("id"))),
                B->GetStringField(TEXT("meaning")),B->GetBoolField(TEXT("audio")),float(B->GetNumberField(TEXT("seconds")))});
        }
        Base.Participants.Add(P); FLocalLLMCharacterProfile C;
        C.CharacterId=P.CharacterId; C.DisplayName=P.CharacterId.ToString(); C.Role=P.PublicDescription;
        Backend->CreateSession(P.SessionId,C,FGuid::NewGuid());
    }
    auto Report=MakeShared<FJsonObject>(); TArray<TSharedPtr<FJsonValue>> Rows;
    int32 Total=0,Correct=0,FloorCorrect=0,ResponderTotal=0,ResponderCorrect=0,Invalid=0,QuietRows=0,QuietViolations=0;
    int32 SelectedActions=0,AdmissibleActions=0,ExpressiveRows=0,ExpressiveCovered=0,AudibleRows=0,AudibleCovered=0;
    int32 DensePlans=0,OrderDisagreements=0,Generated=0; TArray<double> Times;
    TMap<FString,FString> ForwardChoice;
    for(const FString Capability:{FString(TEXT("full")),FString(TEXT("silent-only")),FString(TEXT("routing-only"))})
    for(const auto& Value:Fixtures->GetArrayField(TEXT("cases"))) for(int32 Order=0;Order<2;++Order)
    {
        const auto Case=Value->AsObject(); const FString Id=Case->GetStringField(TEXT("id"));
        auto Scene=Base; Scene.Participants.SetNum(int32(Case->GetNumberField(TEXT("n"))));
        const FName Expected=FName(Case->GetStringField(TEXT("primary")));
        const auto Floor=ELocalLLMSceneFloor(int32(Case->GetNumberField(TEXT("floor"))));
        TSet<FName> Allowed;
        for(const auto& A:Case->GetArrayField(TEXT("allowed"))) Allowed.Add(FName(A->AsString()));
        if(Capability!=TEXT("full")) Scene.MaximumAudibleReactions=0;
        for(auto& P:Scene.Participants)
        {
            if(Capability==TEXT("routing-only")) P.Transitions.Reset();
            else if(Capability==TEXT("silent-only")) P.Transitions.RemoveAll([](const auto& A){return A.bIncludesAudio;});
        }
        Scene.Delivered={{FName(Case->GetStringField(TEXT("from"))),Case->GetStringField(TEXT("text"))}};
        if(Order) for(int32 I=0;I<Scene.Participants.Num()/2;++I) Swap(Scene.Participants[I],Scene.Participants[Scene.Participants.Num()-1-I]);
        const bool bExpressive=Case->GetBoolField(TEXT("expressive")) && Capability!=TEXT("routing-only");
        if(bExpressive) {++ExpressiveRows;if(Capability==TEXT("full")) ++AudibleRows;}
        if(Allowed.IsEmpty() && Capability!=TEXT("routing-only")) ++QuietRows;
        ++Total; if(Floor==ELocalLLMSceneFloor::Respond) ++ResponderTotal;
        Events.Reset(); const FGuid Request=FGuid::NewGuid(); const double Start=FPlatformTime::Seconds();
        Backend->CoordinateScene(Scene,Request); const double Ms=(FPlatformTime::Seconds()-Start)*1000.0;
        Times.Add(Ms); const auto M=Backend->AuditLastScene(); Generated+=M.GeneratedTokens;
        const auto* Ready=Events.FindByPredicate([&](const auto& E){return E.RequestId==Request && E.Type==ELocalLLMEventType::ScenePlanReady;});
        FString Error;
        for(const auto& E:Events) if(E.Type==ELocalLLMEventType::Error)
        {
            Error+=E.Text+TEXT("\n");
            if(!E.Text.StartsWith(TEXT("Scene compact plan rejected:"))) AddError(E.Text);
        }
        auto Row=MakeShared<FJsonObject>(); Row->SetStringField(TEXT("case"),Id);
        Row->SetStringField(TEXT("capability"),Capability); Row->SetNumberField(TEXT("participants"),Scene.Participants.Num());
        Row->SetNumberField(TEXT("order"),Order); Row->SetNumberField(TEXT("ms"),Ms);
        Row->SetNumberField(TEXT("prefill_ms"),M.PrefillMs); Row->SetNumberField(TEXT("generation_ms"),M.GenerationMs);
        Row->SetNumberField(TEXT("first_route_ms"),M.FirstChoiceMs);
        Row->SetNumberField(TEXT("evaluations"),M.Evaluations); Row->SetNumberField(TEXT("generated_tokens"),M.GeneratedTokens);
        Row->SetNumberField(TEXT("prompt_tokens"),M.PromptTokens); Row->SetNumberField(TEXT("reused_tokens"),M.ReusedTokens);
        Row->SetStringField(TEXT("raw_plan"),M.RawPlan); Row->SetBoolField(TEXT("valid"),Ready!=nullptr);
        Row->SetStringField(TEXT("expected_primary"),Expected.ToString()); Row->SetNumberField(TEXT("expected_floor"),int32(Floor));
        Row->SetStringField(TEXT("error"),Error);
        if(!Ready) {++Invalid;Row->SetBoolField(TEXT("correct"),false);}
        else
        {
            const auto& Plan=Ready->ScenePlan;
            const bool bRouteCorrect=Plan.Floor==Floor && Plan.PrimaryResponder==Expected;
            Correct+=bRouteCorrect; FloorCorrect+=Plan.Floor==Floor;
            if(Floor==ELocalLLMSceneFloor::Respond) ResponderCorrect+=Plan.PrimaryResponder==Expected;
            Row->SetBoolField(TEXT("correct"),bRouteCorrect); Row->SetStringField(TEXT("primary"),Plan.PrimaryResponder.ToString());
            Row->SetNumberField(TEXT("floor"),int32(Plan.Floor));
            bool bHasAdmissible=false,bHasAdmissibleAudio=false; int32 Wrong=0;
            TArray<TSharedPtr<FJsonValue>> Chosen;
            for(const auto& Action:Plan.Reactions)
            {
                ++SelectedActions; const bool bAdmissible=Allowed.Contains(Action.ReactionId);
                AdmissibleActions+=bAdmissible; Wrong+=!bAdmissible; bHasAdmissible|=bAdmissible;
                bHasAdmissibleAudio|=bAdmissible && Plan.AudibleOrder.Contains(Action.CharacterId);
                Chosen.Add(MakeShared<FJsonValueString>(Action.CharacterId.ToString()+TEXT(":")+Action.ReactionId.ToString()));
            }
            ExpressiveCovered+=bExpressive && bHasAdmissible;
            AudibleCovered+=bExpressive && Capability==TEXT("full") && bHasAdmissibleAudio;
            QuietViolations+=Allowed.IsEmpty() && !Plan.Reactions.IsEmpty(); DensePlans+=Plan.Reactions.Num()>2;
            Row->SetArrayField(TEXT("actions"),Chosen); Row->SetNumberField(TEXT("wrong_actions"),Wrong);
            Row->SetNumberField(TEXT("audio_count"),Plan.AudibleOrder.Num());
            Row->SetBoolField(TEXT("expressive_covered"),bExpressive && bHasAdmissible);
            Row->SetBoolField(TEXT("audible_covered"),bExpressive && bHasAdmissibleAudio);
            const FString Choice=FString::FromInt(int32(Plan.Floor))+TEXT(":")+Plan.PrimaryResponder.ToString();
            const FString Key=Capability+TEXT(":")+Id;
            if(!Order) ForwardChoice.Add(Key,Choice);
            else if(ForwardChoice.Contains(Key)) OrderDisagreements+=ForwardChoice[Key]!=Choice;
        }
        for(const auto& P:Scene.Participants) TestTrue(TEXT("Director does not commit NPC conversation history"),Backend->AuditCommittedCache(P.SessionId).History.IsEmpty());
        Rows.Add(MakeShared<FJsonValueObject>(Row));
    }
    bCancel=true; Events.Reset(); Backend->CoordinateScene(Base,FGuid::NewGuid());
    TestFalse(TEXT("Cancelled director emits no executable plan"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::ScenePlanReady;}));
    bCancel=false; Backend->UnloadModel(FGuid::NewGuid());
    Times.Sort(); Report->SetStringField(TEXT("label"),Label);
    Report->SetStringField(TEXT("fixture_version"),Fixtures->GetStringField(TEXT("version")));
    Report->SetStringField(TEXT("method"),bCompact?(FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneChatFields"))?
        TEXT("non-blind representation ablation: cached canonical user/model turn per named field"):
        (FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneNamedFields"))?
        TEXT("non-blind representation ablation: named fields with cached teacher-forced labels and bounded generated codes"):
        TEXT("compact autoregressive code sequence with shared bundle catalog"))):TEXT("existing hierarchical scoring with atomic bundle choices"));
    Report->SetStringField(TEXT("scope"),TEXT("Headless whole scene plan only; not audible response latency. Fresh before first run, no longer blind afterward. Optional reaction admissibility is authored, not a universal quality score."));
    Report->SetNumberField(TEXT("correct"),Correct); Report->SetNumberField(TEXT("total"),Total);
    Report->SetNumberField(TEXT("floor_correct"),FloorCorrect); Report->SetNumberField(TEXT("responder_correct"),ResponderCorrect);
    Report->SetNumberField(TEXT("responder_total"),ResponderTotal); Report->SetNumberField(TEXT("invalid"),Invalid);
    Report->SetNumberField(TEXT("quiet_rows"),QuietRows); Report->SetNumberField(TEXT("quiet_violations"),QuietViolations);
    Report->SetNumberField(TEXT("selected_actions"),SelectedActions); Report->SetNumberField(TEXT("admissible_actions"),AdmissibleActions);
    Report->SetNumberField(TEXT("expressive_rows"),ExpressiveRows); Report->SetNumberField(TEXT("expressive_covered"),ExpressiveCovered);
    Report->SetNumberField(TEXT("audible_rows"),AudibleRows); Report->SetNumberField(TEXT("audible_covered"),AudibleCovered);
    Report->SetNumberField(TEXT("dense_plans"),DensePlans); Report->SetNumberField(TEXT("order_disagreements"),OrderDisagreements);
    Report->SetNumberField(TEXT("generated_tokens"),Generated);
    Report->SetBoolField(TEXT("persistent_pool"),FParse::Param(FCommandLine::Get(),TEXT("LocalLLMScenePersistentPool")));
    Report->SetBoolField(TEXT("mtp"),false); Report->SetBoolField(TEXT("mechanics_valid"),!HasAnyErrors());
    if(!Times.IsEmpty()) {Report->SetNumberField(TEXT("p50_ms"),Times[Times.Num()/2]);Report->SetNumberField(TEXT("p95_ms"),Times[FMath::Min(Times.Num()-1,FMath::FloorToInt(Times.Num()*0.95))]);}
    Report->SetArrayField(TEXT("rows"),Rows); FString Json;
    FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));
    const FString Path=Dir/(FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S"))+TEXT(".json"));
    FFileHelper::SaveStringToFile(Json,*Path);
    AddInfo(FString::Printf(TEXT("Bundled director %s: %d/%d routes, %d invalid; %s"),*Label,Correct,Total,Invalid,*Path));
    return !HasAnyErrors(); // Accuracy and optional expression coverage are reported separately.
}
#endif
