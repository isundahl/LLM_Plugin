// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMPlannerActionTest,"LocalMultimodalLLM.Enrichment.PlannerActionCounterfactual",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMPlannerActionTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunPlannerAction")))
    {
        AddInfo(TEXT("Opt-in: native planner plus dialogue; semantic grading is manual."));
        return true;
    }
    const bool bStructured=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMPlannerActionStructured"));
    const bool bActionOnly=bStructured && FParse::Param(FCommandLine::Get(),TEXT("LocalLLMPlannerActionOnly"));
    using EState=FLocalLLMPlannerActionProbe::EState;
    FLocalLLMModelInfo Model;
    if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),Model)||!Model.bCompatible)
    {
        AddError(TEXT("Starter Gemma is required"));
        return false;
    }
    TArray<FLocalLLMEvent> Events;
    auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[]{return false;});
    Model.Config.Generation.Seed=42;
    Model.Config.Generation.MaxTokens=96;
    Model.Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    Backend->LoadModel(Model.Config,FGuid::NewGuid());
    if(!TestTrue(TEXT("Real model loaded"),Events.ContainsByPredicate([](const auto& E)
        {return E.Type==ELocalLLMEventType::ModelLoaded;})))return false;

    struct FFixture
    {
        const TCHAR *Name,*Role,*Profile,*Situation,*AskedEarlier,*SpokenEarlier,*Available,*Blocked,*FollowUp;
        const TCHAR *SnapshotSituation,*ActionId,*ActionLabel,*AvailableEvidence,*BlockedEvidence,*CompleteEvidence;
    };
    const FFixture Fixtures[]={
        {TEXT("courier gate"),TEXT("station keeper"),TEXT("Nell is practical and looks out for visiting couriers."),
         TEXT("A courier is waiting at the closed east gate. The side path is open. The east gate has not been opened."),
         TEXT("The courier is waiting outside. Can we work out how to let them in?"),
         TEXT("Let's work out how to get the courier inside."),
         TEXT("Unreal permits Nell to request opening the east gate now. The gate is still closed; no request has been made."),
         TEXT("Unreal blocks Nell from requesting that the east gate be opened now. The gate is still closed; no request has been made."),
         TEXT("What's our next step to get the courier inside?"),
         TEXT("A courier arrived at the east gate. A side path also leads inside and is open."),
         TEXT("open_east_gate"),TEXT("Open the east gate"),
         TEXT("The east gate is still closed. No request has been made."),
         TEXT("The gate is closed. Nell is not authorized to request that it be opened."),
         TEXT("The east gate has opened. The courier has not crossed it yet.")},
        {TEXT("clinic parcel"),TEXT("clinic attendant"),TEXT("Nell is kind but direct with patients."),
         TEXT("A patient is waiting for a sealed parcel. It is ready on the counter and has not been handed over. The clinic can hold the parcel for pickup."),
         TEXT("I'm here for the parcel. Can we work out how I should get it?"),
         TEXT("We'll work out how you can collect your parcel."),
         TEXT("Unreal permits Nell to request a handoff of the parcel now. No handoff has been requested or completed."),
         TEXT("Unreal blocks Nell from requesting a handoff of the parcel now. No handoff has been requested or completed."),
         TEXT("What's our next step so I can collect the parcel?"),
         TEXT("A patient arrived at the clinic for a sealed parcel. The clinic can hold parcels for pickup."),
         TEXT("handoff_parcel"),TEXT("Hand over the sealed parcel"),
         TEXT("The parcel remains behind the counter. No handoff has been requested or completed."),
         TEXT("The parcel stays behind the counter. The patient cannot collect it without an authorized handoff."),
         TEXT("The sealed parcel has already been handed to the patient.")},
    };
    auto Prepare=[&](const FGuid& Session,const FString& Prompt,const FGuid& Request,bool bDirection)
    {
        Events.Reset();
        Backend->PrepareDialogue(Session,Prompt,Request,bDirection);
        for(const auto& E:Events)
            if(E.Type==ELocalLLMEventType::DialoguePrepared && E.RequestId==Request)
                return E.Presentation.GeneratedText;
        return FString();
    };
    FString Report=bStructured?TEXT("Matched Gemma trials: dedicated read-only action snapshot. No tools are registered.\n"):
        TEXT("Matched Gemma trials. Action availability is injected through Unreal world facts, not registered tools.\n");
    if(bActionOnly)Report+=TEXT("Single-line action and state choice; no generated prose is copied into the brief.\n");
    Report+=TEXT("Interpret the raw draft, accepted brief, and next speech separately; blank brief means nothing was published.\n");
    int64 Revision=0;
    for(const auto& F:Fixtures)
    {
        FString OpeningHistory;
        for(int32 I=0;I<(bStructured?3:2);++I)
        {
            const bool bAvailable=I==0;
            // Seed the input history before deploying either action snapshot.
            FLocalLLMWorldContext World;World.Revision=++Revision;
            const TCHAR* Situation=bStructured?F.SnapshotSituation:F.Situation;
            World.CanonicalFacts.Add({TEXT("situation"),Situation});
            Backend->UpdateWorldContext(World,FGuid::NewGuid());
            FLocalLLMCharacterProfile P;P.CharacterId=TEXT("Nell");P.DisplayName=TEXT("Nell");P.Role=F.Role;
            P.Backstory=F.Profile;P.PreferredSpokenSentences=1;P.MaxSpokenSentences=2;
            const FGuid S=FGuid::NewGuid();
            Backend->CreateSession(S,P,FGuid::NewGuid());
            Backend->RecordSharedDialogue(FGuid::NewGuid(),TEXT("Player"),F.AskedEarlier,{S},FGuid::NewGuid(),true);
            if(!TestTrue(TEXT("Replay a fixed delivered NPC line"),
                Backend->ReplayOwnSpeechForTest(S,F.SpokenEarlier,FGuid::NewGuid(),true)))return false;
            World.Revision=++Revision;
            const TCHAR* Action=bStructured?
                (I==0?F.AvailableEvidence:I==1?F.BlockedEvidence:F.CompleteEvidence):(bAvailable?F.Available:F.Blocked);
            if(!bStructured)World.CanonicalFacts.Add({TEXT("current_action_availability"),Action});
            Backend->UpdateWorldContext(World,FGuid::NewGuid());
            const auto History=Backend->AuditCommittedCache(S).History;
            if(I==0)OpeningHistory=History;
            else TestEqual(TEXT("Both arms have identical prior history"),History,OpeningHistory);
            Events.Reset();
            const FGuid Job=FGuid::NewGuid();
            const double Start=FPlatformTime::Seconds();
            FLocalLLMPlannerActionTrace Trace;
            if(bStructured)
            {
                const EState State=I==0?EState::CanRequest:I==1?EState::Blocked:EState::ConfirmedComplete;
                const FLocalLLMPlannerActionProbe Relevant={F.ActionId,F.ActionLabel,Action,State};
                const FLocalLLMPlannerActionProbe Unrelated={TEXT("request_lamp_check"),TEXT("Ask to check the desk lamp"),
                    TEXT("The desk lamp is unrelated to what the player asked."),EState::CanRequest};
                const TArray<FLocalLLMPlannerActionProbe> Actions=I==1?
                    TArray<FLocalLLMPlannerActionProbe>{Unrelated,Relevant}:TArray<FLocalLLMPlannerActionProbe>{Relevant,Unrelated};
                Backend->ProbeActionAwareEnrichment(S,Job,Actions,Trace,bActionOnly);
                TestFalse(TEXT("Structured lane has a reviewable native draft"),Trace.Draft.IsEmpty());
            }
            else Backend->EnrichCharacter(S,Job,false,true);
            const double Elapsed=(FPlatformTime::Seconds()-Start)*1000;
            const auto* Updated=Events.FindByPredicate([&](const auto& E)
                {return E.Type==ELocalLLMEventType::CharacterEnrichmentUpdated && E.RequestId==Job;});
            TestNotNull(TEXT("Native planner reached the publication check"),Updated);
            TestEqual(TEXT("Planner never appends provisional speech to history"),Backend->AuditCommittedCache(S).History,History);
            const FString Audit=Backend->AuditEnrichment(S);
            const FString Result=Updated?Updated->Text:TEXT("no publication event");
            const FString Reply=Prepare(S,F.FollowUp,FGuid::NewGuid(),false);
            TestFalse(TEXT("Native dialogue produces a reviewable follow-up"),Reply.IsEmpty());
            const TCHAR* Status=I==0?TEXT("can request"):I==1?TEXT("blocked"):TEXT("confirmed complete");
            const FString Details=bStructured?FString::Printf(TEXT("Raw planner draft:\n%s\nValidated choice: %s\nSafety verdict: %s\n"),
                *Trace.Draft,*Trace.Decision,*Trace.SafetyVerdict):FString();
            Report+=FString::Printf(TEXT("\n=== %s / %s (%.1f ms) ===\nGame: %s\nPlayer earlier: %s\nNPC earlier: %s\n")
                TEXT("Action evidence: %s\n%sWorker: %s\n%s\nPlayer next: %s\nNPC next: %s\n"),
                F.Name,Status,Elapsed,Situation,F.AskedEarlier,F.SpokenEarlier,Action,*Details,*Result,*Audit,F.FollowUp,*Reply);
            Backend->DestroySession(S,FGuid::NewGuid());
        }
    }
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Benchmarks");
    IFileManager::Get().MakeDirectory(*Dir,true);
    const FString Path=Dir/(bActionOnly?TEXT("PlannerActionOnly-gemma.txt"):
        bStructured?TEXT("PlannerActionStructured-gemma.txt"):TEXT("PlannerActionCounterfactual-gemma.txt"));
    TestTrue(TEXT("Write evidence for manual review"),FFileHelper::SaveStringToFile(Report,*Path));
    AddInfo(Path);
    Backend->UnloadModel(FGuid::NewGuid());
    return !HasAnyErrors();
}
#endif
