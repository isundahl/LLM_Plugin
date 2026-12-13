// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_POCKET_NATIVE
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "Components/SceneComponent.h"
#include "LocalLLMConversationRouterComponent.h"
#include "LocalLLMMicrophoneComponent.h"
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMCharacterSheet.h"
#include "LocalLLMSubsystem.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "ILocalTextToSpeechBackend.h"
#include "LocalLLMSettings.h"
#include "Speech/LocalLLMPlaybackSoundWave.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Dom/JsonObject.h"

// Recorded PCM enters exactly where a finalized PTT utterance enters. No capture
// device is opened. All normal STT, router, model, TTS and renderer code still runs.
struct FLocalLLMPipelineLatencyCommand final : IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    UGameInstance* GI=nullptr; UWorld* World=nullptr; ULocalLLMSubsystem* SS=nullptr;
    ULocalLLMConversationRouterComponent* Router=nullptr;
    TArray<ULocalLLMCharacterComponent*> NPCs;
    TArray<FLocalLLMAudioInput> Inputs;
    TArray<FString> InputPaths;
    TArray<TSharedPtr<FJsonValue>> Rows, Clips;
    TSharedPtr<FJsonObject> Row;
    TMap<FGuid,FString> SpeechTexts;
    FGuid InputRequest, FirstSpeechRequest;
    FGuid RetainedGroup;
    FName Speaker;
    FString Dir, BackendDescription, Model;
    double Started=0, Last=0, TrialStart=0, IdleSince=0;
    int32 Phase=0, Trial=0;
    bool bSttReady=false;
    explicit FLocalLLMPipelineLatencyCommand(FAutomationTestBase* T):Test(T) {}
    void Mark(const TCHAR* Name)
    {
        if(!Row || Row->HasField(Name))return;
        const double Ms=(FPlatformTime::Seconds()-TrialStart)*1000;
        Row->SetNumberField(Name,Ms);
        Test->AddInfo(FString::Printf(TEXT("PIPELINE trial=%d %s=%.2f ms"),Trial,Name,Ms));
    }
    bool SaveWav(const FString& Path,const TArray<float>& Audio,int32 Rate,int32 Channels)
    {
        TArray<uint8> Bytes;
        auto U16=[&](uint16 V){Bytes.Add(uint8(V));Bytes.Add(uint8(V>>8));};
        auto U32=[&](uint32 V){U16(uint16(V));U16(uint16(V>>16));};
        auto Tag=[&](const ANSICHAR* S){for(int32 I=0;I<4;++I)Bytes.Add(uint8(S[I]));};
        Tag("RIFF");U32(36+Audio.Num()*2);Tag("WAVE");Tag("fmt ");U32(16);U16(1);U16(Channels);
        U32(Rate);U32(Rate*Channels*2);U16(Channels*2);U16(16);Tag("data");U32(Audio.Num()*2);
        for(float Sample:Audio)U16(uint16(int16(FMath::RoundToInt(FMath::Clamp(Sample,-1.f,1.f)*32767.f))));
        return FFileHelper::SaveArrayToFile(Bytes,*Path);
    }
    bool LoadProbeWav(const FString& Path,FLocalLLMAudioInput& Audio)
    {
        // Only this probe's canonical 44-byte-header PCM16 mono fixtures, not a
        // general media parser. Reference the existing files; do not duplicate them.
        TArray<uint8> B;if(!FFileHelper::LoadFileToArray(B,*Path)||B.Num()<44)return false;
        auto U16=[&](int32 O){return uint32(B[O])|(uint32(B[O+1])<<8);};
        auto U32=[&](int32 O){return U16(O)|(U16(O+2)<<16);};
        if(FMemory::Memcmp(B.GetData(),"RIFF",4)||FMemory::Memcmp(B.GetData()+8,"WAVEfmt ",8)||
            FMemory::Memcmp(B.GetData()+36,"data",4)||U32(16)!=16||U16(20)!=1||U16(22)!=1||U16(34)!=16||U32(40)!=uint32(B.Num()-44)||((B.Num()-44)%2))return false;
        Audio.SampleRate=U32(24);Audio.NumChannels=1;
        if(Audio.SampleRate<8000||Audio.SampleRate>192000)return false;
        for(int32 O=44;O<B.Num();O+=2)Audio.Samples.Add(float(int16(U16(O)))/32768.f);
        return true;
    }
    void ObserveSubsystem(const FLocalLLMEvent& E)
    {
        if(E.Type==ELocalLLMEventType::SpeechToTextReady)bSttReady=true;
        if(E.Type==ELocalLLMEventType::ModelLoaded)BackendDescription=E.Text;
        if(!Row)return;
        if(E.Type==ELocalLLMEventType::Error && (E.RequestId==InputRequest || E.RequestId==Router->ScenePlanRequestId || Router->ActiveDialogueRequests.FindKey(E.RequestId)))
        {Row->SetStringField(TEXT("error"),E.Text);Test->AddError(E.Text);}
        if(E.RequestId==InputRequest)
        {
            if(E.Type==ELocalLLMEventType::TranscriptionStarted)Mark(TEXT("stt_started_ms"));
            if(E.Type==ELocalLLMEventType::TranscriptionCompleted||E.Type==ELocalLLMEventType::TranscriptionPartial)
            {Mark(TEXT("transcript_ready_ms"));Row->SetStringField(TEXT("transcript"),E.Text);}
        }
        if(E.Type==ELocalLLMEventType::ScenePlanReady && E.RequestId==Router->ScenePlanRequestId)
            Mark(TEXT("scene_plan_ready_ms"));
        if((E.Type==ELocalLLMEventType::DialoguePrepared || E.Type==ELocalLLMEventType::TextDelta) &&
            E.RequestId==Router->ActiveDialogueRequests.FindRef(E.SessionId))
        {
            if(E.Type==ELocalLLMEventType::TextDelta&&!E.Text.TrimStartAndEnd().IsEmpty())Mark(TEXT("first_text_delta_ms"));
            if(E.Type==ELocalLLMEventType::DialoguePrepared)
            {Mark(TEXT("reply_prepared_ms"));Row->SetStringField(TEXT("reply"),E.Presentation.GeneratedText);}
        }
    }
    void ObserveSpeech(const FLocalLLMEvent& E)
    {
        if(!Row)return;
        if(E.Type==ELocalLLMEventType::Error){Row->SetStringField(TEXT("error"),E.Text);Test->AddError(E.Text);}
        if(E.Type==ELocalLLMEventType::TextToSpeechStarted)
        {
            SpeechTexts.Add(E.RequestId,E.Text);
            if(!FirstSpeechRequest.IsValid())
            {FirstSpeechRequest=E.RequestId;Speaker=E.CharacterId;Row->SetStringField(TEXT("speaker"),Speaker.ToString());Mark(TEXT("tts_started_ms"));}
        }
        if(E.RequestId==FirstSpeechRequest && E.Type==ELocalLLMEventType::TextToSpeechChunk && E.Audio.IsValid())
            Mark(TEXT("first_pcm_queued_ms"));
        if(E.Type==ELocalLLMEventType::TextToSpeechCompleted && E.Audio.IsValid())
        {
            const FString Path=FPaths::Combine(Dir,FString::Printf(TEXT("trial-%d-%s-%d.wav"),Trial,*E.CharacterId.ToString(),Clips.Num()));
            if(!SaveWav(Path,E.Audio.Samples,E.Audio.SampleRate,E.Audio.NumChannels))Test->AddError(TEXT("Cannot save output PCM"));
            auto Clip=MakeShared<FJsonObject>();Clip->SetStringField(TEXT("path"),Path);
            Clip->SetStringField(TEXT("text"),SpeechTexts.FindRef(E.RequestId));
            Clip->SetStringField(TEXT("speaker"),E.CharacterId.ToString());
            Clip->SetNumberField(TEXT("duration_seconds"),double(E.Audio.Samples.Num())/E.Audio.SampleRate/E.Audio.NumChannels);
            Clips.Add(MakeShared<FJsonValueObject>(Clip));
        }
    }
    bool Finish()
    {
        if(Row){Row->SetArrayField(TEXT("clips"),Clips);Rows.Add(MakeShared<FJsonValueObject>(Row));Row.Reset();}
        auto Report=MakeShared<FJsonObject>();Report->SetArrayField(TEXT("trials"),Rows);
        Report->SetStringField(TEXT("backend"),BackendDescription);
        Report->SetStringField(TEXT("model"),Model);
        Report->SetBoolField(TEXT("success"),!Test->HasAnyErrors());
        Report->SetStringField(TEXT("scope"),TEXT("Four small recorded-synthetic-input trials, authored Ada/Taro sheets, real Parakeet/router/Gemma/Pocket18M/audio renderer; no physical capture, rendered demo, MetaHuman bridge or hardware-output latency. Event timing uses the normal game-thread dispatch boundary; first renderer consumption is polled at automation-tick resolution. Startup/voice conditioning excluded; evolving conversation caches retained. Group trials use an empty reaction catalog and one reply turn, not a handoff benchmark."));
        FString Json;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));
        FFileHelper::SaveStringToFile(Json,*FPaths::Combine(Dir,TEXT("results.json")));
        if(SS)SS->AutomationEventObserver={};
        for(auto* C:NPCs)if(auto* S=C->GetCharacterSpeechComponent())S->AutomationEventObserver={};
        if(Router)Router->StopGroupConversation();
        if(World)World->EndPlay(EEndPlayReason::Quit);
        if(GI)GI->Shutdown();
        if(World){GEngine->DestroyWorldContext(World);World->DestroyWorld(false);}
        if(GI)GI->RemoveFromRoot();
        Test->AddInfo(TEXT("Pipeline results: ")+Dir);return true;
    }
    bool Update() override
    {
        const double Now=FPlatformTime::Seconds();
        if(!GI)
        {
            Started=Last=Now;
            Model=GetDefault<ULocalLLMSettings>()->DefaultModelId;
            FParse::Value(FCommandLine::Get(),TEXT("LocalLLMPipelineModel="),Model);
            Dir=FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Benchmarks/PipelineLatency"),Model+TEXT("-")+FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S"))));
            IFileManager::Get().MakeDirectory(*Dir,true);
            FString ExistingInputs;FParse::Value(FCommandLine::Get(),TEXT("LocalLLMPipelineInputs="),ExistingInputs);
            if(!ExistingInputs.IsEmpty())
            {
                for(int32 I=0;I<2;++I)
                {
                    const FString Path=FPaths::Combine(ExistingInputs,FString::Printf(TEXT("input-%d.wav"),I));
                    FLocalLLMAudioInput Input;
                    if(!LoadProbeWav(Path,Input)){Test->AddError(TEXT("Cannot load prior canonical probe WAV: ")+Path);return Finish();}
                    InputPaths.Add(Path);Inputs.Add(MoveTemp(Input));
                }
            }
            else
            {
            auto Tts=FLocalTextToSpeechBackendRegistry::Create(TEXT("pocket-tts"));
            auto Config=GetDefault<ULocalLLMSettings>()->TextToSpeech;
            FString Error;
            if(!Tts||!Tts->Load(Config,Error)){Test->AddError(Error);return Finish();}
            for(const TCHAR* Text:{TEXT("Taro, what do you do at this station?"),TEXT("Ada, what can you tell me about this place?")})
            {
                FLocalLLMTextToSpeechRequest Request;Request.Text=Text;
                FLocalTextToSpeechResult Result;
                if(!Tts->Synthesize(Request,Result,Error,{},{})){Test->AddError(Error);return Finish();}
                FLocalLLMAudioInput Input;Input.Samples=MoveTemp(Result.Audio.Samples);Input.SampleRate=Result.Audio.SampleRate;Input.NumChannels=Result.Audio.NumChannels;
                const FString Path=FPaths::Combine(Dir,FString::Printf(TEXT("input-%d.wav"),Inputs.Num()));
                SaveWav(Path,Input.Samples,Input.SampleRate,Input.NumChannels);InputPaths.Add(Path);Inputs.Add(MoveTemp(Input));
            }
            Tts->Unload();
            }
            GI=NewObject<UGameInstance>(GEngine);GI->AddToRoot();GI->InitializeStandalone(FName(TEXT("LocalLLMPipelineLatency")));
            World=GI->GetWorld();World->bAllowAudioPlayback=true;
            FURL URL;URL.AddOption(TEXT("game=/Script/Engine.GameModeBase"));World->SetGameMode(URL);World->InitializeActorsForPlay(URL);
            auto* Owner=World->SpawnActor<AActor>();auto* Root=NewObject<USceneComponent>(Owner);Owner->SetRootComponent(Root);Root->RegisterComponent();Owner->SetActorLocation(FVector(-100,0,0));
            Router=NewObject<ULocalLLMConversationRouterComponent>(Owner);Owner->AddInstanceComponent(Router);Router->AttentionSourceActor=Owner;Router->bLoadDefaultModelOnBeginPlay=false;
            Router->bAutoStartNearbyConversations=false; // Measure only the explicitly submitted turn.
            Router->bUsePresentationAwareDialogue=true;Router->bUseGroupReplyLookahead=true;Router->RegisterComponent();
            const TCHAR* Paths[]={TEXT("/Game/LLMDemo/QuickStart_Blueprints/Ada_Quick_Start_CharacterSheet.Ada_Quick_Start_CharacterSheet"),TEXT("/Game/LLMDemo/QuickStart_Blueprints/Taro_CharacterSheet.Taro_CharacterSheet")};
            for(int32 I=0;I<2;++I)
            {
                auto* Sheet=LoadObject<ULocalLLMCharacterSheet>(nullptr,Paths[I]);
                if(!Sheet){Test->AddError(TEXT("Authored character sheet missing"));return Finish();}
                auto* A=World->SpawnActor<AActor>();auto* R=NewObject<USceneComponent>(A);A->SetRootComponent(R);R->RegisterComponent();A->SetActorLocation(FVector(100,I*100,0));
                auto* C=NewObject<ULocalLLMCharacterComponent>(A);A->AddInstanceComponent(C);C->CharacterSheet=Sheet;C->RegisterComponent();NPCs.Add(C);
            }
            World->BeginPlay();if(!World->HasBegunPlay())World->GetWorldSettings()->NotifyBeginPlay();
            SS=GI->GetSubsystem<ULocalLLMSubsystem>();SS->AutomationEventObserver=[this](const FLocalLLMEvent& E){ObserveSubsystem(E);};
            for(auto* C:NPCs)
            {
                auto* S=C->GetCharacterSpeechComponent();
                if(!S){Test->AddError(TEXT("Automatic character speech component missing"));return Finish();}
                S->bSpatializePlayback=false;S->PlaybackVolumeMultiplier=.25f;
                S->AutomationEventObserver=[this](const FLocalLLMEvent& E){ObserveSpeech(E);};
                S->PrewarmVoiceById(C->CharacterSheet->Character.VoiceProfileId,C->ResolveCharacterId());
            }
            SS->LoadModelById(Model);Last=FPlatformTime::Seconds();return false;
        }
        World->Tick(LEVELTICK_All,FMath::Clamp(float(Now-Last),.001f,.1f));Last=Now;
        if(Now-Started>240){Test->AddError(TEXT("Pipeline probe timeout"));return Finish();}
        if(Phase==0)
        {
            bool Ready=bSttReady&&Router->bSpeechToTextReady&&Router->bModelReady&&NPCs.Num()==2;
            for(auto* C:NPCs){auto* S=C->GetCharacterSpeechComponent();Ready&=C->IsDialogueParticipantReady()&&S&&S->IsTextToSpeechReady()&&!S->IsSpeechSynthesisBusy();}
            if(Ready){Phase=1;IdleSince=Now;}
        }
        else if(Phase==1 && Now-IdleSince>.5)
        {
            if(Trial==4)return Finish();
            const bool Directed=Trial>=2;
            Router->bUseSceneCoordinator=Directed;
            if(Directed && Trial==2)
            {
                if(!Router->StartGroupConversation({NPCs[0]->ResolveCharacterId(),NPCs[1]->ResolveCharacterId()},TEXT("Answer the visitor's question about this station."),1))
                {Test->AddError(TEXT("Could not start directed group"));return Finish();}
                RetainedGroup=Router->GroupConversation.ConversationId;
                Router->PauseDirectedGroupForPlayer();
            }
            else if(Directed)
            {
                Test->TestTrue(TEXT("Quiet exchange retained both NPCs and joined Player"),Router->GroupConversation.bActive &&
                    Router->GroupConversation.bExchangeIdle && Router->bScenePlayerJoined && Router->GroupConversation.CharacterIds.Num()==2);
                Test->TestEqual(TEXT("Follow-up uses the original group identity"),Router->GroupConversation.ConversationId,RetainedGroup);
            }
            const int32 InputIndex=Trial%2;
            auto* Recipient=NPCs[InputIndex==0?1:0];
            Router->FrozenRecipient=Recipient;
            auto* Mic=Router->EnsureMicrophoneComponent();Mic->SessionId=Recipient->GetSessionId();
            Row=MakeShared<FJsonObject>();Row->SetNumberField(TEXT("trial"),Trial);
            Row->SetStringField(TEXT("mode"),Directed?TEXT("directed_group_no_reactions"):TEXT("focused_presentation_aware"));
            Row->SetStringField(TEXT("input_path"),InputPaths[InputIndex]);
            Row->SetNumberField(TEXT("input_duration_seconds"),double(Inputs[InputIndex].Samples.Num())/Inputs[InputIndex].SampleRate);
            TrialStart=FPlatformTime::Seconds();InputRequest.Invalidate();FirstSpeechRequest.Invalidate();Speaker=NAME_None;Clips.Reset();SpeechTexts.Reset();
            FLocalLLMAudioInput Copy=Inputs[InputIndex];Mic->SubmitUtterance(MoveTemp(Copy),false);
            if(Mic->PendingUtteranceRequests.Num()!=1){Test->AddError(TEXT("Recorded audio was not submitted through microphone boundary"));return Finish();}
            InputRequest=*Mic->PendingUtteranceRequests.CreateConstIterator();Phase=2;
        }
        else if(Phase==2)
        {
            if(!Row->HasField(TEXT("llm_requested_ms"))&&!Router->ActiveDialogueRequests.IsEmpty())Mark(TEXT("llm_requested_ms"));
            if(!Speaker.IsNone())if(auto* C=Router->FindCharacterById(Speaker))
            {
                auto* S=C->GetCharacterSpeechComponent();auto* W=Cast<ULocalLLMPlaybackSoundWave>(S->GetSpeechSoundWave());
                if(Row->HasField(TEXT("first_pcm_queued_ms"))&&W&&W->GetConsumedSampleCount()>0)Mark(TEXT("renderer_first_consumption_ms"));
                if(Row->HasField(TEXT("renderer_first_consumption_ms"))&&!S->IsSpeechSynthesisBusy()&&!S->IsSpeechPlaybackActive()&&!Router->HasPendingReply(C) &&
                    (Trial<2 || Router->GroupConversation.bExchangeIdle))
                {
                    if(Trial>=2)Test->TestEqual(TEXT("Spoken direct address chooses the named NPC across quiet boundary"),Speaker,
                        FName(Trial%2==0?TEXT("Taro"):TEXT("Ada")));
                    Mark(TEXT("reply_drained_ms"));Row->SetArrayField(TEXT("clips"),Clips);Rows.Add(MakeShared<FJsonValueObject>(Row));Row.Reset();
                    if(Trial!=2)Router->StopGroupConversation();++Trial;Phase=1;IdleSince=Now;
                }
            }
            if(Now-TrialStart>45){Test->AddError(TEXT("No complete spoken response within 45 seconds"));return Finish();}
        }
        return false;
    }
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMPipelineLatencyTest,"LocalMultimodalLLM.Live.PipelineLatency",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMPipelineLatencyTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunPipelineLatency"))){AddInfo(TEXT("Skipped opt-in recorded-input pipeline probe"));return true;}
    ADD_LATENT_AUTOMATION_COMMAND(FLocalLLMPipelineLatencyCommand(this));return true;
}
#endif
