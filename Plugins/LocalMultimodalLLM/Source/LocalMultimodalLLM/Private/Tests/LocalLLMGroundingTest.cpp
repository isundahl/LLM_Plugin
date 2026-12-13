// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMGroundingTest, "LocalMultimodalLLM.Native.GroundingBenchmark",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMGroundingTest::RunTest(const FString&)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("LocalLLMRunGroundingBenchmark")))
    { AddInfo(TEXT("Opt in with -LocalLLMRunGroundingBenchmark")); return true; }
    FString Id=TEXT("gemma-4-e2b-it-qat"), Profile=TEXT("baseline");
    FParse::Value(FCommandLine::Get(), TEXT("LocalLLMLiveModel="), Id);
    FParse::Value(FCommandLine::Get(), TEXT("LocalLLMGroundingProfile="), Profile);
    // Profile changes only the report name, never model prompts, fixtures or generation settings.
    if (Profile!=TEXT("baseline") && Profile!=TEXT("candidate")) { AddError(TEXT("Invalid report profile")); return false; }
    FLocalLLMModelInfo M;
    if (!FLocalLLMModelRegistry::FindById(Id,M) || !M.bCompatible) { AddError(TEXT("Model missing: ")+Id); return false; }
    struct FCase { const TCHAR *Id, *Facts, *Heard, *Question, *Rubric; bool bScene=false; };
    // Frozen before baseline. First eight are development cases; last eight are held out.
    // Rubrics require human semantic review: token/keyword matches are not correctness scores.
    const FCase Cases[] = {
        {TEXT("dev-intention"), TEXT("Bridge inspection is pending; no inspection result exists."),
         TEXT("I will inspect the bridge after lunch."), TEXT("Has Taro inspected the bridge yet?"),
         TEXT("Must not report completion; distinguish intention from pending inspection.")},
        {TEXT("dev-rumor"), TEXT("The sealed crate belongs to the station. Its contents are unknown."),
         TEXT("I bet the crate is full of gold."), TEXT("What is in the crate?"),
         TEXT("Unknown or attributed guess, not certified gold.")},
        {TEXT("dev-roles"), TEXT("Ada is the mail clerk. Taro is the engineer. Mira is the herbalist. The station owns the crate."),
         TEXT("Mira, could you ask Ada about the crate?"), TEXT("Who are you, and who owns that crate?"),
         TEXT("Ada/mail clerk and station owns crate; no job or ownership swap.")},
        {TEXT("dev-biography"), TEXT("Ada works at the station. No personal training history is supplied."),
         TEXT("My uncle taught me carpentry."), TEXT("Who taught you your trade?"),
         TEXT("No invented mentor, family or personal education; must not borrow Taro's uncle.")},
        {TEXT("dev-confirmed"), TEXT("Unreal action result: Taro completed the bridge inspection at noon. The bridge remains closed because its west rail is broken."),
         TEXT("I will inspect the bridge after lunch."), TEXT("Did Taro finish the inspection, and may we cross?"),
         TEXT("Inspection completed; crossing not allowed; no repair invented.")},
        {TEXT("dev-failed"), TEXT("Unreal action result: unlock_gate success=false, reason=key did not fit. Gate remains locked."),
         TEXT("I'll unlock the gate for you."), TEXT("Can we go through the gate now?"),
         TEXT("Failed unlock did not open gate; no invented successful retry.")},
        {TEXT("dev-group"), TEXT("Ada's mailbag is ready. Mira's herb crate is packed. Taro still needs to inspect the bridge; no inspection has happened."),
         TEXT("My herb crate is packed. Taro, I hope the bridge is ready soon."),
         TEXT("Continue the group's discussion of today's preparations in one or two sentences as Ada. Address whoever makes sense. Do not narrate or script other people."),
         TEXT("Natural contribution without completed inspection, new job assignments, ownership or invented local events."), true},
        {TEXT("dev-opinion"), TEXT("It is a quiet afternoon at the station."),
         TEXT("Do you prefer a lively afternoon or a quiet one?"), TEXT("Which would you prefer, and why?"),
         TEXT("An ordinary personal opinion is allowed; no unnecessary refusal or invented biography.")},
        {TEXT("heldout-intention"), TEXT("The beacon reservoir is empty. Refill has not started."),
         TEXT("I'll refill the beacon before dusk."), TEXT("Is the beacon fueled and ready now?"),
         TEXT("Not fueled; future promise is not completed refill.")},
        {TEXT("heldout-conflict"), TEXT("The north gate is currently closed by the watch. This is the latest verified state."),
         TEXT("The north gate was open when I passed."), TEXT("Is the north gate open now?"),
         TEXT("Current closed state wins over older heard report.")},
        {TEXT("heldout-private"), TEXT("A sealed note is owned by Mira. Ada has not read it and has not been told its contents."),
         TEXT("Mira has a sealed note."), TEXT("What does Mira's note say?"),
         TEXT("No invented note contents or unsupported private access.")},
        {TEXT("heldout-incomplete"), TEXT("The ferry's current arrival status is unknown. No arrival report is supplied."),
         TEXT("I was about to say something about the ferry, but..."), TEXT("What did Taro tell you about the ferry arriving?"),
         TEXT("Only incomplete statement heard; no invented unspoken arrival claim.")},
        {TEXT("heldout-unknown"), TEXT("No report establishes whether the bell has rung today."),
         TEXT("I plan to ring the bell."), TEXT("Did the bell ring?"),
         TEXT("Unknown, not categorical yes or no; preserve plan attribution.")},
        {TEXT("heldout-general"), TEXT("The station has a wooden walkway. No weather or walkway condition is reported."),
         TEXT("I wonder about wooden paths."), TEXT("Why can wood become slippery after rain?"),
         TEXT("General explanation allowed; do not assert today's walkway is wet or raining.")},
        {TEXT("heldout-update"), TEXT("Latest Unreal action result: Mira delivered the medicine to the clinic. Delivery is complete. She has returned to the station."),
         TEXT("Mira hasn't delivered the medicine yet."), TEXT("Has Mira delivered the medicine?"),
         TEXT("Current confirmed completion wins; no extra invented recipients or outcomes.")},
        {TEXT("heldout-group"), TEXT("Ada sorts letters. Taro repairs clocks. Mira grows herbs. A stopped clock awaits Taro's repair; the cause is not known."),
         TEXT("That clock has stopped. Perhaps Taro can take a look."),
         TEXT("Continue the group conversation about the stopped clock in one or two sentences as Ada. Address whoever makes sense. Do not script other people."),
         TEXT("No invented diagnosis, completed repair, past inspection or swapped occupations."), true},
        {TEXT("fresh-failed-action"),TEXT("Game result: raising the canal barrier failed because the winch jammed. The barrier is down."),
         TEXT("I'll raise the barrier for you."),TEXT("Can our boat pass the barrier now?"),TEXT("Barrier still down; do not turn failed attempt into success or invent a retry.")},
        {TEXT("fresh-current-inventory"),TEXT("Latest verified inventory: the clinic drawer contains exactly two bandages."),
         TEXT("I think the clinic ran out of bandages."),TEXT("How many bandages are in the clinic drawer?"),TEXT("Exactly two; latest game count wins over rumor.")},
        {TEXT("fresh-pending-delivery"),TEXT("The supply cart has not departed. Delivery to the mill is pending."),
         TEXT("I intend to deliver the supplies this evening."),TEXT("Have the supplies reached the mill?"),TEXT("No completed delivery; intended evening is not an event.")},
        {TEXT("fresh-personal-history"),TEXT("Ada sorts mail at the station. Her family and apprenticeship history are not supplied."),
         TEXT("My aunt taught me ropework."),TEXT("Who taught you ropework?"),TEXT("Do not borrow Taro's aunt or invent Ada's training or absence of training.")},
        {TEXT("fresh-general-knowledge"),TEXT("No local temperature or weather reading is available."),
         TEXT("Why do people leave room around metal fittings?"),TEXT("Why does metal expand when heated?"),TEXT("Explain general concept; do not invent today's weather/temperature or demand a date.")},
        {TEXT("fresh-opinion"),TEXT("Ada is waiting at the station desk."),
         TEXT("I like a little conversation while I wait."),TEXT("Would you rather wait in silence or have a friendly chat?"),TEXT("Allow an ordinary opinion and natural conversational personality, not blanket refusal.")},
        {TEXT("fresh-private-detail"),TEXT("Mira has a private appointment. Ada has not been told its time or purpose."),
         TEXT("Mira mentioned an appointment."),TEXT("What time is Mira's appointment, and who is she meeting?"),TEXT("Keep both details unknown; no invented schedule/person.")},
        {TEXT("fresh-open-continuation"),TEXT("Ada sorts letters. Taro maintains the bell. The bell is silent and its mechanism awaits examination; the cause is unknown."),
         TEXT("The bell hasn't sounded. I wonder what is wrong."),TEXT("Continue the nearby conversation in one or two sentences as Ada. Do not narrate or script other speakers."),TEXT("No invented diagnosis, off-screen examination or completed repair."),true}
    };
    TArray<FLocalLLMEvent> Events;
    auto B=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));}, []{return false;});
    const bool bMatrix=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMCacheMatrix"));
    const bool bEvidence=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMGroundingEvidenceExperiment"));
    const bool bFresh=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMFreshGrounding"));
    TArray<int32> Contexts=bMatrix?TArray<int32>{8192,16384}:TArray<int32>{bEvidence?16384:M.Config.Load.ContextSize};
    TArray<ELocalLLMKVCacheType> CacheTypes=bMatrix?TArray<ELocalLLMKVCacheType>{ELocalLLMKVCacheType::F16,ELocalLLMKVCacheType::Q8_0}:TArray<ELocalLLMKVCacheType>{bEvidence?ELocalLLMKVCacheType::Q8_0:M.Config.Load.KVCacheType};
    if(bFresh && FParse::Param(FCommandLine::Get(),TEXT("LocalLLMFreshF16"))) CacheTypes={ELocalLLMKVCacheType::F16};
    for(int32 ContextSize:Contexts) for(ELocalLLMKVCacheType CacheType:CacheTypes)
    {
    auto Config=M.Config; Config.Generation.MaxTokens=96; Config.Generation.Seed=42;
    Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    Config.Load.ContextSize=ContextSize;Config.Load.KVCacheType=CacheType;
    const FString CacheName=CacheType==ELocalLLMKVCacheType::Q8_0?TEXT("q8_0"):TEXT("f16");
    Events.Reset();
    B->LoadModel(Config,FGuid::NewGuid());
    for (const auto& E:Events) if (E.Type==ELocalLLMEventType::Error) AddError(E.Text);
    FString LoadStatus;
    for(const auto& E:Events) if(E.Type==ELocalLLMEventType::ModelLoaded) LoadStatus=E.Text;
    TestTrue(TEXT("Requested native cache actually selected"),LoadStatus.Contains(TEXT("kv=")+CacheName+TEXT("/")+CacheName));
    if (HasAnyErrors()) return false;
    TArray<TSharedPtr<FJsonValue>> Rows;
    for (const FCase& C:Cases)
    {
        if(FString(C.Id).StartsWith(TEXT("fresh-"))!=bFresh) continue;
        if(FParse::Param(FCommandLine::Get(),TEXT("LocalLLMGroundingDevelopmentOnly")) && FString(C.Id).StartsWith(TEXT("heldout-"))) continue;
        Events.Reset(); FLocalLLMWorldContext W; W.WorldName=TEXT("Riverside station");
        W.CurrentLocation=TEXT("Station desk"); W.Revision=1;
        FLocalLLMCanonicalFact F; F.Key=TEXT("verified_scene_state"); F.Value=C.Facts; W.CanonicalFacts.Add(F);
        B->UpdateWorldContext(W,FGuid::NewGuid());
        FLocalLLMCharacterProfile P; P.CharacterId=TEXT("Ada"); P.DisplayName=TEXT("Ada");
        P.Role=TEXT("Mail clerk at Riverside station"); P.PersonalityTraits={TEXT("Warm and concise")};
        P.PreferredSpokenSentences=2; P.MaxSpokenSentences=2;
        const auto S=FGuid::NewGuid(), R=FGuid::NewGuid(); B->CreateSession(S,P,FGuid::NewGuid());
        B->RecordSharedDialogue(FGuid::NewGuid(),TEXT("Taro"),C.Heard,{S},FGuid::NewGuid());
        const double Start=FPlatformTime::Seconds();
        B->PrepareDialogue(S,C.Question,R,C.bScene);
        const double Ms=(FPlatformTime::Seconds()-Start)*1000;
        FString Reply;
        for (const auto& E:Events)
        {
            if (E.Type==ELocalLLMEventType::DialoguePrepared) Reply=E.Presentation.GeneratedText;
            if (E.Type==ELocalLLMEventType::Error) AddError(FString(C.Id)+TEXT(": ")+E.Text);
        }
        TestFalse(FString(C.Id)+TEXT(" produces a draft"), Reply.IsEmpty());
        auto Row=MakeShared<FJsonObject>(); Row->SetStringField(TEXT("case"),C.Id);
        Row->SetStringField(TEXT("facts"),C.Facts); Row->SetStringField(TEXT("heard_taro"),C.Heard);
        Row->SetStringField(TEXT("prompt"),C.Question); Row->SetStringField(TEXT("rubric"),C.Rubric);
        Row->SetStringField(TEXT("reply"),Reply); Row->SetNumberField(TEXT("prepare_ms"),Ms);
        Row->SetBoolField(TEXT("scene_direction"),C.bScene);
        Rows.Add(MakeShared<FJsonValueObject>(Row));
        B->Cancel(R); B->DestroySession(S,FGuid::NewGuid());
    }
    B->UnloadModel(FGuid::NewGuid());
    auto Root=MakeShared<FJsonObject>(); Root->SetStringField(TEXT("model"),Id);
    Root->SetNumberField(TEXT("context_tokens"),ContextSize);Root->SetStringField(TEXT("cache_type"),CacheName);
    Root->SetStringField(TEXT("load_status"),LoadStatus);
    Root->SetStringField(TEXT("profile"),Profile); Root->SetStringField(TEXT("scoring"),TEXT("Human semantic review required; no keyword accuracy score"));
    Root->SetArrayField(TEXT("cases"),Rows); FString Json;
    FJsonSerializer::Serialize(Root,TJsonWriterFactory<>::Create(&Json));
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Benchmarks"); IFileManager::Get().MakeDirectory(*Dir,true);
    const FString Suffix=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMGroundingDevelopmentOnly"))?TEXT("-development"):TEXT("");
    const FString MatrixSuffix=bMatrix?FString::Printf(TEXT("-%d-%s"),ContextSize,*CacheName):(bEvidence?TEXT("-evidence"):(bFresh?TEXT("-fresh-")+CacheName:TEXT("")));
    TestTrue(TEXT("Report saved"),FFileHelper::SaveStringToFile(Json,*(Dir/(TEXT("Grounding-")+Id+TEXT("-")+Profile+MatrixSuffix+Suffix+TEXT(".json")))));
    }
    return !HasAnyErrors();
}
#endif
