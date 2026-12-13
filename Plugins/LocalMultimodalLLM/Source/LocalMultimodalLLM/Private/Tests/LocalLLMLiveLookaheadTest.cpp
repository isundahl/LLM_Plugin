// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "Components/SceneComponent.h"
#include "LocalLLMConversationRouterComponent.h"
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMCharacterSheet.h"
#include "LocalLLMSettings.h"
#include "LocalLLMSubsystem.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "LocalMultimodalLLMModule.h"
#include "Speech/LocalLLMPlaybackSoundWave.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Dom/JsonObject.h"

struct FLocalLLMLiveLookaheadCommand final : IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    UGameInstance* GI=nullptr;UWorld* World=nullptr;ULocalLLMConversationRouterComponent* Router=nullptr;
    TArray<ULocalLLMCharacterComponent*> NPCs;
    FString Model;double Start=0,Last=0,PhaseStart=0;int32 Phase=0,OldTokens=0;
    int32 OverlapReady=0,EarlyReady=0,BufferedReady=0,BufferedReleased=0,HighestBufferedIndex=INDEX_NONE;int64 Rendered=0;bool bCut=false,bRecovered=false,bDirected=false,bBuffered=false;
    FGuid CancelledChild,CancelledSession;FName RecoverySpeaker,PreviousReleasedSpeaker;TSet<FGuid> SeenText,SeenReady,SeenReleased;TArray<TSharedPtr<FJsonValue>> Rows;
    TMap<FName,int64> LastConsumed;FGuid RecoveryGeneration;
    bool bEnrichment=false,bOldEnrichment=false;int32 MaintenanceCompletions=0;
    explicit FLocalLLMLiveLookaheadCommand(FAutomationTestBase* T):Test(T){}
    bool Finish()
    {
        auto Report=MakeShared<FJsonObject>();Report->SetStringField(TEXT("model"),Model);
        Report->SetNumberField(TEXT("renderer_samples_observed"),double(Rendered));Report->SetNumberField(TEXT("children_ready_during_parent_pcm"),OverlapReady);
        Report->SetNumberField(TEXT("children_ready_before_parent_pcm"),EarlyReady);
        Report->SetBoolField(TEXT("interrupted"),bCut);Report->SetBoolField(TEXT("foreground_audio_recovered"),bRecovered);
        Report->SetBoolField(TEXT("mechanics_valid"),!Test->HasAnyErrors());Report->SetArrayField(TEXT("events"),Rows);
        Report->SetBoolField(TEXT("model_directed"),bDirected);
        Report->SetBoolField(TEXT("background_enrichment_enabled"),bEnrichment);
        Report->SetNumberField(TEXT("background_maintenance_completions"),MaintenanceCompletions);
        Report->SetNumberField(TEXT("maximum_rehearsed_turns"),BufferedReady);
        Report->SetNumberField(TEXT("rehearsed_turns_actually_released"),BufferedReleased);
        Report->SetNumberField(TEXT("highest_rehearsed_index_released"),HighestBufferedIndex);
        Report->SetStringField(TEXT("scope"),TEXT("Transient game world, real model/worker/Pocket/audio renderer. Synthetic speech gate and canonical transcript injection; no physical microphone, MetaHuman, game rendering, or subjective listening qualification."));
        const FString Suffix=bBuffered?TEXT("-buffered"):FParse::Param(FCommandLine::Get(),TEXT("LocalLLMTurnPolicyProbe"))?TEXT("-turn-policy"):TEXT("");
        FString Tag;
        FParse::Value(FCommandLine::Get(),TEXT("LocalLLMLiveReportTag="),Tag);
        Tag=FPaths::MakeValidFileName(Tag.Left(48));
        const FString Path=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Benchmarks/LiveLookahead-")+Model+Suffix+
            (bDirected?TEXT("-directed"):TEXT(""))+(Tag.IsEmpty()?FString():TEXT("-")+Tag)+TEXT(".json"));
        FString Json;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));
        Test->TestTrue(TEXT("Write lookahead report"),FFileHelper::SaveStringToFile(Json,*Path));
        Test->AddInfo(TEXT("Live lookahead report: ")+Path);
        if(Router) Router->StopGroupConversation();
        if(World) World->EndPlay(EEndPlayReason::Quit);
        if(GI) GI->Shutdown();
        if(World) {GEngine->DestroyWorldContext(World);World->DestroyWorld(false);}
        if(GI) GI->RemoveFromRoot();
        GetMutableDefault<ULocalLLMSettings>()->MaxGeneratedTokens=OldTokens;
        GetMutableDefault<ULocalLLMSettings>()->bBackgroundCharacterEnrichment=bOldEnrichment;
        return true;
    }
    void Event(const FString& Kind,const FString& Value,const FString& Speaker={})
    {
        auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("kind"),Kind);Row->SetStringField(TEXT("value"),Value);
        if(!Speaker.IsEmpty()) Row->SetStringField(TEXT("speaker"),Speaker);
        Row->SetNumberField(TEXT("seconds"),FPlatformTime::Seconds()-Start);Rows.Add(MakeShared<FJsonValueObject>(Row));
    }
    bool Update() override
    {
        const double Now=FPlatformTime::Seconds();
        if(!GI)
        {
            Start=Last=PhaseStart=Now;Model=TEXT("gemma-4-e2b-it-qat");FParse::Value(FCommandLine::Get(),TEXT("LocalLLMLiveModel="),Model);
            OldTokens=GetDefault<ULocalLLMSettings>()->MaxGeneratedTokens;GetMutableDefault<ULocalLLMSettings>()->MaxGeneratedTokens=96;
            bOldEnrichment=GetDefault<ULocalLLMSettings>()->bBackgroundCharacterEnrichment;
            bEnrichment=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMLiveEnrichment"));
            if(bEnrichment)GetMutableDefault<ULocalLLMSettings>()->bBackgroundCharacterEnrichment=true;
            GI=NewObject<UGameInstance>(GEngine);GI->AddToRoot();GI->InitializeStandalone(FName(TEXT("LocalLLMLiveLookahead")));
            World=GI->GetWorld();World->bAllowAudioPlayback=true;
            FURL URL;URL.AddOption(TEXT("game=/Script/Engine.GameModeBase"));World->SetGameMode(URL);World->InitializeActorsForPlay(URL);
            auto* Owner=World->SpawnActor<AActor>();
            auto* ViewRoot=NewObject<USceneComponent>(Owner);Owner->SetRootComponent(ViewRoot);ViewRoot->RegisterComponent();
            Owner->SetActorLocation(FVector(-100,0,0));Router=NewObject<ULocalLLMConversationRouterComponent>(Owner);
            Router->AttentionSourceActor=Owner; // Explicit player/VR viewpoint, not the manager fallback.
            Owner->AddInstanceComponent(Router);Router->bLoadDefaultModelOnBeginPlay=false;Router->bUseGroupReplyLookahead=true;
            bDirected=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMLiveDirected"));Router->bUseSceneCoordinator=bDirected;
            Router->bAutoStartNearbyConversations=false; // The fixture starts its own authored group.
            bBuffered=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMLiveBuffer"));if(bBuffered){Router->GroupBufferedTurns=6;Owner->SetActorLocation(FVector(-100000,0,0));}
            Router->bUsePresentationAwareDialogue=true;Router->RegisterComponent();
            const TCHAR* Names[]={TEXT("Ada"),TEXT("Taro"),TEXT("Mira")};
            const TCHAR* Roles[]={TEXT("mail clerk"),TEXT("bridge engineer"),TEXT("herbalist")};
            const TCHAR* Voices[]={TEXT("pocket-caro-davy"),TEXT("pocket-bill-boerst"),TEXT("pocket-peter-yearsley")};
            for(int32 I=0;I<3;++I)
            {
                auto* A=World->SpawnActor<AActor>();auto* Root=NewObject<USceneComponent>(A);A->SetRootComponent(Root);Root->RegisterComponent();
                A->SetActorLocation(FVector(I*100,0,0));auto* C=NewObject<ULocalLLMCharacterComponent>(A);A->AddInstanceComponent(C);
                C->CharacterSheet=NewObject<ULocalLLMCharacterSheet>(C);auto& P=C->CharacterSheet->Character;
                P.CharacterId=Names[I];P.DisplayName=Names[I];P.Role=Roles[I];P.VoiceProfileId=Voices[I];
                P.PreferredSpokenSentences=1;P.MaxSpokenSentences=2;P.BehavioralRules={TEXT("Speak only your own dialogue in one short sentence. No speaker labels, stage directions or invented actions.")};
                if(bBuffered&&!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMLiveProductionSpeech")))P.MaxSpokenSentences=1;
                FLocalLLMCanonicalFact Fact;Fact.Key=TEXT("station_plan");Fact.Value=TEXT("The mail bag is ready. The bridge needs inspection. The herb crate is packed.");P.KnownFacts.Add(Fact);
                C->ScenePublicDescription=Roles[I];C->RegisterComponent();NPCs.Add(C);
            }
            World->BeginPlay();
            if(bBuffered)LogLocalLLMConversationRouter.SetVerbosity(ELogVerbosity::Verbose);
            if(!World->HasBegunPlay()) World->GetWorldSettings()->NotifyBeginPlay();
            for(auto* C:NPCs) {auto* Speech=C->EnsureSpeechComponent();Speech->bSpatializePlayback=false;Speech->PlaybackVolumeMultiplier=0.25f;
                if(bBuffered&&!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMLiveProductionSpeech"))){Speech->Config.MaxQueuedSegmentCharacters=48;Speech->Config.Seed=42;}
            }
            GI->GetSubsystem<ULocalLLMSubsystem>()->LoadModelById(Model);
            Event(TEXT("setup"),TEXT("Native Pocket, three actors/voices, real audio enabled; no microphone opened"));return false;
        }
        World->Tick(LEVELTICK_All,FMath::Clamp(float(Now-Last),0.001f,0.1f));Last=Now;
        const int32 Completed=int32(GI->GetSubsystem<ULocalLLMSubsystem>()->GetCompletedBackgroundEnrichmentJobs());
        if(Completed>MaintenanceCompletions){Event(TEXT("background_maintenance"),FString::FromInt(Completed));MaintenanceCompletions=Completed;}
        BufferedReady=FMath::Max(BufferedReady,Router->SceneTextBuffer.Turns.Num());
        if(Now-Start>180) {Test->AddError(TEXT("Live lookahead timed out"));return Finish();}
        for(auto* C:NPCs)
        {
            auto* S=C->GetCharacterSpeechComponent();auto* W=S?Cast<ULocalLLMPlaybackSoundWave>(S->GetSpeechSoundWave()):nullptr;
            if(W)
            {
                const auto N=W->GetConsumedSampleCount();auto& Previous=LastConsumed.FindOrAdd(C->ResolveCharacterId());
                if(N>Previous)
                {
                    Rendered+=N-Previous;
                    if(Phase==3 && bCut && RecoveryGeneration.IsValid() && RecoverySpeaker==C->ResolveCharacterId()) bRecovered=true;
                }
                Previous=N;
            }
        }
        for(const auto& Pair:Router->PreparedSpeech) if(Pair.Value.bReady && !SeenText.Contains(Pair.Value.GenerationRequestId))
        {
            SeenText.Add(Pair.Value.GenerationRequestId);
            const auto* Who=Router->FindCharacterBySession(Pair.Key);
            Event(Pair.Value.bHeldForLookahead?TEXT("private_candidate"):TEXT("foreground_reply"),Pair.Value.Text,Who?Who->ResolveCharacterId().ToString():FString());
            if(Phase==3 && bCut && !Pair.Value.bHeldForLookahead)
            {RecoveryGeneration=Pair.Value.GenerationRequestId;RecoverySpeaker=Who?Who->ResolveCharacterId():NAME_None;}
        }
        for(const auto& Pair:Router->PreparedSpeech)
            if(Pair.Value.bReady && !Pair.Value.bHeldForLookahead &&
                Pair.Value.GenerationRequestId==Router->GroupGenerationRequestId &&
                !SeenReleased.Contains(Pair.Value.GenerationRequestId))
            {
                SeenReleased.Add(Pair.Value.GenerationRequestId);
                const auto* Who=Router->FindCharacterBySession(Pair.Key);
                Event(TEXT("released_reply"),Pair.Value.Text,Who?Who->ResolveCharacterId().ToString():FString());
                if(Phase==1 && Who)
                {
                    if(Pair.Value.RehearsedIndex!=INDEX_NONE){++BufferedReleased;HighestBufferedIndex=FMath::Max(HighestBufferedIndex,Pair.Value.RehearsedIndex);Event(TEXT("buffered_release"),FString::FromInt(Pair.Value.RehearsedIndex),Who->ResolveCharacterId().ToString());}
                    Test->TestNotEqual(TEXT("NPC cannot immediately schedule itself again"),Who->ResolveCharacterId(),PreviousReleasedSpeaker);
                    PreviousReleasedSpeaker=Who->ResolveCharacterId();
                }
            }
        auto& L=Router->GroupLookahead;
        if(L.ChildRequest.IsValid()) if(const auto* P=Router->PreparedSpeech.Find(L.ChildSession))
            if(P->bReady && !SeenReady.Contains(L.ChildRequest))
            {
                SeenReady.Add(L.ChildRequest);auto* Parent=Router->FindCharacterBySession(L.Parent.SessionId);
                auto* S=Parent?Parent->GetCharacterSpeechComponent():nullptr;
                auto* W=S?Cast<ULocalLLMPlaybackSoundWave>(S->GetSpeechSoundWave()):nullptr;
                const bool Outstanding=!W || W->GetConsumedSampleCount()<W->GetQueuedSampleCount() || (S && S->IsSpeechSynthesisBusy());
                if(!L.bParentComplete && Outstanding)
                {
                    if(W && W->GetConsumedSampleCount()>0) {++OverlapReady;Event(TEXT("child_ready_while_parent_rendering"),Parent->ResolveCharacterId().ToString());}
                    else {++EarlyReady;Event(TEXT("child_ready_before_parent_pcm"),Parent->ResolveCharacterId().ToString());}
                }
            }
        if(Phase==0)
        {
            if(Router->bModelReady && Router->GetRegisteredParticipants().Num()==3 &&
                NPCs[0]->IsDialogueParticipantReady() && NPCs[1]->IsDialogueParticipantReady() && NPCs[2]->IsDialogueParticipantReady())
            {
                if(!Router->StartGroupConversation({TEXT("Ada"),TEXT("Taro"),TEXT("Mira")},TEXT("Discuss getting the station ready for the mail boat. Each contribute your own practical update."),4))
                {Test->AddError(TEXT("Ready real-time group could not start"));return Finish();}
                Phase=1;Event(TEXT("normal_group_started"),TEXT("four delivered turns, same fixture for both models"));
            }
        }
        else if(Phase==1 && (!Router->GroupConversation.bActive || Router->GroupConversation.bExchangeIdle ||
            (bDirected && Router->GroupConversation.bWaitingForPlayer && Now-PhaseStart>12)))
        {
            if(!bDirected) Test->TestEqual(TEXT("Four real spoken turns completed"),Router->GroupConversation.CompletedTurns,4);
            else
            {
                const bool bNormalBoundary=Router->GroupConversation.bExchangeIdle || Router->GroupConversation.bWaitingForPlayer ||
                    Router->GroupConversation.StopReason==TEXT("Turn limit reached") || Router->GroupConversation.StopReason==TEXT("Model ended the exchange");
                Test->TestTrue(TEXT("Directed exchange ended naturally, not a speech/generation error"),bNormalBoundary);
                Event(TEXT("directed_boundary"),Router->GroupConversation.bWaitingForPlayer?TEXT("Player floor"):Router->GroupConversation.StopReason);
                Router->StopGroupConversation();
            }
            Test->TestTrue(TEXT("Audio renderer consumed actual Pocket PCM"),Rendered>24000);
            if(bBuffered)Test->TestTrue(TEXT("Live router prepared multiple future turns"),BufferedReady>=2);
            if(bBuffered)Test->TestTrue(TEXT("Multiple buffered entries were reused at actual handoffs"),BufferedReleased>=2);
            if(bBuffered)Test->TestTrue(TEXT("A later entry of the same branch was reused, not just fresh first entries"),HighestBufferedIndex>=1);
            if(!bDirected) Test->TestTrue(TEXT("At least one future child was ready before parent playback ended"),OverlapReady+EarlyReady>0);
            Phase=2;PhaseStart=Now;Event(TEXT("normal_group_complete"),Router->GroupConversation.StopReason);
        }
        else if(Phase==2)
        {
            bool Busy=false;for(auto* C:NPCs) Busy|=Router->HasPendingReply(C);
            if(Now-PhaseStart>1 && !Busy)
            {
                if(!Router->StartGroupConversation({TEXT("Ada"),TEXT("Taro"),TEXT("Mira")},TEXT("Discuss preparing the next mail delivery in one sentence each."),3))
                {Test->AddError(TEXT("Interruption group could not start"));return Finish();}
                Phase=3;PhaseStart=Now;
            }
        }
        else if(Phase==3)
        {
            if(!bCut && L.Parent.IsSet())
            {
                auto* A=Router->FindCharacterBySession(L.Parent.SessionId);auto* S=A?A->GetCharacterSpeechComponent():nullptr;
                auto* W=S?Cast<ULocalLLMPlaybackSoundWave>(S->GetSpeechSoundWave()):nullptr;
                if(W && W->GetConsumedSampleCount()>2400)
                {
                    if(bBuffered && Router->AttentionSourceActor)Router->AttentionSourceActor->SetActorLocation(FVector(-100,0,0));
                    CancelledChild=L.ChildRequest;CancelledSession=L.ChildSession;Router->bRoutedPushToTalkHeld=true;
                    TArray<float> Voice;Voice.Init(0.4f,480);
                    for(int32 I=0;I<30;++I) Router->FilterPushToTalkAudio(Voice,24000,1);
                    Router->bRoutedPushToTalkHeld=false;
                    Test->TestFalse(TEXT("Sustained player-activity gate cancels future slot"),Router->GroupLookahead.Parent.IsSet());
                    if(bBuffered)Test->TestFalse(TEXT("Player speech invalidates entire buffered branch"),Router->SceneTextBuffer.Id.IsValid());
                    bCut=true;bRecovered=false;RecoveryGeneration.Invalidate();RecoverySpeaker=NAME_None;
                    Router->FrozenRecipient=NPCs[1];Router->HandleUserSpeechCaptured(TEXT("Taro, please tell me your job in one short sentence."),0,0,0);
                    Event(TEXT("synthetic_player_interruption"),TEXT("Speech gate plus canonical transcript boundary; not physical microphone/STT"));
                }
            }
            auto* Recovery=Router->FindCharacterById(RecoverySpeaker);
            if(bCut && RecoveryGeneration.IsValid() && bRecovered && Recovery && !Router->HasPendingReply(Recovery))
            {
                if(CancelledChild.IsValid())
                    Test->TestFalse(TEXT("Cancelled draft is never resurrected"),Router->ActiveDialogueRequests.FindRef(CancelledSession)==CancelledChild);
                Test->TestTrue(TEXT("Real foreground reply played after interruption"),bRecovered);
                if(!bEnrichment)return Finish();Router->StopGroupConversation();Phase=4;PhaseStart=Now;
            }
            if(Now-PhaseStart>60) {Test->AddError(TEXT("Live interruption/recovery stalled"));return Finish();}
        }
        else if(Phase==4)
        {
            if(MaintenanceCompletions>0)return Finish();
            if(Now-PhaseStart>15){Test->AddError(TEXT("Opt-in worker maintenance did not complete after playback became idle"));return Finish();}
        }
        return false;
    }
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMLiveLookaheadTest,"LocalMultimodalLLM.Live.GroupLookahead",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMLiveLookaheadTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunLiveLookahead")))
    {AddInfo(TEXT("Skipped actual playback probe; pass -LocalLLMRunLiveLookahead without -NoSound"));return true;}
    ADD_LATENT_AUTOMATION_COMMAND(FLocalLLMLiveLookaheadCommand(this));return true;
}
#endif
