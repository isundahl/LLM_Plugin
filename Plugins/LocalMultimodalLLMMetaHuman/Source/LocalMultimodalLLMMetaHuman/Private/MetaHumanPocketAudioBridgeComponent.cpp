#include "MetaHumanPocketAudioBridgeComponent.h"

#include "LocalLLMTextToSpeechComponent.h"
#include "LocalMultimodalLLMModule.h"
#include "MetaHumanAudioBaseLiveLinkSubject.h"
#include "MetaHumanAudioBaseLiveLinkSubjectSettings.h"
#include "MetaHumanLocalLiveLinkSource.h"

#include "Features/IModularFeatures.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequenceBase.h"
#include "Animation/AnimationAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/PlatformProcess.h"
#include "ILiveLinkClient.h"
#include "Containers/Queue.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogMetaHumanPocketBridge, Log, All);

class FMetaHumanPocketAudioSubject final : public FMetaHumanAudioBaseLiveLinkSubject
{
public:
    FMetaHumanPocketAudioSubject(ILiveLinkClient* Client, const FGuid& SourceGuid,
        const FName& SubjectName, UMetaHumanAudioBaseLiveLinkSubjectSettings* Settings)
        : FMetaHumanAudioBaseLiveLinkSubject(Client, SourceGuid, SubjectName, Settings)
    {
    }

    bool PushPCM(const FLocalLLMAudioChunk& Audio)
    {
        if (!Audio.IsValid()) return false;
        PendingAudio.Enqueue(Audio);
        return true;
    }

    void ResetPCM()
    {
        bResetRequested.Store(true);
    }

protected:
    virtual void MediaSamplerMain() override
    {
        // Pocket can synthesize many chunks in one game-thread burst. Epic's audio source
        // deliberately keeps only the newest queued sample, so feed it at media cadence.
        while (IsRunning())
        {
            if (bResetRequested.Exchange(false))
            {
                FLocalLLMAudioChunk Discarded;
                while (PendingAudio.Dequeue(Discarded))
                {
                }
            }
            FLocalLLMAudioChunk Audio;
            if (!PendingAudio.Dequeue(Audio))
            {
                FPlatformProcess::SleepNoStats(0.001f);
                continue;
            }

            FAudioSample Sample;
            Sample.NumChannels = Audio.NumChannels;
            Sample.SampleRate = Audio.SampleRate;
            Sample.NumSamples = Audio.Samples.Num() / Audio.NumChannels;
            Sample.Data = MoveTemp(Audio.Samples);
            GetSampleTime(FFrameRate(60, 1), Sample.Time, Sample.TimeSource);
            const float Duration = static_cast<float>(Sample.NumSamples) /
                FMath::Max(1, Sample.SampleRate);
            AddAudioSample(MoveTemp(Sample));
            FPlatformProcess::SleepNoStats(FMath::Clamp(Duration, 0.001f, 0.1f));
        }
    }

private:
    TQueue<FLocalLLMAudioChunk, EQueueMode::Mpsc> PendingAudio;
    TAtomic<bool> bResetRequested{false};
};

class FMetaHumanPocketLiveLinkSource final : public FMetaHumanLocalLiveLinkSource
{
public:
    virtual FText GetSourceType() const override
    {
        return NSLOCTEXT("LocalMultimodalLLMMetaHuman", "PocketMetaHumanSource", "Local LLM PCM (MetaHuman Audio)");
    }

    bool PushPCM(const FLocalLLMAudioChunk& Audio)
    {
        return Subject.IsValid() && Subject->PushPCM(Audio);
    }

    void ResetPCM()
    {
        if (Subject.IsValid()) Subject->ResetPCM();
    }

protected:
    virtual TSharedPtr<FMetaHumanLocalLiveLinkSubject> CreateSubject(
        const FName& InSubjectName, UMetaHumanLocalLiveLinkSubjectSettings* InSubjectSettings) override
    {
        TSharedPtr<FMetaHumanPocketAudioSubject> NewSubject =
            MakeShared<FMetaHumanPocketAudioSubject>(LiveLinkClient, SourceGuid, InSubjectName,
                CastChecked<UMetaHumanAudioBaseLiveLinkSubjectSettings>(InSubjectSettings));
        Subject = NewSubject;
        return NewSubject;
    }

private:
    TSharedPtr<FMetaHumanPocketAudioSubject> Subject;
};

UMetaHumanPocketAudioBridgeComponent::UMetaHumanPocketAudioBridgeComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
    TextToSpeechConfig.Provider = TEXT("pocket-tts");
    TextToSpeechConfig.ModelPath =
        TEXT("Models/PocketTTS/english_18m_refl_2026-10");
    TextToSpeechConfig.SpeakerReferencePath =
        TEXT("Plugin:/Content/LocalMultimodalLLM/Voices/pocket-caro-davy.wav");
    TextToSpeechConfig.VoiceId = TEXT("pocket-caro-davy");
    TextToSpeechConfig.ChunkMilliseconds = 20;
    TextToSpeechConfig.QualitySteps = 2;
}

UMetaHumanPocketAudioBridgeComponent* UMetaHumanPocketAudioBridgeComponent::AddRuntimeMetaHumanBridge(
    AActor* Owner, FName LiveLinkSubjectName, FName CharacterId,
    TSubclassOf<UMetaHumanPocketAudioBridgeComponent> BridgeClass)
{
    if (!IsValid(Owner) || Owner->IsActorBeingDestroyed() || LiveLinkSubjectName.IsNone() ||
        CharacterId.IsNone() || Owner->FindComponentByClass<UMetaHumanPocketAudioBridgeComponent>())
    {
        return nullptr;
    }

    UClass* BaseClass = StaticClass();
    UClass* Class = BridgeClass ? BridgeClass.Get() : BaseClass;
    if (Class->HasAnyClassFlags(CLASS_Abstract)) return nullptr;

    // A runtime owner may have already begun play. Set names and defaults before
    // FinishAddComponent registers the component and dispatches BeginPlay.
    auto* Bridge = Cast<UMetaHumanPocketAudioBridgeComponent>(
        Owner->AddComponentByClass(Class, true, FTransform::Identity, true));
    if (!Bridge) return nullptr;
    Bridge->LiveLinkSubjectName = LiveLinkSubjectName;
    Bridge->CharacterId = CharacterId;
    if (Class == BaseClass)
    {
        Bridge->bConfigureBundledBodyIdle = false;
        Bridge->bApplyTextToSpeechConfig = false;
        Bridge->bInitializeTextToSpeechOnBeginPlay = false;
    }
    Owner->FinishAddComponent(Bridge, true, FTransform::Identity);
    return Bridge;
}

void UMetaHumanPocketAudioBridgeComponent::BeginPlay()
{
    Super::BeginPlay();
#if !NO_LOGGING
    LogMetaHumanPocketBridge.SetVerbosity(GetLocalLLMConfiguredLogVerbosity());
#endif
    if (bConfigureBundledBodyIdle) InitializeMetaHumanBodyIdle();
    if (bInitializeOnBeginPlay) InitializeMetaHumanAudioBridge();
    if (bInitializeTextToSpeechOnBeginPlay && ResolveTextToSpeechComponent())
    {
        TextToSpeechComponent->InitializeTextToSpeech();
    }
}

bool UMetaHumanPocketAudioBridgeComponent::InitializeMetaHumanBodyIdle()
{
    if (IsValid(BodyIdleSource)) return true;
    AActor* Owner = GetOwner();
    if (!IsValid(Owner) || !Owner->GetRootComponent())
    {
        UE_LOG(LogMetaHumanPocketBridge, Warning,
            TEXT("Could not configure body idle: the bridge has no valid owner/root component"));
        return false;
    }

    USkeletalMeshComponent* Body = nullptr;
    TArray<USkeletalMeshComponent*> SkeletalMeshes;
    Owner->GetComponents(SkeletalMeshes);
    for (USkeletalMeshComponent* Mesh : SkeletalMeshes)
    {
        if (IsValid(Mesh) && Mesh->GetName().Equals(TEXT("Body")))
        {
            Body = Mesh;
            break;
        }
    }
    if (!Body || !Body->GetSkeletalMeshAsset())
    {
        UE_LOG(LogMetaHumanPocketBridge, Warning,
            TEXT("Could not configure body idle for %s: no skeletal mesh component named 'Body' with a mesh asset was found. "
                 "Disable Configure Bundled Body Idle when another animation system owns the body."),
            *GetNameSafe(Owner));
        return false;
    }

    const bool bHasSourceMeshOverride = !BodyIdleSourceMesh.IsNull();
    USkeletalMesh* SourceMesh = BodyIdleSourceMesh.LoadSynchronous();
    if (!SourceMesh && !bHasSourceMeshOverride)
    {
        SourceMesh = LoadObject<USkeletalMesh>(nullptr,
            TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
    }

    const bool bHasIdleOverride = !BodyIdleAnimation.IsNull();
    UAnimationAsset* IdleAnimation = BodyIdleAnimation.LoadSynchronous();
    if (!IdleAnimation && !bHasIdleOverride)
    {
        IdleAnimation = LoadObject<UAnimationAsset>(nullptr,
            TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
    }

    const bool bFemaleBody = Body->GetSkeletalMeshAsset()->GetName().StartsWith(TEXT("f_"));
    const bool bHasRetargetOverride = !BodyIdleRetargetAnimInstanceClass.IsNull();
    UClass* RetargetClass = BodyIdleRetargetAnimInstanceClass.LoadSynchronous();
    const TCHAR* DefaultRetargetPath = bFemaleBody
        ? TEXT("/Game/MetaHumans/Common/Common/Animation/Retargeting/ABP_MetaHuman_f_med_nrw_Retargeting.ABP_MetaHuman_f_med_nrw_Retargeting_C")
        : TEXT("/Game/MetaHumans/Common/Common/Animation/Retargeting/ABP_MetaHuman_m_med_nrw_Retargeting.ABP_MetaHuman_m_med_nrw_Retargeting_C");
    if (!RetargetClass && !bHasRetargetOverride)
    {
        RetargetClass = LoadClass<UAnimInstance>(nullptr, DefaultRetargetPath);
    }

    if (!SourceMesh)
    {
        UE_LOG(LogMetaHumanPocketBridge, Warning,
            TEXT("Could not configure body idle for %s: %s source skeletal mesh could not be loaded%s"),
            *GetNameSafe(Owner),
            bHasSourceMeshOverride ? TEXT("the configured") : TEXT("the default SKM_Manny_Simple"),
            bHasSourceMeshOverride ? *FString::Printf(TEXT(" (%s)"), *BodyIdleSourceMesh.ToSoftObjectPath().ToString()) : TEXT(""));
        return false;
    }
    if (!IdleAnimation)
    {
        UE_LOG(LogMetaHumanPocketBridge, Warning,
            TEXT("Could not configure body idle for %s: %s idle animation could not be loaded%s"),
            *GetNameSafe(Owner), bHasIdleOverride ? TEXT("the configured") : TEXT("the default MM_Idle"),
            bHasIdleOverride ? *FString::Printf(TEXT(" (%s)"), *BodyIdleAnimation.ToSoftObjectPath().ToString()) : TEXT(""));
        return false;
    }
    if (!RetargetClass)
    {
        UE_LOG(LogMetaHumanPocketBridge, Warning,
            TEXT("Could not configure body idle for %s (body mesh %s): %s retarget AnimBP could not be loaded (%s). "
                 "Assign Body Idle Retarget Anim Instance Class for this MetaHuman body type, or disable Configure Bundled Body Idle."),
            *GetNameSafe(Owner), *Body->GetSkeletalMeshAsset()->GetName(),
            bHasRetargetOverride ? TEXT("the configured") : TEXT("the walkthrough medium/narrow"),
            bHasRetargetOverride
                ? *BodyIdleRetargetAnimInstanceClass.ToSoftObjectPath().ToString()
                : DefaultRetargetPath);
        return false;
    }

    BodyIdleSource = NewObject<USkeletalMeshComponent>(Owner,
        MakeUniqueObjectName(Owner, USkeletalMeshComponent::StaticClass(), TEXT("LLM_BodyIdleSource")),
        RF_Transient);
    if (!BodyIdleSource) return false;
    BodyIdleSource->SetupAttachment(Owner->GetRootComponent());
    BodyIdleSource->SetSkeletalMeshAsset(SourceMesh);
    BodyIdleSource->SetVisibility(false, true);
    BodyIdleSource->SetHiddenInGame(true, true);
    BodyIdleSource->SetCastShadow(false);
    BodyIdleSource->VisibilityBasedAnimTickOption =
        EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Owner->AddInstanceComponent(BodyIdleSource);
    BodyIdleSource->RegisterComponent();
    BodyIdleSource->SetAnimationMode(EAnimationMode::AnimationSingleNode);
    BodyIdleSource->SetAnimation(IdleAnimation);
    BodyIdleSource->SetPlayRate(FMath::FRandRange(0.94f, 1.04f));
    BodyIdleSource->Play(true);
    if (const UAnimSequenceBase* IdleSequence = Cast<UAnimSequenceBase>(IdleAnimation))
    {
        BodyIdleSource->SetPosition(
            FMath::FRandRange(0.0f, FMath::Max(0.0f, IdleSequence->GetPlayLength())), false);
    }
    BodyIdleSource->SetComponentTickEnabled(true);
    BodyIdleSource->Activate(true);

    Body->AttachToComponent(BodyIdleSource, FAttachmentTransformRules::KeepRelativeTransform);
    Body->SetAnimationMode(EAnimationMode::AnimationBlueprint);
    Body->SetAnimInstanceClass(RetargetClass);
    Body->VisibilityBasedAnimTickOption =
        EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Body->AddTickPrerequisiteComponent(BodyIdleSource);

    UE_LOG(LogMetaHumanPocketBridge, Display,
        TEXT("Configured body idle for %s: body=%s, source mesh=%s, animation=%s, retarget AnimBP=%s%s"),
        *Owner->GetName(), *Body->GetSkeletalMeshAsset()->GetPathName(),
        *SourceMesh->GetPathName(), *IdleAnimation->GetPathName(), *RetargetClass->GetPathName(),
        bHasRetargetOverride ? TEXT(" (override)") : TEXT(" (walkthrough default)"));
    return true;
}

void UMetaHumanPocketAudioBridgeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    ShutdownBridge();
    Super::EndPlay(EndPlayReason);
}

bool UMetaHumanPocketAudioBridgeComponent::ResolveTextToSpeechComponent()
{
    if (IsValid(TextToSpeechComponent)) return true;

    AActor* Owner = GetOwner();
    if (!Owner) return false;
    TextToSpeechComponent = Owner->FindComponentByClass<ULocalLLMTextToSpeechComponent>();
    if (!TextToSpeechComponent)
    {
        TextToSpeechComponent = NewObject<ULocalLLMTextToSpeechComponent>(Owner,
            TEXT("LocalLLMTextToSpeech"), RF_Transient);
        if (TextToSpeechComponent)
        {
            Owner->AddInstanceComponent(TextToSpeechComponent);
            TextToSpeechComponent->RegisterComponent();
        }
    }
    if (IsValid(TextToSpeechComponent) && bApplyTextToSpeechConfig)
    {
        TextToSpeechComponent->Config = TextToSpeechConfig;
    }
    if (IsValid(TextToSpeechComponent) && bSynchronizePlaybackWithFace)
    {
        // The bridge owns playback timing so the independently calibrated audio delay is honored.
        TextToSpeechComponent->bAutoPlayAudio = false;
    }
    return IsValid(TextToSpeechComponent);
}

bool UMetaHumanPocketAudioBridgeComponent::InitializeMetaHumanAudioBridge()
{
    if (IsBridgeReady()) return true;
    if (LiveLinkSubjectName.IsNone())
    {
        OnBridgeStateChanged.Broadcast(false, TEXT("Live Link subject name is empty"));
        return false;
    }
    if (!IModularFeatures::Get().IsModularFeatureAvailable(ILiveLinkClient::ModularFeatureName))
    {
        OnBridgeStateChanged.Broadcast(false, TEXT("Live Link client is unavailable"));
        return false;
    }
    if (!ResolveTextToSpeechComponent())
    {
        OnBridgeStateChanged.Broadcast(false, TEXT("Could not create the text-to-speech component"));
        return false;
    }

    ILiveLinkClient& Client = IModularFeatures::Get().GetModularFeature<ILiveLinkClient>(
        ILiveLinkClient::ModularFeatureName);
    LiveLinkSource = MakeShared<FMetaHumanPocketLiveLinkSource>();
    LiveLinkSourceGuid = Client.AddSource(LiveLinkSource);
    if (!LiveLinkSourceGuid.IsValid())
    {
        LiveLinkSource.Reset();
        OnBridgeStateChanged.Broadcast(false, TEXT("Failed to register the MetaHuman Live Link source"));
        return false;
    }

    UMetaHumanAudioBaseLiveLinkSubjectSettings* Settings =
        NewObject<UMetaHumanAudioBaseLiveLinkSubjectSettings>();
    Settings->Lookahead = FMath::Clamp(SolverLookaheadMilliseconds, 80, 240);
    Settings->Setup();
    const FLiveLinkSubjectKey SubjectKey = LiveLinkSource->RequestSubjectCreation(
        LiveLinkSubjectName.ToString(), Settings);
    if (!SubjectKey.Source.IsValid())
    {
        Client.RemoveSource(LiveLinkSourceGuid);
        LiveLinkSource.Reset();
        LiveLinkSourceGuid.Invalidate();
        OnBridgeStateChanged.Broadcast(false, TEXT("Failed to create the MetaHuman audio subject"));
        return false;
    }

    if (!bBoundToTextToSpeech)
    {
        TextToSpeechComponent->OnTextToSpeechEvent.AddDynamic(
            this, &UMetaHumanPocketAudioBridgeComponent::HandleTextToSpeechEvent);
        bBoundToTextToSpeech = true;
    }

    const FString Message = FString::Printf(TEXT("Streaming PCM to Live Link subject '%s'"),
        *LiveLinkSubjectName.ToString());
    UE_LOG(LogMetaHumanPocketBridge, Display, TEXT("%s"), *Message);
    OnBridgeStateChanged.Broadcast(true, Message);
    WarmupFaceSolver();
    return true;
}

FGuid UMetaHumanPocketAudioBridgeComponent::Speak(
    const FString& Text, const FString& VoiceId, const float SpeakingRate)
{
    if (!InitializeMetaHumanAudioBridge() || Text.TrimStartAndEnd().IsEmpty()) return {};
    FLocalLLMTextToSpeechRequest Request;
    Request.Text = Text;
    Request.VoiceId = VoiceId;
    Request.SpeakingRate = FMath::Clamp(SpeakingRate, 0.25f, 4.0f);
    return TextToSpeechComponent->SynthesizeSpeech(Request, FGuid::NewGuid(), CharacterId);
}

bool UMetaHumanPocketAudioBridgeComponent::PrewarmVoice()
{
    return ResolveTextToSpeechComponent() && TextToSpeechComponent->PrewarmVoice(CharacterId);
}

bool UMetaHumanPocketAudioBridgeComponent::QueueSpeech(
    const FString& Text, const FGuid SessionId, const FString& VoiceId, const float SpeakingRate)
{
    if (!InitializeMetaHumanAudioBridge() || Text.TrimStartAndEnd().IsEmpty()) return false;
    FLocalLLMTextToSpeechRequest Request;
    Request.Text = Text;
    Request.VoiceId = VoiceId;
    Request.SpeakingRate = FMath::Clamp(SpeakingRate, 0.25f, 4.0f);
    return TextToSpeechComponent->QueueSpeech(Request, SessionId, CharacterId);
}

bool UMetaHumanPocketAudioBridgeComponent::PushAudioChunk(const FLocalLLMAudioChunk& Audio)
{
    return InitializeMetaHumanAudioBridge() && LiveLinkSource->PushPCM(Audio);
}

bool UMetaHumanPocketAudioBridgeComponent::IsBridgeReady() const
{
    return LiveLinkSource.IsValid() && LiveLinkSourceGuid.IsValid();
}

bool UMetaHumanPocketAudioBridgeComponent::IsTextToSpeechReady() const
{
    return IsValid(TextToSpeechComponent) && TextToSpeechComponent->IsTextToSpeechReady();
}

void UMetaHumanPocketAudioBridgeComponent::HandleTextToSpeechEvent(const FLocalLLMEvent& Event)
{
    if (Event.Type == ELocalLLMEventType::TextToSpeechInitializing)
    {
        const FString Message = FString::Printf(TEXT("Loading voice provider for %s..."),
            *CharacterId.ToString());
        UE_LOG(LogMetaHumanPocketBridge, Display, TEXT("%s"), *Message);
        OnVoiceStateChanged.Broadcast(CharacterId, false, Message);
    }
    else if (Event.Type == ELocalLLMEventType::TextToSpeechReady)
    {
        const FString Message = FString::Printf(TEXT("Voice provider ready for %s"),
            *CharacterId.ToString());
        UE_LOG(LogMetaHumanPocketBridge, Display, TEXT("%s"), *Message);
        OnVoiceStateChanged.Broadcast(CharacterId, true, Message);
    }
    else if (Event.Type == ELocalLLMEventType::TextToSpeechStarted)
    {
        // A provider may emit one sentence as a batch and begin the next queued sentence
        // before the face-lookahead timer releases that batch. Preserve playback state
        // across that queue boundary or the preceding sentence is silently discarded.
        ResetSpeechTelemetry(!bSpeaking);
        SpeechStartedAt = FPlatformTime::Seconds();
        UE_LOG(LogMetaHumanPocketBridge, Display,
            TEXT("TTS started for %s -> %s (solver lookahead %d ms, audible delay %d ms)"),
            *CharacterId.ToString(), *LiveLinkSubjectName.ToString(),
            SolverLookaheadMilliseconds, AudiblePlaybackDelayMilliseconds);
        if (!bSpeaking)
        {
            bSpeaking = true;
            OnSpeakingStateChanged.Broadcast(true);
        }
        if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PlaybackCompletionTimer);
    }
    else if (Event.Type == ELocalLLMEventType::TextToSpeechChunk && Event.Audio.IsValid())
    {
        if (!bAudibleSpeaking)
        {
            bAudibleSpeaking = true;
            OnCharacterSpeakingStateChanged.Broadcast(CharacterId, true);
        }
        const bool bFirstFacePcm = FaceChunkCount == 0;
        const int32 FaceFrameSamples = FMath::Max(1,
            Event.Audio.SampleRate * FMath::Max(1, Event.Audio.NumChannels) / 50);
        const int32 FaceFramesThisChunk = FMath::DivideAndRoundUp(
            Event.Audio.Samples.Num(), FaceFrameSamples);
        FaceChunkCount += FaceFramesThisChunk;
        if (bFirstFacePcm) FirstFaceChunkAt = FPlatformTime::Seconds();
        FaceSampleCount += Event.Audio.Samples.Num() / FMath::Max(1, Event.Audio.NumChannels);
        for (const float Sample : Event.Audio.Samples)
        {
            AudioPeak = FMath::Max(AudioPeak, FMath::Abs(Sample));
            AudioSumSquares += static_cast<double>(Sample) * Sample;
        }
        AudioValueCount += Event.Audio.Samples.Num();
        bool bFacePcmAccepted = LiveLinkSource.IsValid();
        for (int32 Offset = 0; bFacePcmAccepted && Offset < Event.Audio.Samples.Num();
            Offset += FaceFrameSamples)
        {
            FLocalLLMAudioChunk FaceFrame;
            FaceFrame.SampleRate = Event.Audio.SampleRate;
            FaceFrame.NumChannels = Event.Audio.NumChannels;
            FaceFrame.SequenceNumber = Event.Audio.SequenceNumber * 1000 + Offset / FaceFrameSamples;
            FaceFrame.Samples.Append(Event.Audio.Samples.GetData() + Offset,
                FMath::Min(FaceFrameSamples, Event.Audio.Samples.Num() - Offset));
            bFacePcmAccepted = LiveLinkSource->PushPCM(FaceFrame);
        }
        if (!bFacePcmAccepted)
        {
            UE_LOG(LogMetaHumanPocketBridge, Warning,
                TEXT("Dropped a TTS PCM chunk because the MetaHuman subject is not ready"));
        }
        if (Event.Audio.SequenceNumber == 0 || FaceChunkCount % 50 < FaceFramesThisChunk)
        {
            UE_LOG(LogMetaHumanPocketBridge, Display,
                TEXT("Face PCM %s: frames=%d source_sequence=%d source_samples=%d rate=%d"),
                *CharacterId.ToString(), FaceChunkCount, Event.Audio.SequenceNumber,
                Event.Audio.Samples.Num(), Event.Audio.SampleRate);
        }

        if (bSynchronizePlaybackWithFace)
        {
            if (bPlaybackReleased)
            {
                TextToSpeechComponent->PlayAudioChunkForRequest(Event.Audio, Event.RequestId);
            }
            else
            {
                PendingPlaybackChunks.Add(Event.Audio);
                PendingPlaybackRequestIds.Add(Event.RequestId);
                PendingPlaybackSeconds += static_cast<double>(Event.Audio.Samples.Num()) /
                    (Event.Audio.SampleRate * FMath::Max(1, Event.Audio.NumChannels));
                // Queued duration is not processed duration. NeuTTS can publish 500 ms of
                // model output as twenty-five 20 ms callbacks in one game-thread burst.
                // The solver lookahead configures facial analysis, while this separate delay
                // calibrates audible PCM against the rendered face. Keeping them coupled made
                // the demo's lips lead the voice on the tested MetaHuman pipeline.
                if (AudiblePlaybackDelayMilliseconds <= 0)
                {
                    ReleaseDelayedPlayback();
                }
                else if (GetWorld() &&
                    !GetWorld()->GetTimerManager().IsTimerActive(PlaybackDelayTimer))
                {
                    GetWorld()->GetTimerManager().SetTimer(PlaybackDelayTimer, this,
                        &UMetaHumanPocketAudioBridgeComponent::ReleaseDelayedPlayback,
                        AudiblePlaybackDelayMilliseconds / 1000.0f, false);
                }
            }
        }
    }
    else if (Event.Type == ELocalLLMEventType::TextToSpeechCompleted)
    {
        const double Elapsed = SpeechStartedAt > 0.0 ? FPlatformTime::Seconds() - SpeechStartedAt : 0.0;
        const double AudioSeconds = Event.Audio.SampleRate > 0
            ? static_cast<double>(FaceSampleCount) / Event.Audio.SampleRate : 0.0;
        const double AudioRms = AudioValueCount > 0
            ? FMath::Sqrt(AudioSumSquares / AudioValueCount) : 0.0;
        const double PeakDbfs = AudioPeak > UE_SMALL_NUMBER
            ? 20.0 * FMath::LogX(10.0, AudioPeak) : -120.0;
        const double RmsDbfs = AudioRms > UE_SMALL_NUMBER
            ? 20.0 * FMath::LogX(10.0, AudioRms) : -120.0;
        UE_LOG(LogMetaHumanPocketBridge, Display,
            TEXT("TTS completed for %s: %d face chunks, %.2f s PCM, %.2f s wall time, peak %.1f dBFS, RMS %.1f dBFS"),
            *CharacterId.ToString(), FaceChunkCount, AudioSeconds, Elapsed, PeakDbfs, RmsDbfs);
        if (GetWorld())
        {
            GetWorld()->GetTimerManager().SetTimer(PlaybackCompletionTimer, this,
                &UMetaHumanPocketAudioBridgeComponent::PollForPlaybackCompletion, 0.05f, true);
        }
    }
    else if (Event.Type == ELocalLLMEventType::TextToSpeechCancelled ||
        Event.Type == ELocalLLMEventType::Error)
    {
        const FString Message = FString::Printf(
            TEXT("TTS %s for %s: %s (face_chunks=%d pending_playback_chunks=%d)"),
            Event.Type == ELocalLLMEventType::Error ? TEXT("error") : TEXT("cancelled"),
            *CharacterId.ToString(), *Event.Text, FaceChunkCount, PendingPlaybackChunks.Num());
        if (Event.Type == ELocalLLMEventType::Error)
        {
            UE_LOG(LogMetaHumanPocketBridge, Warning, TEXT("%s"), *Message);
        }
        else
        {
            UE_LOG(LogMetaHumanPocketBridge, Display, TEXT("%s"), *Message);
        }
        // Do not continue a later sentence after a failed segment. Audible playback is
        // already flushed by the TTS component; discard queued face PCM as well so the
        // MetaHuman cannot silently mime audio that will never be heard.
        if (IsValid(TextToSpeechComponent)) TextToSpeechComponent->ClearQueuedSpeech();
        if (LiveLinkSource.IsValid()) LiveLinkSource->ResetPCM();
        if (bSpeaking)
        {
            bSpeaking = false;
            OnSpeakingStateChanged.Broadcast(false);
        }
        if (bAudibleSpeaking)
        {
            bAudibleSpeaking = false;
            OnCharacterSpeakingStateChanged.Broadcast(CharacterId, false);
        }
        ResetSpeechTelemetry();
    }
}

void UMetaHumanPocketAudioBridgeComponent::ReleaseDelayedPlayback()
{
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PlaybackDelayTimer);
    bPlaybackReleased = true;
    int32 AcceptedChunks = 0;
    if (IsValid(TextToSpeechComponent))
    {
        for (int32 Index = 0; Index < PendingPlaybackChunks.Num(); ++Index)
            AcceptedChunks += TextToSpeechComponent->PlayAudioChunkForRequest(
                MoveTemp(PendingPlaybackChunks[Index]), PendingPlaybackRequestIds[Index]) ? 1 : 0;
    }
    UE_LOG(LogMetaHumanPocketBridge, Display,
        TEXT("Released %d/%d playback chunks for %s after %.0f ms (%d ms audible delay requested)"),
        AcceptedChunks, PendingPlaybackChunks.Num(), *CharacterId.ToString(),
        FirstFaceChunkAt > 0.0 ? (FPlatformTime::Seconds() - FirstFaceChunkAt) * 1000.0 : 0.0,
        AudiblePlaybackDelayMilliseconds);
    PendingPlaybackChunks.Reset();
    PendingPlaybackRequestIds.Reset();
    PendingPlaybackSeconds = 0.0;
}

void UMetaHumanPocketAudioBridgeComponent::PollForPlaybackCompletion()
{
    if (!IsValid(TextToSpeechComponent)) return;
    if (!PendingPlaybackChunks.IsEmpty() ||
        (GetWorld() && GetWorld()->GetTimerManager().IsTimerActive(PlaybackDelayTimer)))
    {
        return;
    }
    if (TextToSpeechComponent->IsSpeechPlaybackActive()) return;
    if (TextToSpeechComponent->IsSpeechSynthesisBusy())
    {
        // The next sentence is still rendering but audible PCM has drained. Its first
        // batch needs a fresh face-lookahead delay instead of immediate playback.
        bPlaybackReleased = false;
        return;
    }
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PlaybackCompletionTimer);
    if (bSpeaking)
    {
        bSpeaking = false;
        OnSpeakingStateChanged.Broadcast(false);
        UE_LOG(LogMetaHumanPocketBridge, Display, TEXT("Speech playback drained for %s"),
            *CharacterId.ToString());
    }
    if (bAudibleSpeaking)
    {
        bAudibleSpeaking = false;
        OnCharacterSpeakingStateChanged.Broadcast(CharacterId, false);
    }
    ResetSpeechTelemetry(true);
}

void UMetaHumanPocketAudioBridgeComponent::WarmupFaceSolver()
{
    if (bFaceSolverWarmed || !LiveLinkSource.IsValid() || FaceSolverWarmupMilliseconds <= 0) return;
    bFaceSolverWarmed = true;
    constexpr int32 SampleRate = 24000;
    constexpr int32 ChunkSamples = 480;
    const int32 ChunkCount = FMath::Max(1, FaceSolverWarmupMilliseconds / 20);
    for (int32 Index = 0; Index < ChunkCount; ++Index)
    {
        FLocalLLMAudioChunk Silence;
        Silence.SampleRate = SampleRate;
        Silence.NumChannels = 1;
        Silence.SequenceNumber = -1 - Index;
        Silence.Samples.Init(0.0f, ChunkSamples);
        LiveLinkSource->PushPCM(Silence);
    }
    UE_LOG(LogMetaHumanPocketBridge, Display,
        TEXT("Queued %d ms neutral PCM warmup for facial subject %s"),
        ChunkCount * 20, *LiveLinkSubjectName.ToString());
}

void UMetaHumanPocketAudioBridgeComponent::ResetSpeechTelemetry(const bool bResetPlaybackState)
{
    if (bResetPlaybackState)
    {
        if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PlaybackDelayTimer);
        PendingPlaybackChunks.Reset();
        PendingPlaybackRequestIds.Reset();
        PendingPlaybackSeconds = 0.0;
        bPlaybackReleased = false;
    }
    FaceChunkCount = 0;
    FaceSampleCount = 0;
    AudioValueCount = 0;
    AudioSumSquares = 0.0;
    AudioPeak = 0.0f;
    SpeechStartedAt = 0.0;
    FirstFaceChunkAt = 0.0;
}

void UMetaHumanPocketAudioBridgeComponent::ShutdownBridge()
{
    ResetSpeechTelemetry();
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PlaybackCompletionTimer);
    if (bBoundToTextToSpeech && IsValid(TextToSpeechComponent))
    {
        TextToSpeechComponent->OnTextToSpeechEvent.RemoveDynamic(
            this, &UMetaHumanPocketAudioBridgeComponent::HandleTextToSpeechEvent);
        bBoundToTextToSpeech = false;
    }
    if (LiveLinkSourceGuid.IsValid() &&
        IModularFeatures::Get().IsModularFeatureAvailable(ILiveLinkClient::ModularFeatureName))
    {
        ILiveLinkClient& Client = IModularFeatures::Get().GetModularFeature<ILiveLinkClient>(
            ILiveLinkClient::ModularFeatureName);
        Client.RemoveSource(LiveLinkSourceGuid);
    }
    LiveLinkSource.Reset();
    LiveLinkSourceGuid.Invalidate();
}
