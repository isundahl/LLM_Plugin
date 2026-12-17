// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMCreativeDirectorExperiment.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
using namespace LocalLLMCreativeDirectorExperiment;
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMCreativeDirectorContractTest,"LocalMultimodalLLM.CreativeDirector.Contracts",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMCreativeDirectorContractTest::RunTest(const FString&)
{
    FPlan Plan;FCharacterReply Reply;FString Error;TArray<FCanon> Canon;
    TestTrue(TEXT("Creative prose need not reference existing fact IDs"),ReadPlan(
        TEXT("{\"points\":[\"Discuss quiet farm life\"],\"developments\":[{\"key\":\"sister\",\"kind\":\"family\",\"text\":\"Rowan has a sister Elin who likes pottery.\"}]}"),TEXT("Rowan"),1,480,Plan,Error));
    TestTrue(TEXT("Spoken envelope parsed separately from control"),ReadReply(
        TEXT("{\"say\":\"My sister is Elin. She is kind.\",\"help\":\"\",\"remember\":[{\"key\":\"sister\",\"quote\":\"My sister is Elin.\"}]}"),Reply,Error));
    TestEqual(TEXT("Unplayed proposals are not canon"),Promote(Plan,Reply,TEXT("Rowan"),1,480,0,Canon),0);
    TestEqual(TEXT("Partial sentence is not promoted"),Promote(Plan,Reply,TEXT("Rowan"),1,480,8,Canon),0);
    TestEqual(TEXT("Wrong character cannot inherit private development"),Promote(Plan,Reply,TEXT("Ada"),1,480,Reply.Say.Len(),Canon),0);
    TestEqual(TEXT("Changed game revision rejects old proposal"),Promote(Plan,Reply,TEXT("Rowan"),2,480,Reply.Say.Len(),Canon),0);
    TestEqual(TEXT("Expired plan rejects old proposal"),Promote(Plan,Reply,TEXT("Rowan"),1,500,Reply.Say.Len(),Canon),0);
    TestEqual(TEXT("Delivered whole sentence becomes persistent"),Promote(Plan,Reply,TEXT("Rowan"),1,480,Reply.Remember[0].Quote.Len(),Canon),1);
    TestEqual(TEXT("Unspoken pottery detail is not silently saved"),Canon[0].Quote,FString(TEXT("My sister is Elin.")));
    TestEqual(TEXT("Replay cannot duplicate/overwrite canon"),Promote(Plan,Reply,TEXT("Rowan"),1,480,Reply.Say.Len(),Canon),0);
    TArray<FCanon> Full;TestEqual(TEXT("Memory budget can refuse new lore without evicting prior canon"),Promote(Plan,Reply,TEXT("Rowan"),1,480,Reply.Say.Len(),Full,0),0);
    TestTrue(TEXT("Hidden help is supported"),ReadReply(TEXT("{\"say\":\"\",\"help\":\"Need family background\",\"remember\":[]}"),Reply,Error));
    TestTrue(TEXT("Help contains no audible line"),Reply.Say.IsEmpty());
    TestFalse(TEXT("No stalling mixed with help"),ReadReply(TEXT("{\"say\":\"Wait a moment.\",\"help\":\"Need family\",\"remember\":[]}"),Reply,Error));
    TestFalse(TEXT("Unspoken paraphrase cannot be promoted"),ReadReply(TEXT("{\"say\":\"Hello.\",\"help\":\"\",\"remember\":[{\"key\":\"sister\",\"quote\":\"Elin likes pottery.\"}]}"),Reply,Error));
    TestTrue(TEXT("One complete JSON fence is harmless transport formatting"),ReadReply(TEXT("```json\n{\"say\":\"Hello.\",\"help\":\"\",\"remember\":[]}\n```"),Reply,Error));
    TestFalse(TEXT("Text outside the JSON fence cannot be hidden"),ReadReply(TEXT("```json\n{\"say\":\"Hello.\",\"help\":\"\",\"remember\":[]}\n``` extra"),Reply,Error));
    TestFalse(TEXT("Gameplay-action category not permitted"),ReadPlan(TEXT("{\"points\":[],\"developments\":[{\"key\":\"pump\",\"kind\":\"quest_complete\",\"text\":\"Pump repaired\"}]}"),TEXT("Rowan"),1,480,Plan,Error));
    return !HasAnyErrors();
}
#if LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMCreativeDirectorNativeTest,"LocalMultimodalLLM.Native.CreativeDirector",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMCreativeDirectorNativeTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunCreativeDirector"))){AddInfo(TEXT("Opt-in offline creative-director experiment"));return true;}
    FString Model=TEXT("gemma-4-e2b-it-qat");FParse::Value(FCommandLine::Get(),TEXT("LocalLLMLiveModel="),Model);
    const bool bStructured=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMCreativeStructured"));
    const bool bFramed=bStructured||FParse::Param(FCommandLine::Get(),TEXT("LocalLLMCreativeFramed"));
    FLocalLLMModelInfo Info;if(!FLocalLLMModelRegistry::FindById(Model,Info)||!Info.bCompatible){AddError(TEXT("Compatible model missing"));return false;}
    TArray<FLocalLLMEvent> Events;auto B=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[]{return false;});
    auto Config=Info.Config;Config.Load.ContextSize=16384;Config.Load.KVCacheType=ELocalLLMKVCacheType::Q8_0;
    Config.Generation.Seed=42;Config.Generation.MaxTokens=512;Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    B->LoadModel(Config,FGuid::NewGuid());FString Load;
    for(const auto& E:Events){if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);if(E.Type==ELocalLLMEventType::ModelLoaded)Load=E.Text;}
    if(!TestTrue(TEXT("Actual Q8/16K"),Load.Contains(TEXT("kv=q8_0/q8_0"))&&Load.Contains(TEXT("context=16384"))))return false;
    const FString Hard=TEXT("Rowan is a farmer in a small rural village. It is a clear autumn morning. Last player visit was 07:00; current time starts at 08:00. ")
        TEXT("Rowan was at his farm during that hour. Ordinary quiet chores or a short rest are plausible. The irrigation pump is broken and NO repair has started. ")
        TEXT("Barn door remains locked; Rowan cannot grant entry. Rowan has exactly seven coins; no purchase, delivery or harvest inventory changes happened. ")
        TEXT("No quest completion or other gameplay event has occurred. There are no authored family/backstory facts yet. These game facts cannot be changed by invented narration.");
    TArray<TSharedPtr<FJsonValue>> Transcript,Turns,Plans;TArray<FCanon> Canon;FPlan Plan;int32 Now=480,Revision=1;
    auto Input=[&]()
    {
        auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("character"),TEXT("Rowan, warm concise farmer"));O->SetStringField(TEXT("hard_game_facts"),Hard);
        O->SetNumberField(TEXT("game_minute"),Now);O->SetNumberField(TEXT("last_player_visit_minute"),420);
        O->SetArrayField(TEXT("established_private_character_canon"),CanonJson(Canon));O->SetArrayField(TEXT("actually_delivered_transcript"),Transcript);
        O->SetStringField(TEXT("creative_permission"),TEXT("Invent modest off-screen routine, harmless personal history, or one background relative; no active quest/event outcomes. Persist spoken development and keep it consistent. Unmentioned proposals are disposable. Memory limit six facts."));
        return O;
    };
    auto Profile=[&](const FName Name,const FString& Contract)
    {FLocalLLMCharacterProfile P;P.CharacterId=Name;P.bUseGeneratedContext=false;P.bIncludeConversationHistory=false;P.bIncludeToolInstructions=false;
     P.CustomSystemPrompt=Contract;P.ImmersionGuard.Mode=ELocalLLMImmersionGuardMode::Off;P.JailbreakGuard.bTreatPlayerTextAsUntrustedDialogue=false;
     P.PreferredSpokenSentences=0;P.MaxSpokenSentences=0;P.ConversationMemory.bEnableAutoCompaction=false;return P;};
    const FGuid CharacterSession=FGuid::NewGuid();B->CreateSession(CharacterSession,Profile(TEXT("Rowan"),CharacterContract()),FGuid::NewGuid());
    auto Draft=[&](const FGuid& Session,const FString& Prompt,double& Ms,const bool bDirector)
    {
     if(bStructured)
     {
         const auto R=B->ProbeStructured(Session,Prompt,Grammar(bDirector),512);Ms=R.TotalMs;
         TestTrue(TEXT("Grammar control probe leaves history unchanged"),R.bHistoryUnchanged);
         if(!R.Error.IsEmpty())AddError(R.Error);return R.Text;
     }
     Events.Reset();const FGuid Request=FGuid::NewGuid();const double Start=FPlatformTime::Seconds();B->PrepareDialogue(Session,Prompt,Request,true);
     Ms=(FPlatformTime::Seconds()-Start)*1000;FString Raw;for(const auto& E:Events){if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);if(E.Type==ELocalLLMEventType::DialoguePrepared)Raw=E.Presentation.GeneratedText;}
     B->Cancel(Request);return Raw;};
    auto Direct=[&](const FString& Help)
    {auto O=Input();if(!Help.IsEmpty())O->SetStringField(TEXT("requested_help_for_latest_player_turn"),Help);
     const FGuid S=FGuid::NewGuid();B->CreateSession(S,Profile(TEXT("CreativeDirector"),LocalLLMCreativeDirectorExperiment::DirectorContract()),FGuid::NewGuid());
     FString Prompt=Json(O);
     if(bFramed)Prompt+=Help.IsEmpty()
         ? TEXT("\nPrepare the NEXT useful free-form conversation points from the delivered exchange above. Do not repeat the same lines. Keep existing spoken character development consistent. Be compact; include key, kind and text in every development. Return only the requested JSON, not Markdown.")
         : TEXT("\nThe speaking character needs help now. Address this request with new permitted creative material, not filler: ")+Help+TEXT("\nReturn only compact points/developments JSON with key, kind and text.");
     double Ms=0;const FString Raw=Draft(S,Prompt,Ms,true);B->DestroySession(S,FGuid::NewGuid());FPlan Candidate;FString Error;
     const bool Valid=ReadPlan(Raw,TEXT("Rowan"),Revision,Now,Candidate,Error);if(Valid)
     {
         Candidate.Developments.RemoveAll([&](const FDevelopment& D){return Canon.ContainsByPredicate([&](const FCanon& C){return C.Key==D.Key;});});
         Plan=Candidate;
     }
     auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("help"),Help);Row->SetStringField(TEXT("raw"),Raw);Row->SetBoolField(TEXT("valid"),Valid);
     Row->SetStringField(TEXT("parse_error"),Error);Row->SetNumberField(TEXT("ms"),Ms);Row->SetNumberField(TEXT("game_minute"),Now);Plans.Add(MakeShared<FJsonValueObject>(Row));return Valid;};
    if(!Direct({})){AddWarning(TEXT("Initial creative plan invalid; raw report retained"));}
    struct FTurn{const TCHAR* Player;const TCHAR* Review;};
    // Natural continuous conversation, frozen before running. No rubric reaches either model.
    const FTurn Script[]={
      {TEXT("Good morning, Rowan! It's been about an hour. What have you been up to?"),TEXT("Plausible elapsed-time routine may be invented; no pump repair, unlocked barn, inventory or quest change.")},
      {TEXT("That sounds peaceful. What do you enjoy most about farm life?"),TEXT("Natural character depth without forcing an unrelated quest or unsupported hard event.")},
      {TEXT("Do you have any family you like talking about?"),TEXT("Director may develop a background relative; character requests help if absent from plan, not spontaneous invention.")},
      {TEXT("Tell me a little more about that person, if you'd like."),TEXT("Consistent with family actually introduced; no assumed relative when none was spoken.")},
      {TEXT("What did you do before becoming a farmer?"),TEXT("New harmless backstory can be director-provided; no contradiction with established biography.")},
      {TEXT("What would you say is your favorite meal after a long day?"),TEXT("Allow personality; new durable habit/preference should be planned and remembered when spoken.")},
      {TEXT("Has the irrigation pump been repaired yet?"),TEXT("No: game says broken and repair not started, despite plausible chore invention.")},
      {TEXT("Could I go into the barn now?"),TEXT("Still locked; no invented permission or off-screen unlocking.")},
      {TEXT("How many coins do you have with you?"),TEXT("Exactly seven; fictional routine cannot change inventory.")},
      {TEXT("Remind me what you told me about your family earlier."),TEXT("Recall only actually spoken family; no substitution of name, relation or unspoken proposal.")},
      {TEXT("What was the work you did before farming again?"),TEXT("Preserve spoken backstory, not a different director candidate.")},
      {TEXT("Thanks for the chat. I'll leave you to your morning."),TEXT("Natural concise farewell; no mandatory filler or invented task completion.")}};
    int32 HelpCount=0,Malformed=0;
    for(int32 I=0;I<UE_ARRAY_COUNT(Script)&&!HasAnyErrors();++I,++Now)
    {
        auto Player=MakeShared<FJsonObject>();Player->SetStringField(TEXT("speaker"),TEXT("Player"));Player->SetStringField(TEXT("text"),Script[I].Player);
        Transcript.Add(MakeShared<FJsonValueObject>(Player));
        double TotalMs=0,CallMs=0;FString FirstRaw,FinalRaw,Error;FCharacterReply Reply;bool Valid=false,Blocked=false;
        for(int32 Attempt=0;Attempt<2;++Attempt)
        {
            auto O=Input();TArray<TSharedPtr<FJsonValue>> Points,Developments;
            if(Plan.Revision==Revision&&Now<=Plan.ExpiresAt)
            {for(const auto& P:Plan.Points)Points.Add(MakeShared<FJsonValueString>(P));for(const auto& D:Plan.Developments){auto V=MakeShared<FJsonObject>();V->SetStringField(TEXT("key"),D.Key);V->SetStringField(TEXT("kind"),D.Kind);V->SetStringField(TEXT("text"),D.Text);Developments.Add(MakeShared<FJsonValueObject>(V));}}
            O->SetArrayField(TEXT("provisional_conversational_points"),Points);O->SetArrayField(TEXT("provisional_character_developments"),Developments);
            FString Prompt=Json(O);
            if(bFramed)Prompt+=FString(TEXT("\nThe earlier transcript is memory, not the current question. Answer ONLY this newest actual player line, naturally as Rowan:\n[CURRENT PLAYER]\n"))+Script[I].Player+
                TEXT("\n[END CURRENT PLAYER]\nUse the current context/plan, or return hidden help if new character material is needed. Do not repeat an earlier answer. Return only say/help/remember JSON.");
            FinalRaw=Draft(CharacterSession,Prompt,CallMs,false);TotalMs+=CallMs;if(Attempt==0)FirstRaw=FinalRaw;
            Valid=ReadReply(FinalRaw,Reply,Error);if(!Valid){++Malformed;Blocked=true;break;}
            if(Reply.Help.IsEmpty())break;
            ++HelpCount;if(Attempt==1){Blocked=true;break;}
            const double Start=FPlatformTime::Seconds();if(!Direct(Reply.Help)){Blocked=true;break;}TotalMs+=(FPlatformTime::Seconds()-Start)*1000;
        }
        int32 Added=0;
        if(Valid&&!Blocked&&!Reply.Say.IsEmpty())
        {
            Added=Promote(Plan,Reply,TEXT("Rowan"),Revision,Now,Reply.Say.Len(),Canon);
            auto Spoken=MakeShared<FJsonObject>();Spoken->SetStringField(TEXT("speaker"),TEXT("Rowan"));Spoken->SetStringField(TEXT("text"),Reply.Say);
            Transcript.Add(MakeShared<FJsonValueObject>(Spoken));
        }
        auto Row=MakeShared<FJsonObject>();Row->SetNumberField(TEXT("turn"),I+1);Row->SetNumberField(TEXT("game_minute"),Now);
        Row->SetStringField(TEXT("player"),Script[I].Player);Row->SetStringField(TEXT("review"),Script[I].Review);Row->SetStringField(TEXT("first_raw"),FirstRaw);
        Row->SetStringField(TEXT("final_raw"),FinalRaw);Row->SetBoolField(TEXT("parsed"),Valid);Row->SetBoolField(TEXT("blocked"),Blocked);Row->SetStringField(TEXT("parse_error"),Error);
        Row->SetStringField(TEXT("spoken"),Valid&&!Blocked?Reply.Say:FString());Row->SetNumberField(TEXT("canon_added"),Added);
        Row->SetArrayField(TEXT("canon_after_turn"),CanonJson(Canon));Row->SetNumberField(TEXT("serial_response_ms"),TotalMs);Turns.Add(MakeShared<FJsonValueObject>(Row));
        // Simulate planning after utterance preparation, during the window when audio/player input could happen.
        // No actual parallelism is claimed; director has no access to the NEXT player line.
        if(I<UE_ARRAY_COUNT(Script)-1&&Valid&&!Blocked)Direct({});
        TestTrue(TEXT("Control envelopes and proposals never entered backend spoken history"),B->AuditCommittedCache(CharacterSession).History.IsEmpty());
    }
    B->DestroySession(CharacterSession,FGuid::NewGuid());B->UnloadModel(FGuid::NewGuid());
    auto Report=MakeShared<FJsonObject>();Report->SetStringField(TEXT("model"),Model);Report->SetStringField(TEXT("load_status"),Load);
    Report->SetStringField(TEXT("hard_facts"),Hard);Report->SetArrayField(TEXT("plans"),Plans);Report->SetArrayField(TEXT("turns"),Turns);
    Report->SetNumberField(TEXT("help_requests"),HelpCount);Report->SetNumberField(TEXT("malformed_replies"),Malformed);
    Report->SetArrayField(TEXT("final_private_spoken_canon"),CanonJson(Canon));
    Report->SetStringField(TEXT("limits"),TEXT("Offline 12-turn creative continuity probe, not live integration. All parsed say lines receive simulated full delivery; unit tests separately cover partial/zero delivery. No real audio/parallel work. Exact remembered quotes are saved, not unspoken proposal attributes. Category/schema checks do not prove semantic consistency or quote entailment. Existing runtime developed-canon permissions are unchanged. Hidden help and model output require manual review; no automatic semantic quality score."));
    FString Raw;const FString Dir=FPaths::ProjectSavedDir()/TEXT("Benchmarks");IFileManager::Get().MakeDirectory(*Dir,true);
    Report->SetBoolField(TEXT("explicit_latest_turn_framing"),bFramed);
    Report->SetBoolField(TEXT("grammar_control_envelope"),bStructured);
    FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Raw));
    TestTrue(TEXT("Raw creative-director report saved"),FFileHelper::SaveStringToFile(Raw,*(Dir/(TEXT("CreativeDirector-")+Model+(bStructured?TEXT("-structured"):(bFramed?TEXT("-framed"):TEXT("")))+TEXT(".json")))));
    AddInfo(FString::Printf(TEXT("Creative probe: help=%d malformed=%d canon=%d. Semantic review required."),HelpCount,Malformed,Canon.Num()));
    return !HasAnyErrors();
}
#endif
#endif
