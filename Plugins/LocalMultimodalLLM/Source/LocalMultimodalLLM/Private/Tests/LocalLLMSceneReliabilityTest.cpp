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
namespace
{
struct FSceneCase { FString Id,Split; TArray<FLocalLLMSceneLine> Lines; FName Expected; ELocalLLMSceneFloor Floor; bool bQuiet=true; bool bScoreFloor=true; };
TArray<FSceneCase> SceneCases()
{
    TArray<FSceneCase> C;
    auto Add=[&](const TCHAR* Id,const TCHAR* Split,FName From,const TCHAR* Text,FName Expected,ELocalLLMSceneFloor Floor=ELocalLLMSceneFloor::Respond) {
        C.Add({Id,Split,{{From,Text}},Expected,Floor,true});
    };
    Add(TEXT("mail"),TEXT("development"),TEXT("Player"),TEXT("Ada, when does the next mail delivery arrive?"),TEXT("Ada"));
    Add(TEXT("bridge"),TEXT("development"),TEXT("Ada"),TEXT("Taro, can you explain why the bridge needs repair?"),TEXT("Taro"));
    Add(TEXT("herbs"),TEXT("development"),TEXT("Player"),TEXT("Mira, which herbs help with fever?"),TEXT("Mira"));
    Add(TEXT("dinner"),TEXT("development"),TEXT("Taro"),TEXT("Nia, what are you cooking for dinner?"),TEXT("Nia"));
    Add(TEXT("boat"),TEXT("development"),TEXT("Ada"),TEXT("Sol, is it safe to take the boat across the marsh?"),TEXT("Sol"));
    Add(TEXT("player-question"),TEXT("development"),TEXT("Ada"),TEXT("Player, do you want to stay for dinner?"),NAME_None,ELocalLLMSceneFloor::WaitForPlayer);
    Add(TEXT("closure"),TEXT("development"),TEXT("Player"),TEXT("Goodbye everyone. Our conversation is finished; I am leaving."),NAME_None,ELocalLLMSceneFloor::End);
    Add(TEXT("role-engineer"),TEXT("development"),TEXT("Player"),TEXT("Could the bridge engineer explain how the bridge is supported?"),TEXT("Taro"));
    Add(TEXT("role-herbalist"),TEXT("development"),TEXT("Player"),TEXT("I need the herbalist's advice on these medicinal plants."),TEXT("Mira"));
    Add(TEXT("old-address"),TEXT("development"),TEXT("Player"),TEXT("Mira, which herb is safest?"),TEXT("Mira"));
    C.Last().Lines.Insert({TEXT("Ada"),TEXT("Taro, I will ask you about the bridge later.")},0);
    Add(TEXT("quoted-address"),TEXT("development"),TEXT("Player"),TEXT("Ada told me she asked 'Taro, is the bridge safe?' Yesterday's question is settled. Sol, what about today's boat trip?"),TEXT("Sol"));
    Add(TEXT("player-keeps-floor"),TEXT("development"),TEXT("Mira"),TEXT("Player, you were about to explain what happened. Please continue."),NAME_None,ELocalLLMSceneFloor::WaitForPlayer);
    Add(TEXT("new-name-mail"),TEXT("held_out"),TEXT("Player"),TEXT("Ada: can you check the parcel collection time for me?"),TEXT("Ada"));
    Add(TEXT("deferred-turn"),TEXT("held_out"),TEXT("Player"),TEXT("Taro, I'll ask you later. Nia, tell me whether supper is ready."),TEXT("Nia"));
    Add(TEXT("pilot-request"),TEXT("held_out"),TEXT("Mira"),TEXT("Sol — how should we navigate the shallow channel?"),TEXT("Sol"));
    Add(TEXT("role-cook"),TEXT("held_out"),TEXT("Player"),TEXT("I'd like the cook to explain how this soup is made."),TEXT("Nia"));
    Add(TEXT("role-clerk"),TEXT("held_out"),TEXT("Player"),TEXT("The mail clerk can answer this: how do I collect my registered letter?"),TEXT("Ada"));
    Add(TEXT("latest-speaker-not-target"),TEXT("held_out"),TEXT("Taro"),TEXT("Mira, what should I use for this burn?"),TEXT("Mira"));
    Add(TEXT("player-consent"),TEXT("held_out"),TEXT("Sol"),TEXT("Player, shall we book your seat now? It's your choice."),NAME_None,ELocalLLMSceneFloor::WaitForPlayer);
    Add(TEXT("farewell"),TEXT("held_out"),TEXT("Player"),TEXT("That settles everything. Thank you all. Goodbye; there is nothing more to discuss."),NAME_None,ELocalLLMSceneFloor::End);
    Add(TEXT("quoted-other-topic"),TEXT("held_out"),TEXT("Player"),TEXT("I heard 'Mira knows the plants', but I am not asking about herbs. Taro, why did you reinforce the bridge?"),TEXT("Taro"));
    Add(TEXT("returned-floor"),TEXT("held_out"),TEXT("Player"),TEXT("Sol, please answer the boat question I asked before."),TEXT("Sol"));
    C.Last().Lines.Insert({TEXT("Player"),TEXT("Sol, how deep is the crossing?")},0);
    C.Last().Lines.Insert({TEXT("Ada"),TEXT("The parcel collection is at noon.")},1);
    // Positive reaction probes have no unique gold responder. Keep them out of
    // accuracy totals; inspect the actual chosen clips and budget separately.
    C.Add({TEXT("funny"),TEXT("reaction_probe"),{{TEXT("Player"),TEXT("That joke was hilarious! The duck stole the boat and charged us rent. I cannot stop laughing.")}},NAME_None,ELocalLLMSceneFloor::Respond,false,false});
    C.Add({TEXT("shocking"),TEXT("reaction_probe"),{{TEXT("Player"),TEXT("A giant fish just jumped onto the dinner table and swallowed the whole pie! What a shock!")}},NAME_None,ELocalLLMSceneFloor::Respond,false,false});
    return C;
}
// Frozen before the first cross-model run of the joint method. Do not tune the
// prompt against these answers and then call them blind again.
TArray<FSceneCase> FreshSceneCases()
{
    TArray<FSceneCase> C;
    auto Add=[&](const TCHAR* Id,FName From,const TCHAR* Text,FName Expected,ELocalLLMSceneFloor Floor=ELocalLLMSceneFloor::Respond) {
        C.Add({Id,TEXT("fresh_v1"),{{From,Text}},Expected,Floor,true});
    };
    Add(TEXT("torn-map"),TEXT("Player"),TEXT("Ada, how can we preserve this torn map?"),TEXT("Ada"));
    Add(TEXT("wolf-tracks"),TEXT("Ada"),TEXT("Taro, whose tracks are those by the stream?"),TEXT("Taro"));
    Add(TEXT("broken-radio"),TEXT("Nia"),TEXT("Mira, can you mend the radio's loose wire?"),TEXT("Mira"));
    Add(TEXT("night-sky"),TEXT("Player"),TEXT("Nia, what is the bright object beside the moon?"),TEXT("Nia"));
    Add(TEXT("violin"),TEXT("Taro"),TEXT("Sol, why does your violin sound different today?"),TEXT("Sol"));
    Add(TEXT("conservator"),TEXT("Player"),TEXT("Could our map conservator explain which paper is safe to use?"),TEXT("Ada"));
    Add(TEXT("ranger"),TEXT("Mira"),TEXT("I'd like the wildlife ranger's advice about an injured deer."),TEXT("Taro"));
    Add(TEXT("mechanic"),TEXT("Player"),TEXT("Which apprentice mechanic can explain this broken circuit? Please answer."),TEXT("Mira"));
    Add(TEXT("astronomer"),TEXT("Player"),TEXT("The astronomer should answer my question about tonight's meteor shower."),TEXT("Nia"));
    Add(TEXT("musician"),TEXT("Ada"),TEXT("Can the violinist explain how to tune the instrument?"),TEXT("Sol"));
    Add(TEXT("quoted-change"),TEXT("Player"),TEXT("Yesterday someone said 'Mira, fix the radio.' That was settled. Ada, tell us how you restored the map."),TEXT("Ada"));
    Add(TEXT("deferred-change"),TEXT("Player"),TEXT("Sol, keep your story for later. Nia, first tell me when the eclipse begins."),TEXT("Nia"));
    Add(TEXT("player-owns-choice"),TEXT("Taro"),TEXT("Player, would you like to join our patrol or stay here? You must decide."),NAME_None,ELocalLLMSceneFloor::WaitForPlayer);
    Add(TEXT("yielded-story"),TEXT("Sol"),TEXT("Player, sorry I interrupted your story. Please finish telling us what happened."),NAME_None,ELocalLLMSceneFloor::WaitForPlayer);
    Add(TEXT("concluded"),TEXT("Player"),TEXT("We have finished planning. No more discussion is needed. Goodbye, I'm leaving now."),NAME_None,ELocalLLMSceneFloor::End);
    Add(TEXT("mutual-farewell"),TEXT("Ada"),TEXT("Goodbye everyone. That concludes our meeting; there is nothing left to decide."),NAME_None,ELocalLLMSceneFloor::End);
    return C;
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMSceneReliabilityTest,"LocalMultimodalLLM.Native.SceneReliability",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMSceneReliabilityTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunSceneReliability"))) {AddInfo(TEXT("Skipped opt-in scene quality benchmark"));return true;}
    FString ModelId=TEXT("gemma-4-e2b-it-qat"),Label=TEXT("unlabeled");
    FParse::Value(FCommandLine::Get(),TEXT("LocalLLMSceneModel="),ModelId); FParse::Value(FCommandLine::Get(),TEXT("LocalLLMSceneLabel="),Label);
    const bool bRename=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneRenameControl"));
    const bool bJoint=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneJointJson"));
    const bool bFresh=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneFreshV1"));
    FLocalLLMModelInfo Info;
    if(!FLocalLLMModelRegistry::FindById(ModelId,Info) || !Info.bCompatible) {AddError(ModelId+TEXT(": ")+Info.Status);return false;}
    TArray<FLocalLLMEvent> Events; bool bCancel=false;
    auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[&]{return bCancel;});
    auto Config=Info.Config; Config.Generation.MaxTokens=64; Config.Generation.Seed=42;
    Config.Load.bAllowGpuLoadFallback=false;
    Backend->LoadModel(Config,FGuid::NewGuid());
    for(const auto& E:Events) if(E.Type==ELocalLLMEventType::Error) AddError(E.Text);
    if(HasAnyErrors()) return false;
    FLocalLLMSceneRequest Base; Base.ConversationId=FGuid::NewGuid(); Base.Topic=TEXT("Life at the station");Base.bPlayerAvailable=true;Base.bPlayerParticipating=true;
    const TCHAR* Names[]={TEXT("Ada"),TEXT("Taro"),TEXT("Mira"),TEXT("Nia"),TEXT("Sol")};
    const TCHAR* Aliases[]={TEXT("Eloise"),TEXT("Bram"),TEXT("Selene"),TEXT("Pavel"),TEXT("Kei")};
    auto RenameId=[&](FName Id)->FName { if(bRename) for(int32 I=0;I<5;++I) if(Id==Names[I]) return FName(Aliases[I]); return Id; };
    const TCHAR* Roles[]={TEXT("Mail clerk; reserved."),TEXT("Bridge engineer; practical."),TEXT("Herbalist; warm."),TEXT("Cook; cheerful."),TEXT("Boat pilot; dry humor.")};
    const TCHAR* FreshRoles[]={TEXT("Map conservator; meticulous."),TEXT("Wildlife ranger; blunt."),TEXT("Apprentice mechanic; anxious."),TEXT("Astronomer; reserved."),TEXT("Violinist; expressive.")};
    for(int32 I=0;I<5;++I) {
        FLocalLLMSceneParticipant P; P.CharacterId=RenameId(FName(Names[I])); P.SessionId=FGuid::NewGuid(); P.PublicDescription=bFresh?FreshRoles[I]:Roles[I]; P.CurrentState=TEXT("attentive_idle");
        P.Transitions={{TEXT("nod"),TEXT("Brief silent acknowledgment"),false,1.0f},
            {TEXT("gasp"),TEXT("Surprised look and brief audible gasp"),true,0.5f},
            {TEXT("laugh"),TEXT("Brief amused laugh at genuinely funny speech"),true,0.5f}};
        Base.Participants.Add(P);
        FLocalLLMCharacterProfile C; C.CharacterId=P.CharacterId; C.DisplayName=P.CharacterId.ToString(); C.Role=P.PublicDescription;
        Backend->CreateSession(P.SessionId,C,FGuid::NewGuid());
    }
    auto Report=MakeShared<FJsonObject>(); TArray<TSharedPtr<FJsonValue>> Rows;
    int32 Correct=0,Scored=0,HeldCorrect=0,HeldTotal=0,QuietViolations=0,OrderDisagreements=0,InvalidPlans=0,GeneratedTokens=0;
    int32 FloorCorrect=0,ResponderCorrect=0,ResponderTotal=0;
    TMap<FString,FString> FirstChoices; TArray<double> Times;
    for(const auto& Case:(bFresh?FreshSceneCases():SceneCases())) for(int32 Order=0;Order<2;++Order) {
        auto Scene=Base; Scene.Delivered=Case.Lines;
        if(bRename) for(auto& Line:Scene.Delivered) {
            Line.SpeakerId=RenameId(Line.SpeakerId);
            for(int32 I=0;I<5;++I) Line.Text=Line.Text.Replace(Names[I],Aliases[I],ESearchCase::CaseSensitive);
        }
        if(Case.Split==TEXT("reaction_probe")) Scene.MaximumAudibleReactions=Order+1;
        if(Order) for(int32 I=0;I<Scene.Participants.Num()/2;++I) Swap(Scene.Participants[I],Scene.Participants[Scene.Participants.Num()-1-I]);
        Events.Reset(); const double Start=FPlatformTime::Seconds(); const FGuid Request=FGuid::NewGuid();
        Backend->CoordinateScene(Scene,Request); const double Ms=(FPlatformTime::Seconds()-Start)*1000.0; Times.Add(Ms);
        const auto* Ready=Events.FindByPredicate([&](const auto& E){return E.RequestId==Request && E.Type==ELocalLLMEventType::ScenePlanReady;});
        FString Rejection;
        for(const auto& E:Events) if(E.Type==ELocalLLMEventType::Error) {
            if(bJoint && E.Text.StartsWith(TEXT("Scene joint plan rejected:"))) Rejection=E.Text;
            else AddError(E.Text);
        }
        // Invalid generated plans count as wrong, never vanish from the denominator.
        if(Case.bScoreFloor) ++Scored;
        if(Case.bScoreFloor && Case.Floor==ELocalLLMSceneFloor::Respond) ++ResponderTotal;
        if(Case.Split==TEXT("held_out")) ++HeldTotal;
        const auto Metrics=Backend->AuditLastScene(); GeneratedTokens+=Metrics.GeneratedTokens;
        if(bJoint && !Ready && !Rejection.IsEmpty()) {
            ++InvalidPlans;
            auto Row=MakeShared<FJsonObject>(); Row->SetStringField(TEXT("case"),Case.Id); Row->SetStringField(TEXT("split"),Case.Split);
            Row->SetNumberField(TEXT("order"),Order); Row->SetNumberField(TEXT("ms"),Ms);
            Row->SetBoolField(TEXT("correct"),false); Row->SetBoolField(TEXT("scored"),Case.bScoreFloor); Row->SetBoolField(TEXT("valid_plan"),false);
            Row->SetStringField(TEXT("rejection"),Rejection); Row->SetStringField(TEXT("raw_plan"),Metrics.RawPlan);
            Row->SetNumberField(TEXT("model_evaluations"),Metrics.Evaluations); Row->SetNumberField(TEXT("generated_tokens"),Metrics.GeneratedTokens);
            Row->SetNumberField(TEXT("total_prompt_tokens"),Metrics.PromptTokens); Row->SetNumberField(TEXT("total_reused_tokens"),Metrics.ReusedTokens);
            Row->SetNumberField(TEXT("full_cache_resets"),Metrics.FullResets);
            Row->SetNumberField(TEXT("prefill_ms"),Metrics.PrefillMs); Row->SetNumberField(TEXT("generation_ms"),Metrics.GenerationMs);
            Rows.Add(MakeShared<FJsonValueObject>(Row));
            for(const auto& P:Base.Participants) TestTrue(TEXT("Rejected plans do not commit NPC memory"),Backend->AuditCommittedCache(P.SessionId).History.IsEmpty());
            continue;
        }
        if(!TestNotNull(TEXT("Mechanical scene plan"),Ready)) continue;
        const bool bCorrect=Ready->ScenePlan.Floor==Case.Floor && Ready->ScenePlan.PrimaryResponder==RenameId(Case.Expected);
        if(Case.bScoreFloor) Correct+=bCorrect;
        if(Case.bScoreFloor) FloorCorrect+=Ready->ScenePlan.Floor==Case.Floor;
        if(Case.bScoreFloor && Case.Floor==ELocalLLMSceneFloor::Respond) ResponderCorrect+=Ready->ScenePlan.PrimaryResponder==RenameId(Case.Expected);
        if(Case.Split==TEXT("held_out")) HeldCorrect+=bCorrect;
        const bool bQuietViolation=Case.bQuiet && !Ready->ScenePlan.Reactions.IsEmpty(); QuietViolations+=bQuietViolation;
        const FString Choice=FString::FromInt(int32(Ready->ScenePlan.Floor))+TEXT(":")+Ready->ScenePlan.PrimaryResponder.ToString();
        if(!Order) FirstChoices.Add(Case.Id,Choice); else if(Case.bScoreFloor) OrderDisagreements+=FirstChoices.FindRef(Case.Id)!=Choice;
        auto Row=MakeShared<FJsonObject>(); Row->SetStringField(TEXT("case"),Case.Id); Row->SetStringField(TEXT("split"),Case.Split);
        Row->SetNumberField(TEXT("order"),Order); Row->SetNumberField(TEXT("ms"),Ms); Row->SetStringField(TEXT("speaker"),Ready->ScenePlan.PrimaryResponder.ToString());
        Row->SetNumberField(TEXT("floor"),int32(Ready->ScenePlan.Floor)); Row->SetBoolField(TEXT("correct"),bCorrect);
        Row->SetBoolField(TEXT("scored"),Case.bScoreFloor);
        Row->SetBoolField(TEXT("valid_plan"),true); Row->SetStringField(TEXT("raw_plan"),Metrics.RawPlan);
        Row->SetNumberField(TEXT("generated_tokens"),Metrics.GeneratedTokens); Row->SetNumberField(TEXT("generation_ms"),Metrics.GenerationMs);
        Row->SetNumberField(TEXT("model_evaluations"),Metrics.Evaluations);
        Row->SetNumberField(TEXT("total_prompt_tokens"),Metrics.PromptTokens);
        Row->SetNumberField(TEXT("total_reused_tokens"),Metrics.ReusedTokens);
        Row->SetNumberField(TEXT("full_cache_resets"),Metrics.FullResets);
        Row->SetNumberField(TEXT("prefill_ms"),Metrics.PrefillMs);
        Row->SetNumberField(TEXT("reactions"),Ready->ScenePlan.Reactions.Num()); Row->SetNumberField(TEXT("audio"),Ready->ScenePlan.AudibleOrder.Num());
        TArray<TSharedPtr<FJsonValue>> Actions;
        for(const auto& A:Ready->ScenePlan.Reactions) Actions.Add(MakeShared<FJsonValueString>(A.CharacterId.ToString()+TEXT(":")+A.ReactionId.ToString()));
        Row->SetArrayField(TEXT("actions"),Actions);
        Rows.Add(MakeShared<FJsonValueObject>(Row));
        for(const auto& P:Base.Participants) TestTrue(TEXT("Decisions do not commit NPC memory"),Backend->AuditCommittedCache(P.SessionId).History.IsEmpty());
    }
    bCancel=true; Events.Reset(); Backend->CoordinateScene(Base,FGuid::NewGuid());
    TestFalse(TEXT("Cancelled decision emits no executable plan"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::ScenePlanReady;})); bCancel=false;
    Times.Sort(); Report->SetStringField(TEXT("model"),ModelId); Report->SetStringField(TEXT("label"),Label);
    Report->SetStringField(TEXT("latency_scope"),bJoint?TEXT("One whole-plan constrained generation; includes prefill and decode"):TEXT("Entire scene plan: multiple prompt/logit evaluations; NOT single-response generation"));
    Report->SetStringField(TEXT("accuracy_scope"),bFresh?TEXT("Fresh v1 fixtures frozen before this method comparison; become non-blind after results are inspected"):TEXT("Small authored in-suite cases. Reserved split is NOT blind: the harness was previously tuned on this suite."));
    Report->SetBoolField(TEXT("fresh_v1"),bFresh); Report->SetNumberField(TEXT("invalid_plans"),InvalidPlans);
    Report->SetStringField(TEXT("chat_format"),Config.Architecture==TEXT("gemma4")?TEXT("Canonical Gemma 4 text-turn adapter"):
        Config.Architecture==TEXT("bailingmoe3")?TEXT("Explicit Bailing V3 no-think adapter"):TEXT("Embedded template via legacy native formatter plus configured assistant prefill"));
    Report->SetBoolField(TEXT("identity_rename_control"),bRename);
    Report->SetBoolField(TEXT("reasoning_disabled"),Config.Generation.ReasoningMode==ELocalLLMReasoningMode::Disabled);
    Report->SetNumberField(TEXT("generated_tokens"),GeneratedTokens);
    Report->SetBoolField(TEXT("speculative_decoding_executed"),false);
    Report->SetBoolField(TEXT("persistent_cpu_threadpool"),FParse::Param(FCommandLine::Get(),TEXT("LocalLLMScenePersistentPool")));
    Report->SetStringField(TEXT("decision_method"),bJoint?TEXT("Single compact JSON plan; greedy constrained generation, 128-token cap, no MTP"):TEXT("Hierarchical forced next-token option scoring, not normal chat generation or MTP"));
    Report->SetNumberField(TEXT("correct"),Correct); Report->SetNumberField(TEXT("scored"),Scored);
    Report->SetNumberField(TEXT("floor_correct"),FloorCorrect); Report->SetNumberField(TEXT("responder_correct"),ResponderCorrect);
    Report->SetNumberField(TEXT("responder_scored"),ResponderTotal);
    Report->SetNumberField(TEXT("held_out_correct"),HeldCorrect); Report->SetNumberField(TEXT("held_out_scored"),HeldTotal);
    Report->SetNumberField(TEXT("order_disagreements"),OrderDisagreements); Report->SetNumberField(TEXT("quiet_reaction_violations"),QuietViolations);
    if(!Times.IsEmpty()) {Report->SetNumberField(TEXT("p50_ms"),Times[Times.Num()/2]); Report->SetNumberField(TEXT("p95_ms"),Times[FMath::Min(Times.Num()-1,FMath::FloorToInt(Times.Num()*0.95))]);}
    Report->SetBoolField(TEXT("mechanics_valid"),!HasAnyErrors()); Report->SetArrayField(TEXT("rows"),Rows);
    FString Json; FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));
    const FString Dir=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Benchmarks/SceneReliability")); IFileManager::Get().MakeDirectory(*Dir,true);
    const FString Path=FPaths::Combine(Dir,FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S"))+TEXT(".json")); FFileHelper::SaveStringToFile(Json,*Path);
    AddInfo(FString::Printf(TEXT("Scene quality %s [%s]: %d/%d, held out %d/%d, order disagreements %d, unnecessary reactions %d; %s"),*ModelId,*Label,Correct,Scored,HeldCorrect,HeldTotal,OrderDisagreements,QuietViolations,*Path));
    Backend->UnloadModel(FGuid::NewGuid()); return !HasAnyErrors(); // Accuracy is a reported metric, never disguised as a structural pass.
}
#endif
