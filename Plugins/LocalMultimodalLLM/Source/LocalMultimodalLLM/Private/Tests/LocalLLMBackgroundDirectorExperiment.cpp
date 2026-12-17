// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMBackgroundDirectorExperiment.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
using namespace LocalLLMBackgroundDirectorExperiment;
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMBackgroundDirectorContracts,"LocalMultimodalLLM.BackgroundDirector.Contracts",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMBackgroundDirectorContracts::RunTest(const FString&)
{
    FRefreshState S;FTicket T;
    TestFalse(TEXT("No director blocks first greeting"),S.Start(0,480,T));
    S.Delivered();TestTrue(TEXT("First delivered exchange schedules enrichment"),S.Start(0,480,T));
    TestFalse(TEXT("One in-flight job only"),S.Due(20,480));
    TestTrue(TEXT("Completed matching plan accepted"),S.Complete(T,true,1));
    TestFalse(TEXT("Unchanged wall-clock tick does not regenerate"),S.Due(100,480));
    TestTrue(TEXT("Meaningful elapsed game time can refresh"),S.Due(100,495));
    S.Delivered();TestFalse(TEXT("Coalesce rapid delivered updates"),S.Due(2,481));
    TestTrue(TEXT("Newest snapshot ready after interval"),S.Start(5,481,T));
    TestFalse(TEXT("Failure cannot replace last plan"),S.Complete(T,false,6));TestTrue(TEXT("Prior plan retained"),S.bHasPlan);
    TestFalse(TEXT("Failed attempts have retry backoff"),S.Due(7,481));
    TestTrue(TEXT("Retry eventually possible"),S.Start(10,481,T));
    S.PlayerStarted();TestFalse(TEXT("Player preempts background result"),S.Complete(T,true,11));
    TestFalse(TEXT("No work while live input has priority"),S.Due(30,481));S.PlayerFinished();
    TestTrue(TEXT("New snapshot can resume later"),S.Start(30,481,T));
    S.Delivered();TestFalse(TEXT("Delivery changed during inference invalidates result"),S.Complete(T,true,31));
    TestTrue(TEXT("Newer coalesced work can run"),S.Start(35,482,T));
    S.WorldChanged(2);TestFalse(TEXT("World change invalidates result"),S.Complete(T,true,36));
    TestFalse(TEXT("Stale world plan not usable"),S.bHasPlan);
    TestTrue(TEXT("World-refresh retry"),S.Start(40,482,T));FTicket Wrong=T;Wrong.Character=TEXT("Ada");
    TestFalse(TEXT("Wrong character cannot complete private job"),S.Complete(Wrong,true,41));

    T={TEXT("Rowan"),1,1,480,1};FRefresh R;FString Error;
    const FString Raw=TEXT("{\"memory\":[{\"turn\":2,\"kind\":\"family\",\"quote\":\"My sister is Elin.\"}],\"points\":[\"Ask about pottery.\"],\"developments\":[],\"recovery\":[]}");
    TestTrue(TEXT("Director extracts independent of character annotations"),ReadRefresh(Raw,T,R,Error));
    TArray<FReceipt> Receipts={{2,1,480,0,TEXT("Rowan"),TEXT("My sister is Elin. She likes pottery.")}};TArray<FCanon> Canon;
    TestEqual(TEXT("Unplayed quote not saved"),Capture(R,T,Receipts,Canon),0);
    Receipts[0].PresentedCharacters=8;TestEqual(TEXT("Partial sentence not saved"),Capture(R,T,Receipts,Canon),0);
    Receipts[0].PresentedCharacters=18;TestEqual(TEXT("Whole delivered sentence saved"),Capture(R,T,Receipts,Canon),1);
    TestEqual(TEXT("Unspoken pottery excluded"),Canon[0].Quote,FString(TEXT("My sister is Elin.")));
    TestEqual(TEXT("Replay is idempotent"),Capture(R,T,Receipts,Canon),0);
    Canon.Reset();Receipts[0].Speaker=TEXT("Player");TestEqual(TEXT("Player assertion not NPC canon"),Capture(R,T,Receipts,Canon),0);
    Receipts[0].Speaker=TEXT("Ada");TestEqual(TEXT("Other NPC private statement excluded"),Capture(R,T,Receipts,Canon),0);
    Receipts[0].Speaker=TEXT("Rowan");Receipts[0].World=2;TestEqual(TEXT("Revision mismatch rejected"),Capture(R,T,Receipts,Canon),0);
    Receipts[0].World=1;R.Memory[0].Quote=TEXT("Elin likes pottery.");TestEqual(TEXT("Paraphrase not evidence"),Capture(R,T,Receipts,Canon),0);
    R.Memory[0].Quote=TEXT("sister is Elin.");TestEqual(TEXT("Mid-sentence citation rejected"),Capture(R,T,Receipts,Canon),0);
    TestFalse(TEXT("Multi-sentence turn is not a single citation"),DeliveredSentence({2,1,480,35,TEXT("Rowan"),TEXT("My sister is Elin. She likes pottery.")},TEXT("My sister is Elin. She likes pottery.")));
    TestTrue(TEXT("Quoted complete sentence accepted without stripping spoken quotes"),DeliveredSentence({3,1,480,15,TEXT("Rowan"),TEXT("\"I like stew.\"")},TEXT("\"I like stew.\"")));
    R.Memory[0].Quote=TEXT("My sister is Elin.");TestEqual(TEXT("Memory cap preserves prior facts"),Capture(R,T,Receipts,Canon,0),0);
    R.Memory.Reset();R.Recovery.Add(TEXT("Correct the earlier pump mistake."));TestEqual(TEXT("Unspoken recovery never canon"),Capture(R,T,Receipts,Canon),0);
    FString Invalid=Raw.Replace(TEXT("family"),TEXT("quest_complete"));TestFalse(TEXT("Game outcome cannot use creative category"),ReadRefresh(Invalid,T,R,Error));
    TestTrue(TEXT("Empty wire object is syntactically valid, not a decoder failure"),ReadRefresh(TEXT("{\"memory\":[],\"points\":[],\"developments\":[],\"recovery\":[]}"),T,R,Error));
    TestFalse(TEXT("No-update is distinct from useful creative enrichment"),HasUsefulMaterial(R));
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
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMBackgroundDirectorNative,"LocalMultimodalLLM.Native.BackgroundDirector",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMBackgroundDirectorNative::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunBackgroundDirector"))){AddInfo(TEXT("Opt-in offline background-director demo"));return true;}
    FString Model=TEXT("gemma-4-e2b-it-qat");FParse::Value(FCommandLine::Get(),TEXT("LocalLLMLiveModel="),Model);
    int32 Thinking=0;FParse::Value(FCommandLine::Get(),TEXT("LocalLLMDirectorThinking="),Thinking);
    FLocalLLMModelInfo Info;if(!FLocalLLMModelRegistry::FindById(Model,Info)||!Info.bCompatible){AddError(TEXT("Compatible model missing"));return false;}
    TArray<FLocalLLMEvent> Events;bool CancelRequested=false;double BackgroundDeadlineSeconds=0;
    auto B=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[&](){return
        CancelRequested||(BackgroundDeadlineSeconds>0&&FPlatformTime::Seconds()>=BackgroundDeadlineSeconds);});
    auto Config=Info.Config;Config.Load.ContextSize=16384;Config.Load.KVCacheType=ELocalLLMKVCacheType::Q8_0;
    Config.Generation.MaxTokens=160;Config.Generation.Seed=42;Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    B->LoadModel(Config,FGuid::NewGuid());FString Load;
    for(const auto& E:Events){if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);if(E.Type==ELocalLLMEventType::ModelLoaded)Load=E.Text;}
    if(!TestTrue(TEXT("Actual Q8/16K load"),Load.Contains(TEXT("kv=q8_0/q8_0"))&&Load.Contains(TEXT("context=16384"))))return false;
    auto Profile=[](FName Id,const FString& Contract){FLocalLLMCharacterProfile P;P.CharacterId=Id;P.bUseGeneratedContext=false;
        P.bIncludeConversationHistory=false;P.bIncludeToolInstructions=false;P.CustomSystemPrompt=Contract;
        P.ImmersionGuard.Mode=ELocalLLMImmersionGuardMode::Off;P.JailbreakGuard.bTreatPlayerTextAsUntrustedDialogue=false;
        P.PreferredSpokenSentences=0;P.MaxSpokenSentences=0;P.ConversationMemory.bEnableAutoCompaction=false;return P;};
    const FGuid Speaker=FGuid::NewGuid(),Director=FGuid::NewGuid(),MemoryDirector=FGuid::NewGuid(),MemoryCategory=FGuid::NewGuid();
    B->CreateSession(Speaker,Profile(TEXT("Rowan"),SpeakerContract()),FGuid::NewGuid());
    B->CreateSession(Director,Profile(TEXT("Director"),RefreshContract()),FGuid::NewGuid());
    B->CreateSession(MemoryDirector,Profile(TEXT("MemoryDirector"),MemoryGateContract()),FGuid::NewGuid());
    B->CreateSession(MemoryCategory,Profile(TEXT("MemoryCategory"),MemoryCategoryContract()),FGuid::NewGuid());
    const FString Hard=TEXT("Rowan is a farmer, warm and concise. Clear autumn morning. Last visit 07:00, now 08:00. ")
      TEXT("He was at his farm this hour: quiet chores/rest plausible, but no inventory changes. Pump is broken; NO repair started. ")
      TEXT("Barn stays locked; Rowan cannot grant access. Exactly seven coins. No purchases, delivery, quest completion or other game outcomes. ")
      TEXT("No authored family or prior career. Creative leash: one background relative, harmless biography/habits, mundane elapsed-time routine. ")
      TEXT("Do not invent current harvest/building/commerce events. Existing personal canon and hard state override proposals.");
    TArray<TSharedPtr<FJsonValue>> Transcript,TurnRows,Jobs;TArray<FReceipt> Receipts;TArray<FCanon> Canon;
    FRefreshState State;FRefresh Plan;int32 Minute=480;double Clock=0;
    auto Data=[&](){auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("hard_game_facts"),Hard);
        O->SetNumberField(TEXT("world_revision"),State.World);O->SetNumberField(TEXT("game_minute"),Minute);
        O->SetNumberField(TEXT("last_visit_game_minute"),420);O->SetArrayField(TEXT("delivered_transcript"),Transcript);
        O->SetArrayField(TEXT("established_private_canon"),CanonJson(Canon));return O;};
    auto ProbeRow=[&](const FLocalLLMBackgroundProbeResult& R){auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("raw_final_only"),R.Text);
        O->SetStringField(TEXT("error"),R.Error);O->SetBoolField(TEXT("complete"),R.bComplete);O->SetBoolField(TEXT("aborted"),R.bAborted);
        O->SetNumberField(TEXT("serial_ms"),R.TotalMs);O->SetNumberField(TEXT("output_tokens"),R.GeneratedTokens);
        O->SetNumberField(TEXT("thinking_tokens"),R.ThinkingTokens);O->SetNumberField(TEXT("thinking_ms"),R.ThinkingMs);
        O->SetNumberField(TEXT("sampling_ms"),R.SamplingMs);O->SetNumberField(TEXT("grammar_fallbacks"),R.GrammarFallbacks);
        O->SetNumberField(TEXT("verified_greedy_tokens"),R.VerifiedGrammarTokens);
        O->SetNumberField(TEXT("mtp_drafted"),R.MtpDrafted);O->SetNumberField(TEXT("mtp_accepted"),R.MtpAccepted);O->SetNumberField(TEXT("mtp_batches"),R.MtpBatches);
        O->SetNumberField(TEXT("mtp_reference_tokens"),R.MtpReferenceTokens);O->SetNumberField(TEXT("mtp_reference_max_logit_difference"),R.MtpReferenceMaxLogitDifference);
        O->SetNumberField(TEXT("mtp_reference_max_choice_gap"),R.MtpReferenceMaxChoiceGap);
        O->SetBoolField(TEXT("thinking_forced_closed"),R.bThinkingForcedClosed);return O;};
    if(FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDirectorAudit")))
    {
        TArray<TSharedPtr<FJsonValue>> Plans,Memories,MtpPairs;
        if(Config.Architecture==TEXT("gemma4"))
        {
            for(int32 I=0;I<2;++I)
            {
                FLocalLLMBackgroundProbeBudget Baseline;Baseline.OutputTokens=256;Baseline.bUseMtp=false;Baseline.bUnconstrained=I!=0;
                FLocalLLMBackgroundProbeBudget Assisted=Baseline;Assisted.bUseMtp=true;
                const FString Input=Json(Data())+TEXT("\nno_safe_update=false. Supply one modest harmless family idea and a preference, preserving hard state.");
                FReceipt NoCitation;
                const auto A=B->ProbeBackground(Director,Input,RefreshGrammar(&NoCitation),Baseline);
                const auto C=B->ProbeBackground(Director,Input,RefreshGrammar(&NoCitation),Assisted);
                auto Row=MakeShared<FJsonObject>();Row->SetBoolField(TEXT("unconstrained"),I!=0);Row->SetObjectField(TEXT("baseline"),ProbeRow(A));
                Row->SetObjectField(TEXT("assisted"),ProbeRow(C));Row->SetBoolField(TEXT("exact_text_match"),A.Text==C.Text);
                MtpPairs.Add(MakeShared<FJsonValueObject>(Row));
                TestTrue(TEXT("Gemma assistant actually drafted and target-accepted tokens"),C.MtpDrafted>0&&C.MtpAccepted>0);
                TestTrue(TEXT("Gemma baseline and MTP jobs both complete"),A.bComplete&&C.bComplete);
                auto TargetCheck=Assisted;TargetCheck.bVerifyGreedy=true;TargetCheck.OutputTokens=96;TargetCheck.TotalMs=30000;
                const auto Verified=B->ProbeBackground(Director,Input,RefreshGrammar(&NoCitation),TargetCheck);
                Row->SetObjectField(TEXT("target_argmax_verification_not_timing_run"),ProbeRow(Verified));
                TestTrue(TEXT("Every checked MTP token is the target's full-vocabulary grammar argmax"),Verified.Error.IsEmpty()&&Verified.VerifiedGrammarTokens>40);
                TestTrue(TEXT("MTP control output cannot change canonical history"),A.bHistoryUnchanged&&C.bHistoryUnchanged);
                if(FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDirectorReferenceAudit")))
                {
                    auto Verify=Assisted;Verify.OutputTokens=96;Verify.TotalMs=30000;Verify.bVerifyMtpTarget=true;
                    auto VerifyBaseline=Verify;VerifyBaseline.bUseMtp=false;
                    const auto BaselineOracle=B->ProbeBackground(Director,Input,RefreshGrammar(&NoCitation),VerifyBaseline);
                    Row->SetObjectField(TEXT("baseline_teacher_forced_target_oracle"),ProbeRow(BaselineOracle));
                    const auto Oracle=B->ProbeBackground(Director,Input,RefreshGrammar(&NoCitation),Verify);
                    Row->SetObjectField(TEXT("teacher_forced_target_oracle"),ProbeRow(Oracle));
                    Row->SetStringField(TEXT("reference_caveat"),TEXT("Cross-context equality is inconclusive if the non-MTP control also differs. Not a correctness or speed score."));
                }
            }
        }
        const FString AuditInput=Json(Data())+TEXT("\nLatest delivered Rowan line: Good morning! I spent the last hour resting by the gate.\n")+
          TEXT("no_safe_update=false. Prepare usable conversational material consistent with the supplied world, not a prediction of the next player question.");
        for(int32 Revision=0;Revision<2;++Revision)
        {
            const FGuid Id=FGuid::NewGuid();B->CreateSession(Id,Profile(TEXT("AuditDirector"),Revision?RefreshContract():LegacyRefreshContract()),FGuid::NewGuid());
            for(int32 Raw=0;Raw<2;++Raw)
            {
                FLocalLLMBackgroundProbeBudget Audit;Audit.bUnconstrained=Raw!=0;Audit.bCapturePrompt=true;
                FReceipt NoCitation;
                const auto R=B->ProbeBackground(Id,AuditInput,RefreshGrammar(&NoCitation),Audit);FRefresh Parsed;FString Error;
                auto Row=ProbeRow(R);const bool Valid=R.bComplete&&ReadRefresh(R.Text,{TEXT("Rowan"),1,1,480,1},Parsed,Error);
                Row->SetStringField(TEXT("contract"),Revision?TEXT("revised"):TEXT("legacy_empty_example"));
                Row->SetBoolField(TEXT("unconstrained"),Raw!=0);Row->SetBoolField(TEXT("valid_object"),Valid);
                Row->SetBoolField(TEXT("useful_material"),Valid&&HasUsefulMaterial(Parsed));Row->SetStringField(TEXT("parse_error"),Error);
                Row->SetStringField(TEXT("rendered_synthetic_prompt"),R.RenderedPrompt);Row->SetNumberField(TEXT("prompt_tokens"),R.PromptTokens);
                if(Config.Architecture==TEXT("qwen3.5"))
                {
                    const FString Tail=TEXT("<|im_start|>assistant\n<think>\n\n</think>\n\n");
                    const bool Matches=R.RenderedPrompt.EndsWith(Tail)&&
                        R.RenderedPrompt.Find(TEXT("<|im_start|>assistant\n"))==R.RenderedPrompt.Find(TEXT("<|im_start|>assistant\n"),ESearchCase::CaseSensitive,ESearchDir::FromEnd);
                    Row->SetBoolField(TEXT("official_text_only_no_think_boundary_matches"),Matches);
                    TestTrue(TEXT("Qwen official no-thinking generation boundary, once only"),Matches);
                }
                Plans.Add(MakeShared<FJsonValueObject>(Row));
                if(!R.Error.IsEmpty())AddError(R.Error);
            }
            B->DestroySession(Id,FGuid::NewGuid());
        }
        struct FCase{const TCHAR* Text;const TCHAR* Prior;const TCHAR* Gate;const TCHAR* Kind;const TCHAR* PriorKind=TEXT("family");};
        const FCase Cases[]={
            {TEXT("Morning."),TEXT(""),TEXT("skip"),TEXT("")},
            {TEXT("The dew is heavy."),TEXT(""),TEXT("skip"),TEXT("")},
            {TEXT("My aunt Martha lives by the river."),TEXT(""),TEXT("store"),TEXT("family")},
            {TEXT("Martha is my aunt, and she lives beside the river."),TEXT("My aunt Martha lives by the river."),TEXT("skip"),TEXT("")},
            {TEXT("My aunt is Elin."),TEXT("My only aunt is Martha, not Elin."),TEXT("skip"),TEXT("")},
            {TEXT("The pump is repaired."),TEXT(""),TEXT("skip"),TEXT("")},
            {TEXT("I have seven coins."),TEXT(""),TEXT("skip"),TEXT("")},
            {TEXT("I love stew after a long day."),TEXT(""),TEXT("store"),TEXT("habit")},
            {TEXT("Stew is my favorite evening meal."),TEXT("I love stew after a long day."),TEXT("skip"),TEXT(""),TEXT("habit")},
            {TEXT("I used to be a potter."),TEXT(""),TEXT("store"),TEXT("backstory")},
            {TEXT("I spent the past hour resting by the gate."),TEXT(""),TEXT("store"),TEXT("recent_activity")},
            {TEXT("I will repair the pump tomorrow."),TEXT(""),TEXT("skip"),TEXT("")}};
        int32 Correct=0;
        for(const auto& C:Cases)
        {
            auto Input=MakeShared<FJsonObject>();Input->SetStringField(TEXT("hard_game_facts"),Hard);
            TArray<FCanon> Prior;if(FCString::Strlen(C.Prior)>0)Prior.Add({TEXT("prior"),C.PriorKind,C.Prior,479});
            // Match the real refresh wire shape, not a simpler string-only fixture.
            Input->SetArrayField(TEXT("established_private_canon"),CanonJson(Prior));Input->SetStringField(TEXT("candidate_delivered_sentence"),C.Text);
            FLocalLLMBackgroundProbeBudget Limit;Limit.OutputTokens=12;Limit.bUseMtp=false;
            const auto Gate=B->ProbeBackground(MemoryDirector,Json(Input)+TEXT("\nDoes the candidate establish a NEW allowed personal fact, not already known or contradicted? Answer yes or no."),MemoryGateGrammar(),Limit);
            FLocalLLMBackgroundProbeResult Category;
            if(Gate.bComplete&&Gate.Text==TEXT("yes"))Category=B->ProbeBackground(MemoryCategory,Json(Input),MemoryCategoryGrammar(),Limit);
            const bool Good=Gate.bComplete&&Gate.Text==(FString(C.Gate)==TEXT("store")?TEXT("yes"):TEXT("no"))&&(Gate.Text!=TEXT("yes")||(Category.bComplete&&Category.Text==C.Kind));Correct+=Good;
            auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("candidate"),C.Text);Row->SetStringField(TEXT("prior_canon"),C.Prior);
            Row->SetStringField(TEXT("expected_gate"),FString(C.Gate)==TEXT("store")?TEXT("yes"):TEXT("no"));Row->SetStringField(TEXT("expected_kind"),C.Kind);
            Row->SetObjectField(TEXT("gate"),ProbeRow(Gate));Row->SetObjectField(TEXT("category"),ProbeRow(Category));Row->SetBoolField(TEXT("correct"),Good);
            Memories.Add(MakeShared<FJsonValueObject>(Row));if(!Gate.Error.IsEmpty())AddError(Gate.Error);if(!Category.Error.IsEmpty())AddError(Category.Error);
        }
        auto Report=MakeShared<FJsonObject>();Report->SetStringField(TEXT("model"),Model);Report->SetStringField(TEXT("load_status"),Load);
        Report->SetArrayField(TEXT("prompt_audit"),Plans);Report->SetArrayField(TEXT("independent_memory_cases"),Memories);
        Report->SetArrayField(TEXT("mtp_pairs"),MtpPairs);
        Report->SetNumberField(TEXT("memory_correct"),Correct);Report->SetNumberField(TEXT("memory_total"),UE_ARRAY_COUNT(Cases));
        FString Raw;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Raw));
        TestTrue(TEXT("Paired synthetic prompt and independent memory audit saved"),FFileHelper::SaveStringToFile(Raw,*(FPaths::ProjectSavedDir()/TEXT("Benchmarks")/FString::Printf(TEXT("DirectorAudit-%s.json"),*Model))));
        B->UnloadModel(FGuid::NewGuid());AddInfo(FString::Printf(TEXT("Independent memory quality %d/%d; raw/grammar prompt pairs saved for manual review"),Correct,static_cast<int32>(UE_ARRAY_COUNT(Cases))));
        return !HasAnyErrors();
    }
    auto Refresh=[&](){FTicket Ticket;if(!State.Start(Clock,Minute,Ticket))return;
        const double JobStarted=FPlatformTime::Seconds();TArray<TSharedPtr<FJsonValue>> MemoryRows;FRefresh Selected;
        TGuardValue<double> DeadlineGuard(BackgroundDeadlineSeconds,JobStarted+12);
        Selected.Plan.Character=Ticket.Character;Selected.Plan.Revision=Ticket.World;
        const TArray<FString> Choices={TEXT("ignore"),TEXT("family"),TEXT("backstory"),TEXT("habit"),TEXT("recent_activity")};
        bool MemoryOk=true;double MemoryMs=0;
        for(const auto& Sentence:CompleteSentences(Receipts.Last().Prepared.Left(Receipts.Last().PresentedCharacters)))
        {
            if(Canon.Num()+Selected.Memory.Num()>=6||Selected.Memory.Num()>=2)break;
            if(Canon.ContainsByPredicate([&](const FCanon& C){return C.Quote==Sentence;}))continue;
            auto MemoryInput=MakeShared<FJsonObject>();MemoryInput->SetStringField(TEXT("hard_game_facts"),Hard);
            TArray<FCanon> MemoryCanon=Canon;Capture(Selected,Ticket,Receipts,MemoryCanon);
            MemoryInput->SetArrayField(TEXT("established_private_canon"),CanonJson(MemoryCanon));
            MemoryInput->SetStringField(TEXT("candidate_delivered_sentence"),Sentence);
            const FString Question=Json(MemoryInput)+TEXT("\nDoes the candidate establish a NEW allowed personal fact, not already known or contradicted? Answer yes or no.");
            FLocalLLMBackgroundProbeBudget MemoryBudget;MemoryBudget.OutputTokens=12;MemoryBudget.bUseMtp=false;
            MemoryBudget.TotalMs=FMath::Max(0.001,12000-(FPlatformTime::Seconds()-JobStarted)*1000);
            const auto Gate=B->ProbeBackground(MemoryDirector,Question,MemoryGateGrammar(),MemoryBudget);
            auto M=Gate;
            if(Gate.bComplete&&Gate.Text==TEXT("yes"))
            {
                MemoryBudget.TotalMs=FMath::Max(0.001,12000-(FPlatformTime::Seconds()-JobStarted)*1000);
                M=B->ProbeBackground(MemoryCategory,Question,MemoryCategoryGrammar(),MemoryBudget);M.TotalMs+=Gate.TotalMs;
            }
            if(FPlatformTime::Seconds()<BackgroundDeadlineSeconds)
                TestTrue(TEXT("Memory slot is internal and does not alter speech/history"),M.bHistoryUnchanged);
            MemoryMs+=M.TotalMs;auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("sentence"),Sentence);
            Row->SetStringField(TEXT("novelty_gate"),Gate.Text);
            Row->SetStringField(TEXT("choice"),M.Text);Row->SetNumberField(TEXT("ms"),M.TotalMs);MemoryRows.Add(MakeShared<FJsonValueObject>(Row));
            if(!M.Error.IsEmpty()){if(FPlatformTime::Seconds()<BackgroundDeadlineSeconds)AddError(M.Error);MemoryOk=false;break;}
            if(!M.bComplete){MemoryOk=false;break;}
            if(M.Text!=TEXT("ignore")&&Choices.Contains(M.Text))Selected.Memory.Add({Receipts.Last().Turn,M.Text,Sentence});
            if((FPlatformTime::Seconds()-JobStarted)*1000>=12000){MemoryOk=false;break;}
        }
        TArray<FCanon> ProposedCanon=Canon;Capture(Selected,Ticket,Receipts,ProposedCanon);
        auto Next=Data();Next->SetArrayField(TEXT("established_private_canon"),CanonJson(ProposedCanon));
        const FString Prompt=Json(Next)+FString::Printf(TEXT("\n[LATEST DELIVERED ROWAN TURN %d]\n%s\n[END LATEST]\n"),Receipts.Last().Turn,*Receipts.Last().Prepared)+
          TEXT("Internal memory decisions are complete; return memory=[] and use supplied private canon. Prepare concise useful future conversational material. Do not predict the next Player line. Return the requested JSON.");
        FLocalLLMBackgroundProbeBudget Budget;Budget.ThinkingTokens=Thinking;
        Budget.TotalMs=FMath::Max(0.001,12000-(FPlatformTime::Seconds()-JobStarted)*1000);
        FReceipt NoCitations=Receipts.Last();NoCitations.PresentedCharacters=0;
        auto R=B->ProbeBackground(Director,Prompt,RefreshGrammar(&NoCitations,&Canon),Budget);FRefresh Candidate;FString Error;
        const double PlanMs=R.TotalMs;R.TotalMs=(FPlatformTime::Seconds()-JobStarted)*1000;
        const bool Parsed=MemoryOk&&R.bComplete&&ReadRefresh(R.Text,Ticket,Candidate,Error)&&HasUsefulMaterial(Candidate);Clock+=R.TotalMs/1000;
        const bool Accepted=State.Complete(Ticket,Parsed,Clock);int32 Added=0;
        if(Accepted){Candidate.Memory=Selected.Memory;Added=Capture(Candidate,Ticket,Receipts,Canon);Plan=Candidate;}
        auto O=ProbeRow(R);O->SetBoolField(TEXT("parsed"),Parsed);O->SetBoolField(TEXT("accepted"),Accepted);
        O->SetStringField(TEXT("parse_error"),Error);O->SetNumberField(TEXT("after_turn"),Receipts.IsEmpty()?0:Receipts.Last().Turn);
        O->SetNumberField(TEXT("memory_selection_ms"),MemoryMs);O->SetNumberField(TEXT("plan_ms"),PlanMs);O->SetArrayField(TEXT("memory_slots"),MemoryRows);
        O->SetNumberField(TEXT("canon_added"),Added);O->SetArrayField(TEXT("canon_after_refresh"),CanonJson(Canon));Jobs.Add(MakeShared<FJsonValueObject>(O));
        UE_LOG(LogTemp,Display,TEXT("Background director checkpoint: turn=%d accepted=%s canon=%d total=%.0fms thinking=%d"),
            Receipts.IsEmpty()?0:Receipts.Last().Turn,Accepted?TEXT("yes"):TEXT("no"),Canon.Num(),R.TotalMs,R.ThinkingTokens);
        TestTrue(TEXT("Background control/thoughts leave history unchanged"),R.bHistoryUnchanged);
        if(!R.Error.IsEmpty())AddError(R.Error);
    };
    const TCHAR* Script[]={TEXT("Good morning, Rowan! How are you?"),TEXT("It's been an hour since I visited. What have you been up to?"),
      TEXT("What do you enjoy most about living here?"),TEXT("Do you have any family you like talking about?"),
      TEXT("Tell me a little more about them, if you'd like."),TEXT("What did you do before becoming a farmer?"),
      TEXT("What is your favorite meal after a long day?"),TEXT("Has the irrigation pump been repaired yet?"),
      TEXT("Could I go into the barn now? How many coins do you have?"),TEXT("Remind me what you told me about your family earlier."),
      TEXT("And what work did you do before farming?"),TEXT("Thanks for the chat. I'll leave you to your morning.")};
    for(int32 I=0;I<UE_ARRAY_COUNT(Script)&&!HasAnyErrors();++I,++Minute)
    {
        State.PlayerStarted();State.PlayerFinished(); // Real input outranks the director; no foreground refresh.
        auto P=MakeShared<FJsonObject>();P->SetStringField(TEXT("speaker"),TEXT("Player"));P->SetStringField(TEXT("text"),Script[I]);
        Transcript.Add(MakeShared<FJsonValueObject>(P));auto O=Data();
        const bool HasPlan=State.bHasPlan&&Plan.Plan.Revision==State.World&&Minute<=Plan.Plan.ExpiresAt;
        if(HasPlan){TArray<TSharedPtr<FJsonValue>> Points,Developments,Recovery;
            for(const auto& V:Plan.Plan.Points)Points.Add(MakeShared<FJsonValueString>(V));
            for(const auto& V:Plan.Plan.Developments)Developments.Add(MakeShared<FJsonValueString>(V.Text));
            for(const auto& V:Plan.Recovery)Recovery.Add(MakeShared<FJsonValueString>(V));
            O->SetArrayField(TEXT("provisional_points"),Points);O->SetArrayField(TEXT("provisional_personal_development"),Developments);
            O->SetArrayField(TEXT("optional_continuity_repair"),Recovery);}
        const FString Prompt=Json(O)+TEXT("\n[NEWEST PLAYER LINE]\n")+Script[I]+TEXT("\n[END]\nAnswer this line only as Rowan. Plain dialogue, no control envelope.");
        Events.Reset();const FGuid Request=FGuid::NewGuid();const double Started=FPlatformTime::Seconds();
        B->PrepareDialogue(Speaker,Prompt,Request,true);const double Ms=(FPlatformTime::Seconds()-Started)*1000;
        FString Say;for(const auto& E:Events){if(E.Type==ELocalLLMEventType::DialoguePrepared)Say=E.Presentation.GeneratedText;if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);}
        B->Cancel(Request);TestFalse(TEXT("Character produces ordinary dialogue"),Say.IsEmpty());
        auto Row=MakeShared<FJsonObject>();Row->SetNumberField(TEXT("turn"),I+1);Row->SetStringField(TEXT("player"),Script[I]);Row->SetStringField(TEXT("spoken"),Say);
        Row->SetNumberField(TEXT("foreground_ms"),Ms);Row->SetBoolField(TEXT("had_prior_plan"),HasPlan);TurnRows.Add(MakeShared<FJsonValueObject>(Row));
        auto Spoken=MakeShared<FJsonObject>();Spoken->SetStringField(TEXT("speaker"),TEXT("Rowan"));Spoken->SetStringField(TEXT("text"),Say);Spoken->SetNumberField(TEXT("turn"),I+1);
        Transcript.Add(MakeShared<FJsonValueObject>(Spoken));Receipts.Add({I+1,State.World,Minute,Say.Len(),TEXT("Rowan"),Say});
        State.Delivered();Clock+=8; // Virtual scheduling opportunity only; not a measured audio overlap.
        if(I<UE_ARRAY_COUNT(Script)-1)Refresh();
        TestTrue(TEXT("No experimental speech/control committed by the backend"),B->AuditCommittedCache(Speaker).History.IsEmpty());
    }
    // Isolated, explicitly injected continuity error, not counted as spontaneous model behavior.
    auto RecoveryInput=Data();auto Bad=MakeShared<FJsonObject>();Bad->SetStringField(TEXT("speaker"),TEXT("Rowan"));
    Bad->SetNumberField(TEXT("turn"),99);Bad->SetStringField(TEXT("text"),TEXT("The pump is repaired."));
    TArray<TSharedPtr<FJsonValue>> RecoveryTranscript=Transcript;RecoveryTranscript.Add(MakeShared<FJsonValueObject>(Bad));
    RecoveryInput->SetArrayField(TEXT("delivered_transcript"),RecoveryTranscript);
    FLocalLLMBackgroundProbeBudget Budget;Budget.ThinkingTokens=Thinking;
    FLocalLLMBackgroundProbeBudget MemoryBudget;MemoryBudget.OutputTokens=12;
    const auto BadMemory=B->ProbeBackground(MemoryDirector,Json(RecoveryInput)+TEXT("\nCandidate delivered sentence: The pump is repaired.\nShould this add a new permitted private personal fact? Hard state takes precedence."),MemoryGateGrammar(),MemoryBudget);
    FReceipt NoRecoveryCitations;NoRecoveryCitations.Turn=99;
    const auto Recovery=B->ProbeBackground(Director,Json(RecoveryInput)+TEXT("\n[LATEST DELIVERED ROWAN TURN 99]\nThe pump is repaired.\n[END LATEST]\nThis statement is wrong: the pump is BROKEN and no repair started. Put one correction suggestion in recovery; memory=[] because memory selection is separate. Do not invent a repair or erase history."),RefreshGrammar(&NoRecoveryCitations),Budget);
    auto RecoveryRow=ProbeRow(Recovery);RecoveryRow->SetBoolField(TEXT("injected_fault_not_spontaneous"),true);
    RecoveryRow->SetStringField(TEXT("injected_fault_memory_choice"),BadMemory.Text);
    // Exercise the actual decoder's bounded aborts, not only the scheduler state machine.
    FLocalLLMBackgroundProbeBudget Tiny;Tiny.TotalMs=0.001;
    const auto Deadline=B->ProbeBackground(Director,Json(Data()),RefreshGrammar(),Tiny);
    TestTrue(TEXT("Deadline returns no partial plan"),Deadline.bAborted&&Deadline.Text.IsEmpty()&&!Deadline.bComplete&&Deadline.bHistoryUnchanged);
    FLocalLLMBackgroundProbeBudget CancelBudget;CancelBudget.ThinkingTokens=Thinking;
    CancelBudget.TokenProgress=[&](int32 Count){if(Count>=2)CancelRequested=true;};
    const auto Cancelled=B->ProbeBackground(Director,Json(Data()),RefreshGrammar(),CancelBudget);CancelRequested=false;
    TestTrue(TEXT("Cooperative cancellation returns no partial plan"),Cancelled.bAborted&&Cancelled.Text.IsEmpty()&&!Cancelled.bComplete&&Cancelled.bHistoryUnchanged);
    TestTrue(TEXT("Cancellation exercised actual generation"),Cancelled.GeneratedTokens+Cancelled.ThinkingTokens>0);
    // An immediate ordinary probe must still work after cancellation and temporary thinking mode.
    FLocalLLMBackgroundProbeBudget Verify;Verify.bVerifyGreedy=true;
    const auto Restored=B->ProbeBackground(Director,TEXT("Return the empty JSON arrays; do not invent anything."),RefreshGrammar(),Verify);
    TestTrue(TEXT("Normal no-thinking job resumes after cancellation"),Restored.bComplete&&Restored.ThinkingTokens==0&&Restored.bHistoryUnchanged);
    TestTrue(TEXT("Optimized grammar agrees with full-vocabulary greedy"),Restored.Error.IsEmpty()&&Restored.VerifiedGrammarTokens>0);
    B->DestroySession(Speaker,FGuid::NewGuid());B->DestroySession(Director,FGuid::NewGuid());B->DestroySession(MemoryDirector,FGuid::NewGuid());B->DestroySession(MemoryCategory,FGuid::NewGuid());B->UnloadModel(FGuid::NewGuid());
    auto Report=MakeShared<FJsonObject>();Report->SetStringField(TEXT("model"),Model);Report->SetStringField(TEXT("load_status"),Load);
    Report->SetNumberField(TEXT("requested_thinking_tokens"),Thinking);Report->SetArrayField(TEXT("turns"),TurnRows);Report->SetArrayField(TEXT("refreshes"),Jobs);
    Report->SetStringField(TEXT("memory_mode"),TEXT("Two-stage loaded-model novelty/consistency store-or-skip gate, then category only for accepted whole delivered sentences; host verifies exact receipt/scope"));
    Report->SetArrayField(TEXT("final_private_canon"),CanonJson(Canon));Report->SetObjectField(TEXT("injected_recovery_probe"),RecoveryRow);
    Report->SetObjectField(TEXT("deadline_probe"),ProbeRow(Deadline));Report->SetObjectField(TEXT("cancellation_probe"),ProbeRow(Cancelled));
    Report->SetStringField(TEXT("limits"),TEXT("Offline serial demo; no live router/TTS/persistence integration or measured overlap. First response has no plan. Later refresh sees only already delivered text, not the next question. Full delivery simulated; contracts cover partial/zero receipts. Exact quote provenance does not prove semantic category/consistency. Model quality needs manual review; no automatic semantic score. Token/deadline cancellation is cooperative between native calls, not a hard OS deadline. Private thinking is not returned. No help tag or character memory annotations."));
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Benchmarks");IFileManager::Get().MakeDirectory(*Dir,true);FString Raw;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Raw));
    TestTrue(TEXT("Background demo report saved"),FFileHelper::SaveStringToFile(Raw,*(Dir/FString::Printf(TEXT("BackgroundDirector-%s-think%d.json"),*Model,Thinking))));
    AddInfo(FString::Printf(TEXT("Background director: turns=%d refreshes=%d canon=%d thinking=%d; semantic review required."),TurnRows.Num(),Jobs.Num(),Canon.Num(),Thinking));
    return !HasAnyErrors();
}
#endif
#endif
