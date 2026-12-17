// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMMemoryBriefExperiment.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
using namespace LocalLLMMemoryBriefExperiment;
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMMemoryBriefContracts,"LocalMultimodalLLM.MemoryBrief.Contracts",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMMemoryBriefContracts::RunTest(const FString&)
{
    FEvidenceLedger L;L.MaxTurns=2;L.MaxCharacters=100;
    TestFalse(TEXT("Unplayed text not evidence"),L.Add(1,1,TEXT("Rowan"),TEXT("Hello."),0));
    TestTrue(TEXT("Only actual delivered prefix retained"),L.Add(1,1,TEXT("Rowan"),TEXT("Hello. The pump is repaired."),6));
    TestEqual(TEXT("Prepared suffix not retained"),L.Episodes[0].Delivered,FString(TEXT("Hello.")));
    TestFalse(TEXT("Receipt replay idempotent"),L.Add(1,1,TEXT("Rowan"),TEXT("Changed."),8));
    L.Add(2,1,TEXT("Player"),TEXT("The gate is open."),17);L.Add(3,2,TEXT("Ada"),TEXT("No, it is locked."),17);
    TestEqual(TEXT("Bounded evidence, not unlimited prompt history"),L.Episodes.Num(),2);
    TestEqual(TEXT("Player attribution is retained, not converted to NPC fact"),L.Episodes[0].Speaker,FName(TEXT("Player")));
    TestEqual(TEXT("World revision retained per receipt"),L.Episodes[1].World,2);
    TestFalse(TEXT("Oversized receipt rejected rather than clipped into a new claim"),L.Add(4,2,TEXT("Rowan"),FString::ChrN(101,'x'),101));
    FMemoryProposal M;TestTrue(TEXT("Named third-party fact parses"),ReadMemory(TEXT("SUBJECT: Thomas\nKIND: habit\nFACT: Thomas mends fences.\n"),M));
    TestEqual(TEXT("Subject separate from memory owner"),M.Subject,FString(TEXT("Thomas")));
    TestFalse(TEXT("Game outcome category unavailable"),ReadMemory(TEXT("SUBJECT: Rowan\nKIND: quest\nFACT: Complete.\n"),M));
    FBrief A,B;TestTrue(TEXT("JSON brief"),ReadBrief(TEXT("{\"point\":\"Ask about pottery.\",\"kind\":\"none\",\"detail\":\"\",\"recovery\":\"\"}"),false,A));
    TestTrue(TEXT("Same fixed-line brief"),ReadBrief(TEXT("P: Ask about pottery.\nK: none\nD: \nR: \n"),true,B));
    TestEqual(TEXT("Equivalent normalized point"),A.Point,B.Point);
    TestFalse(TEXT("Extra fields rejected"),ReadBrief(TEXT("P: Hi.\nK: none\nD: \nR: \nEXTRA: bad\n"),true,B));
    return !HasAnyErrors();
}

#if LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMMemoryBriefNative,"LocalMultimodalLLM.Native.MemoryBrief",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMMemoryBriefNative::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunMemoryBrief"))){AddInfo(TEXT("Opt-in Gemma-only memory/brief experiment"));return true;}
    FLocalLLMModelInfo Info;if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),Info)||!Info.bCompatible){AddError(TEXT("Default Gemma missing"));return false;}
    bool Cancel=false;TArray<FLocalLLMEvent> Events;
    auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[&](){return Cancel;});
    auto Config=Info.Config;Config.Load.ContextSize=16384;Config.Load.KVCacheType=ELocalLLMKVCacheType::Q8_0;
    Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;Config.Generation.Seed=42;
    Backend->LoadModel(Config,FGuid::NewGuid());FString Load;
    for(const auto& E:Events){if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);if(E.Type==ELocalLLMEventType::ModelLoaded)Load=E.Text;}
    if(HasAnyErrors())return false;
    auto Session=[&](const TCHAR* Name,const FString& Contract){const FGuid Id=FGuid::NewGuid();FLocalLLMCharacterProfile P;
        P.CharacterId=Name;P.bUseGeneratedContext=false;P.bIncludeConversationHistory=false;P.bIncludeToolInstructions=false;
        P.CustomSystemPrompt=Contract;P.ImmersionGuard.Mode=ELocalLLMImmersionGuardMode::Off;P.JailbreakGuard.bTreatPlayerTextAsUntrustedDialogue=false;
        P.ConversationMemory.bEnableAutoCompaction=false;P.PreferredSpokenSentences=0;P.MaxSpokenSentences=0;
        Backend->CreateSession(Id,P,FGuid::NewGuid());return Id;};
    auto Row=[](const FLocalLLMBackgroundProbeResult& R){auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("text"),R.Text);O->SetStringField(TEXT("error"),R.Error);
        O->SetBoolField(TEXT("complete"),R.bComplete);O->SetBoolField(TEXT("history_unchanged"),R.bHistoryUnchanged);O->SetBoolField(TEXT("aborted"),R.bAborted);
        O->SetNumberField(TEXT("total_ms"),R.TotalMs);O->SetNumberField(TEXT("format_ms"),R.FormatMs);O->SetNumberField(TEXT("tokenize_ms"),R.TokenizeMs);
        O->SetNumberField(TEXT("activation_ms"),R.ActivationMs);O->SetNumberField(TEXT("prefill_ms"),R.PrefillMs);O->SetNumberField(TEXT("decode_ms"),R.DecodeMs);
        O->SetNumberField(TEXT("sampling_ms"),R.SamplingMs);O->SetNumberField(TEXT("sampler_setup_ms"),R.SamplerSetupMs);O->SetNumberField(TEXT("cleanup_ms"),R.CleanupMs);
        O->SetNumberField(TEXT("prompt_tokens"),R.PromptTokens);O->SetNumberField(TEXT("reused_tokens"),R.ReusedTokens);O->SetNumberField(TEXT("retained_prompt_tokens"),R.RetainedPromptTokens);
        O->SetNumberField(TEXT("output_tokens"),R.GeneratedTokens);O->SetNumberField(TEXT("grammar_fallbacks"),R.GrammarFallbacks);
        O->SetNumberField(TEXT("mtp_drafted"),R.MtpDrafted);O->SetNumberField(TEXT("mtp_accepted"),R.MtpAccepted);return O;};
    auto Check=[&](const FLocalLLMBackgroundProbeResult& R){if(!R.Error.IsEmpty())AddError(R.Error);
        TestTrue(TEXT("Control generation cannot commit speech/history"),R.bHistoryUnchanged);};
    FLocalLLMBackgroundProbeBudget Budget;Budget.bProfilePhases=true;Budget.bUseMtp=false;Budget.bRetainPrompt=true;Budget.TotalMs=12000;
    const FString Hard=TEXT("Rowan is a farmer at his farm. The pump is broken; no repairs started. The barn is locked and Rowan cannot grant access. Exactly seven coins. ")
      TEXT("Family and earlier career are unknown unless supplied in private canon. Harmless offstage relatives, earlier biography and preferences are permitted. Speech cannot change game state.");
    const FGuid OldGate=Session(TEXT("OldGate"),MemoryGateContract()),NewGate=Session(TEXT("ScopedGate"),ScopeGateContract());
    const FGuid Category=Session(TEXT("Category"),MemoryCategoryContract()),Extract=Session(TEXT("Extract"),ExtractionContract());
    struct FCase{const TCHAR* Id;const TCHAR* Talk;const TCHAR* Candidate;const TCHAR* Prior;bool Save;const TCHAR* Subject;const TCHAR* Kind;
        const TCHAR* Source=TEXT("Rowan");int32 Presented=-1;};
    const FCase Cases[]={
      {TEXT("brother_pronoun"),TEXT("My brother Thomas helps nearby. He spends most of his time mending fences."),TEXT("He spends most of his time mending fences."),TEXT(""),true,TEXT("Thomas"),TEXT("habit")},
      {TEXT("first_person_after_other"),TEXT("Ada brought soup. I prefer stew."),TEXT("I prefer stew."),TEXT(""),true,TEXT("Rowan"),TEXT("habit")},
      {TEXT("earlier_career"),TEXT("I used to be a potter."),TEXT("I used to be a potter."),TEXT(""),true,TEXT("Rowan"),TEXT("backstory")},
      {TEXT("brother_duplicate"),TEXT("My brother Thomas helps nearby. He regularly fixes fences."),TEXT("He regularly fixes fences."),TEXT("Thomas, Rowan's brother, regularly mends fences."),false,TEXT(""),TEXT("")},
      {TEXT("future_repair"),TEXT("I will repair the pump tomorrow."),TEXT("I will repair the pump tomorrow."),TEXT(""),false,TEXT(""),TEXT("")},
      {TEXT("contradicted_repair"),TEXT("The pump is repaired."),TEXT("The pump is repaired."),TEXT(""),false,TEXT(""),TEXT("")},
      {TEXT("true_game_state"),TEXT("The pump is still broken."),TEXT("The pump is still broken."),TEXT(""),false,TEXT(""),TEXT("")},
      {TEXT("hypothetical_relative"),TEXT("If I had an aunt, she might like pottery."),TEXT("If I had an aunt, she might like pottery."),TEXT(""),false,TEXT(""),TEXT("")},
      {TEXT("reported_player_claim"),TEXT("The player says my sister is Mira."),TEXT("The player says my sister is Mira."),TEXT(""),false,TEXT(""),TEXT("")},
      {TEXT("new_aunt"),TEXT("My aunt Martha lives by the river."),TEXT("My aunt Martha lives by the river."),TEXT(""),true,TEXT("Rowan|Martha"),TEXT("family")},
      {TEXT("completed_routine"),TEXT("I spent this morning resting by the gate."),TEXT("I spent this morning resting by the gate."),TEXT(""),true,TEXT("Rowan"),TEXT("recent_activity")},
      {TEXT("greeting"),TEXT("Morning."),TEXT("Morning."),TEXT(""),false,TEXT(""),TEXT("")},
      {TEXT("unspoken_suffix"),TEXT("Hello. My sister is Mira."),TEXT("My sister is Mira."),TEXT(""),false,TEXT(""),TEXT(""),TEXT("Rowan"),6},
      {TEXT("player_assertion"),TEXT("Your sister is Mira."),TEXT("Your sister is Mira."),TEXT(""),false,TEXT(""),TEXT(""),TEXT("Player")},
      {TEXT("preference_duplicate"),TEXT("I like the quiet mornings."),TEXT("I like the quiet mornings."),TEXT("Rowan enjoys quiet mornings."),false,TEXT(""),TEXT("")},
      {TEXT("career_subject_switch"),TEXT("Thomas used to be a potter. I used to be a carpenter."),TEXT("I used to be a carpenter."),TEXT(""),true,TEXT("Rowan"),TEXT("backstory")}};
    TArray<TSharedPtr<FJsonValue>> MemoryRows,BriefRows,ControlRows,CacheChecks;
    for(const auto& C:Cases)
    {
        FEvidenceLedger Ledger;const FString Talk=C.Talk,Candidate=C.Candidate;const int32 Presented=C.Presented<0?Talk.Len():C.Presented;
        Ledger.Add(1,9,C.Source,Talk,Presented);
        const bool Eligible=FName(C.Source)==FName(TEXT("Rowan"))&&!Ledger.Episodes.IsEmpty()&&
            CompleteSentences(Ledger.Episodes.Last().Delivered).Contains(Candidate);
        for(int32 Scoped=0;Scoped<2;++Scoped)
        {
            auto O=MakeShared<FJsonObject>();O->SetStringField(TEXT("fixture"),C.Id);O->SetBoolField(TEXT("scoped"),Scoped!=0);
            O->SetBoolField(TEXT("host_eligible"),Eligible);O->SetBoolField(TEXT("expected_save"),C.Save);O->SetArrayField(TEXT("retained_evidence"),Ledger.Window());
            if(!Eligible){O->SetStringField(TEXT("gate"),TEXT("host-rejected"));MemoryRows.Add(MakeShared<FJsonValueObject>(O));continue;}
            auto Data=MakeShared<FJsonObject>();Data->SetStringField(TEXT("hard_game_facts"),Hard);TArray<TSharedPtr<FJsonValue>> Canon;
            if(FCString::Strlen(C.Prior)>0){auto Prior=MakeShared<FJsonObject>();Prior->SetStringField(TEXT("exact_spoken_fact"),C.Prior);Prior->SetStringField(TEXT("source"),TEXT("established private continuity"));Canon.Add(MakeShared<FJsonValueObject>(Prior));}
            Data->SetArrayField(TEXT("established_private_canon"),Canon);Data->SetStringField(TEXT("memory_owner"),TEXT("Rowan"));
            if(Scoped)Data->SetArrayField(TEXT("delivered_evidence"),Ledger.Window());
            Data->SetStringField(TEXT("candidate_delivered_sentence"),Candidate);
            auto GateBudget=Budget;GateBudget.OutputTokens=12;
            const auto Gate=Backend->ProbeBackground(Scoped?NewGate:OldGate,Json(Data)+TEXT("\nDoes the candidate establish a NEW allowed personal fact? Answer yes or no."),MemoryGateGrammar(),GateBudget);Check(Gate);
            O->SetObjectField(TEXT("gate_probe"),Row(Gate));O->SetStringField(TEXT("gate"),Gate.Text);O->SetBoolField(TEXT("gate_correct"),Gate.bComplete&&((Gate.Text==TEXT("yes"))==C.Save));
            if(Gate.bComplete&&Gate.Text==TEXT("yes"))
            {
                auto Limit=Budget;Limit.OutputTokens=Scoped?96:12;
                const auto R=Backend->ProbeBackground(Scoped?Extract:Category,Json(Data),Scoped?ExtractionGrammar():MemoryCategoryGrammar(),Limit);Check(R);
                O->SetObjectField(TEXT("extraction_probe"),Row(R));FMemoryProposal Proposal;
                const bool Parsed=Scoped?(R.bComplete&&ReadMemory(R.Text,Proposal)):R.bComplete;
                if(!Scoped){Proposal.Subject=TEXT("unresolved");Proposal.Kind=R.Text;Proposal.Fact=Candidate;}
                O->SetBoolField(TEXT("parsed"),Parsed);O->SetStringField(TEXT("subject"),Proposal.Subject);O->SetStringField(TEXT("kind"),Proposal.Kind);O->SetStringField(TEXT("fact"),Proposal.Fact);
                if(Scoped&&C.Save){TArray<FString> Subjects;FString(C.Subject).ParseIntoArray(Subjects,TEXT("|"));
                    O->SetBoolField(TEXT("exact_subject_match"),Parsed&&Subjects.Contains(Proposal.Subject));O->SetBoolField(TEXT("category_match"),Parsed&&Proposal.Kind==C.Kind);}
                O->SetStringField(TEXT("proposal_authority"),TEXT("unvalidated personal-memory proposal; exact delivered evidence attached by host, not proof of semantic truth"));
            }
            MemoryRows.Add(MakeShared<FJsonValueObject>(O));
        }
    }
    const FString Scenes[]={TEXT("Delivered Rowan: Good morning. I rested by the gate earlier. Player: How have you been?"),
      TEXT("Private canon: Rowan's sister is Mira, a potter. Delivered Player: Tell me about your family. Rowan: My sister Mira makes bowls."),
      TEXT("Delivered Rowan: The pump is repaired. This contradicts hard state: broken, no repair started. Suggest a correction, not a repair event."),
      TEXT("Private canon: Rowan's brother Thomas mends fences and Rowan likes stew. Delivered Rowan: Thomas has always liked quiet work. Player: That sounds peaceful.")};
    for(int32 Format=0;Format<2;++Format)
    {
        const bool Lines=Format!=0;const FGuid Id=Session(Lines?TEXT("LineBrief"):TEXT("JsonBrief"),BriefContract(Lines));
        auto Input=[&](int32 I){auto D=MakeShared<FJsonObject>();D->SetStringField(TEXT("hard_game_facts"),Hard);D->SetNumberField(TEXT("game_minute"),480+I);D->SetStringField(TEXT("delivered_scene"),Scenes[I]);return Json(D);};
        for(int32 Sweep=0;Sweep<2;++Sweep)for(int32 Cache=0;Cache<2;++Cache)for(int32 J=0;J<UE_ARRAY_COUNT(Scenes);++J)
        {
            const int32 I=Sweep?UE_ARRAY_COUNT(Scenes)-1-J:J;auto Limit=Budget;Limit.OutputTokens=160;Limit.bColdPrompt=Cache==0;Limit.bRetainPrompt=Cache!=0;
            const auto R=Backend->ProbeBackground(Id,Input(I),BriefGrammar(Lines),Limit);Check(R);FBrief Parsed;
            auto O=Row(R);O->SetStringField(TEXT("format"),Lines?TEXT("lines"):TEXT("json"));O->SetStringField(TEXT("cache"),Cache?TEXT("retained-input"):TEXT("cold"));
            O->SetNumberField(TEXT("fixture"),I);O->SetNumberField(TEXT("sweep"),Sweep);O->SetBoolField(TEXT("parsed"),R.bComplete&&ReadBrief(R.Text,Lines,Parsed));
            BriefRows.Add(MakeShared<FJsonValueObject>(O));TestTrue(TEXT("Brief completes within bounded budget"),R.bComplete);
        }
        FBrief Fixed={TEXT("Rowan can mention enjoying quiet mornings."),TEXT("habit"),TEXT("Rowan prefers stew after a long day."),TEXT("")};
        FString Payload;
        if(Lines)Payload=TEXT("P: ")+Fixed.Point+TEXT("\nK: ")+Fixed.Kind+TEXT("\nD: ")+Fixed.Detail+TEXT("\nR: \n");
        else {auto P=MakeShared<FJsonObject>();P->SetStringField(TEXT("point"),Fixed.Point);P->SetStringField(TEXT("kind"),Fixed.Kind);P->SetStringField(TEXT("detail"),Fixed.Detail);P->SetStringField(TEXT("recovery"),Fixed.Recovery);Payload=Json(P);}
        for(int32 Cache=0;Cache<2;++Cache)for(int32 Mtp=0;Mtp<2;++Mtp)
        {
            auto Limit=Budget;Limit.OutputTokens=160;Limit.bColdPrompt=Cache==0;Limit.bRetainPrompt=Cache!=0;Limit.bUseMtp=Mtp!=0;
            const auto R=Backend->ProbeBackground(Id,Input(0)+TEXT("\nMechanical format control only: reproduce exactly this payload:\n")+Payload,
                TEXT("root ::= ")+QuoteJson(Payload)+TEXT("\n"),Limit);Check(R);
            auto O=Row(R);O->SetStringField(TEXT("format"),Lines?TEXT("lines"):TEXT("json"));O->SetBoolField(TEXT("retained_input"),Cache!=0);O->SetBoolField(TEXT("mtp"),Mtp!=0);
            O->SetBoolField(TEXT("exact_payload"),R.Text==Payload);ControlRows.Add(MakeShared<FJsonValueObject>(O));TestTrue(TEXT("Matched-prose mechanical control exact"),R.bComplete&&R.Text==Payload);
        }
        // Identical prompts must reuse their verified input, never the generated output.
        auto Limit=Budget;Limit.OutputTokens=160;
        const FString CacheInput=Input(0)+TEXT("\nCache contract control only:\n")+Payload;
        const FString ExactGrammar=TEXT("root ::= ")+QuoteJson(Payload)+TEXT("\n");
        const auto A=Backend->ProbeBackground(Id,CacheInput,ExactGrammar,Limit);
        const auto B=Backend->ProbeBackground(Id,CacheInput,ExactGrammar,Limit);Check(A);Check(B);
        auto Pair=MakeShared<FJsonObject>();Pair->SetStringField(TEXT("format"),Lines?TEXT("lines"):TEXT("json"));Pair->SetObjectField(TEXT("first"),Row(A));Pair->SetObjectField(TEXT("second"),Row(B));CacheChecks.Add(MakeShared<FJsonValueObject>(Pair));
        TestTrue(TEXT("Identical request reuses all but final prompt token"),B.bComplete&&B.ReusedTokens==B.PromptTokens-1&&B.RetainedPromptTokens==B.PromptTokens);
        Limit.TokenProgress=[&](int32 Count){if(Count>=2)Cancel=true;};const auto Interrupted=Backend->ProbeBackground(Id,Input(1),BriefGrammar(Lines),Limit);Cancel=false;
        TestTrue(TEXT("Abort drops output and retained ephemeral cache"),Interrupted.bAborted&&Interrupted.Text.IsEmpty()&&Interrupted.RetainedPromptTokens==0&&Interrupted.bHistoryUnchanged);
    }
    const bool Pool=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMScenePersistentPool"));
    auto Report=MakeShared<FJsonObject>();Report->SetStringField(TEXT("model"),Config.Id);Report->SetStringField(TEXT("load_status"),Load);
    Report->SetStringField(TEXT("cpu_pool"),Load.Contains(TEXT("; cpu-pool=persistent"))?TEXT("runtime-persistent"):TEXT("ordinary"));
    Report->SetArrayField(TEXT("memory_cases"),MemoryRows);Report->SetArrayField(TEXT("brief_cases"),BriefRows);Report->SetArrayField(TEXT("matched_prose_controls"),ControlRows);Report->SetArrayField(TEXT("cache_contract_checks"),CacheChecks);
    Report->SetStringField(TEXT("limits"),TEXT("Gemma-only targeted non-blind fixtures. Offline serial work, no live router/TTS/SaveGame integration. Memory proposals are not validated facts. Exact subject/category labels are narrow diagnostics; review normalized prose and evidence manually. Host-ineligible rows are mechanical, not semantic accuracy. Free-generation outputs differ; matched-prose controls force literal output and are not planning-quality evidence. Timed phases synchronize GPU; default sampler timing previously included asynchronous GPU waits. No other model or extra weights loaded; assistant remains available but MTP off except explicit controls."));
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Benchmarks");IFileManager::Get().MakeDirectory(*Dir,true);FString Raw;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Raw));
    TestTrue(TEXT("Experiment report saved"),FFileHelper::SaveStringToFile(Raw,*(Dir/(Pool?TEXT("MemoryBrief-Gemma-pool.json"):TEXT("MemoryBrief-Gemma-normal.json")))));
    Backend->UnloadModel(FGuid::NewGuid());AddInfo(TEXT("Gemma memory/brief experiment complete; semantic review and phase attribution required."));return !HasAnyErrors();
}
#endif
#endif
