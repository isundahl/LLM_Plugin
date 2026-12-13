// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMTextToSpeechComponent.h"
#include "Speech/LocalLLMPlaybackSoundWave.h"

#include "Async/Async.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "HAL/CriticalSection.h"
#include "ILocalTextToSpeechBackend.h"
#include "LocalMultimodalLLMModule.h"
#include "Misc/ScopeLock.h"
#include "Speech/LocalLLMSpeechTextUtils.h"
#include "Sound/AudioBus.h"
#include "Sound/SoundWaveProcedural.h"
#include "TimerManager.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/StrongObjectPtr.h"
#endif

namespace
{
bool AreVoiceCatalogsEqual(const TArray<FLocalLLMTextToSpeechVoice>& A,
    const TArray<FLocalLLMTextToSpeechVoice>& B)
{
    if (A.Num() != B.Num()) return false;
    for (int32 Index = 0; Index < A.Num(); ++Index)
    {
        if (A[Index].VoiceId != B[Index].VoiceId ||
            A[Index].DisplayName != B[Index].DisplayName ||
            A[Index].ReferencePath != B[Index].ReferencePath ||
            A[Index].Language != B[Index].Language)
        {
            return false;
        }
    }
    return true;
}
}

struct ULocalLLMTextToSpeechComponent::FImpl
{
    ~FImpl()
    {
        FScopeLock Lock(&BackendMutex);
        if (Backend) Backend->Unload();
    }

    bool EnsureLoaded(const FLocalLLMTextToSpeechConfig& Config, FString& OutError)
    {
        FScopeLock Lock(&BackendMutex);
        const bool bConfigurationChanged = !Backend || ActiveConfig.Provider != Config.Provider ||
            ActiveConfig.ModelPath != Config.ModelPath || ActiveConfig.VoiceId != Config.VoiceId ||
            ActiveConfig.SpeakerReferencePath != Config.SpeakerReferencePath || ActiveConfig.Language != Config.Language ||
            ActiveConfig.OutputSampleRate != Config.OutputSampleRate || ActiveConfig.Threads != Config.Threads ||
            ActiveConfig.bUseGpu != Config.bUseGpu || ActiveConfig.ChunkMilliseconds != Config.ChunkMilliseconds ||
            ActiveConfig.QualitySteps != Config.QualitySteps || ActiveConfig.Seed != Config.Seed ||
            ActiveConfig.SamplingTemperature != Config.SamplingTemperature ||
            ActiveConfig.SamplingTopK != Config.SamplingTopK ||
            !AreVoiceCatalogsEqual(ActiveConfig.Voices, Config.Voices) ||
            !ActiveConfig.SpokenTextReplacements.OrderIndependentCompareEqual(Config.SpokenTextReplacements) ||
            ActiveConfig.MaxReferenceSeconds != Config.MaxReferenceSeconds ||
            ActiveConfig.MaxGeneratedSeconds != Config.MaxGeneratedSeconds;
        if (!bConfigurationChanged) return true;

        ++BackendRevision;
        if (Backend) Backend->Unload();
        Backend = FLocalTextToSpeechBackendRegistry::Create(Config.Provider);
        bReady.Store(false);
        if (!Backend)
        {
            OutError = FString::Printf(TEXT("Text-to-speech provider '%s' is not installed"), *Config.Provider.ToString());
            return false;
        }
        if (!Backend->Load(Config, OutError))
        {
            Backend.Reset();
            return false;
        }
        ActiveConfig = Config;
        {
            FScopeLock VoiceLock(&VoiceStateMutex);
            WarmedVoiceIds.Reset();
        }
        bReady.Store(true);
        return true;
    }

    bool IsVoiceWarmed(const FString& VoiceId)
    {
        FScopeLock Lock(&VoiceStateMutex);
        return WarmedVoiceIds.Contains(VoiceId.ToLower());
    }

    void MarkVoiceWarmed(const FString& VoiceId)
    {
        FScopeLock Lock(&VoiceStateMutex);
        WarmedVoiceIds.Add(VoiceId.ToLower());
    }

    FCriticalSection BackendMutex;
    FCriticalSection VoiceStateMutex;
    TUniquePtr<ILocalTextToSpeechBackend> Backend;
    TSet<FString> WarmedVoiceIds;
    FLocalLLMTextToSpeechConfig ActiveConfig;
    uint64 BackendRevision = 0;
    TAtomic<bool> bCancelRequested{false};
    TAtomic<bool> bBusy{false};
    TAtomic<bool> bReady{false};
};

struct ULocalLLMTextToSpeechComponent::FPrefetchedSentence
{
    FGuid DraftId;
    FGuid SessionId;
    FName CharacterId;
    FLocalLLMTextToSpeechRequest Request;
    bool bApproved = false;
    TAtomic<bool> bCancelled{false};
    uint64 BackendRevision = 0;
    bool bReady = false;
    FLocalTextToSpeechResult Result;
    TArray<FLocalLLMAudioChunk> Chunks;
};

namespace
{
constexpr double PlaybackDrainGraceSeconds = 0.25;

FString GetBundledPocketVoicePath(const FString& VoiceId)
{
    static const TSet<FString> BundledVoiceIds =
    {
        TEXT("pocket-caro-davy"),
        TEXT("pocket-bill-boerst"),
        TEXT("pocket-peter-yearsley"),
        TEXT("pocket-stuart-bell")
    };
    const FString Normalized = VoiceId.ToLower();
    return BundledVoiceIds.Contains(Normalized)
        ? FString::Printf(TEXT("Plugin:/Content/LocalMultimodalLLM/Voices/%s.wav"), *Normalized)
        : FString();
}

bool ResolveVoiceRequest(const FLocalLLMTextToSpeechConfig& Config,
    FLocalLLMTextToSpeechRequest& Request, FString& OutError)
{
    Request.VoiceId.TrimStartAndEndInline();
    Request.SpeakerReferencePath.TrimStartAndEndInline();
    Request.Language.TrimStartAndEndInline();
    if (Request.VoiceId.IsEmpty()) Request.VoiceId = Config.VoiceId;
    if (Request.Language.IsEmpty()) Request.Language = Config.Language;

    if (Request.SpeakerReferencePath.IsEmpty())
    {
        for (const FLocalLLMTextToSpeechVoice& Voice : Config.Voices)
        {
            if (!Voice.VoiceId.Equals(Request.VoiceId, ESearchCase::IgnoreCase)) continue;
            Request.SpeakerReferencePath = Voice.ReferencePath;
            if (!Voice.Language.IsEmpty()) Request.Language = Voice.Language;
            break;
        }
    }
    if (Request.SpeakerReferencePath.IsEmpty() &&
        (Request.VoiceId.IsEmpty() || Request.VoiceId.Equals(Config.VoiceId, ESearchCase::IgnoreCase)))
    {
        Request.SpeakerReferencePath = Config.SpeakerReferencePath;
    }
    if (Request.SpeakerReferencePath.IsEmpty() &&
        Config.Provider == FName(TEXT("pocket-tts")))
    {
        Request.SpeakerReferencePath = GetBundledPocketVoicePath(Request.VoiceId);
    }
    if (Config.Provider == FName(TEXT("pocket-tts")) && Request.SpeakerReferencePath.IsEmpty())
    {
        OutError = FString::Printf(
            TEXT("Pocket TTS voice '%s' has no reference. Add it to Config.Voices or provide SpeakerReferencePath."),
            *Request.VoiceId);
        return false;
    }
    return true;
}

struct FSpeechDurationGuard
{
    double StreamedSeconds = 0.0;
    double MaximumSeconds = 8.0;
    TAtomic<bool> bLimitReached{false};
};

struct FStreamingLoudnessNormalizer
{
    explicit FStreamingLoudnessNormalizer(
        const FLocalLLMTextToSpeechConfig& Config, const bool bSuppressOnsetFade)
        : bEnabled(Config.bNormalizeOutputLoudness)
        , TargetRmsDbfs(FMath::Clamp(Config.TargetOutputRmsDbfs, -40.0f, -12.0f))
        , MaxGainDb(FMath::Clamp(Config.MaxOutputGainDb, 0.0f, 18.0f))
        , MaxAttenuationDb(FMath::Clamp(Config.MaxOutputAttenuationDb, 0.0f, 24.0f))
        , PeakCeiling(FMath::Pow(10.0f, FMath::Clamp(Config.OutputPeakCeilingDbfs, -12.0f, -0.1f) / 20.0f))
        , AdaptationSeconds(FMath::Clamp(Config.LoudnessAdaptationSeconds, 0.05f, 3.0f))
        , FadeInSeconds(bSuppressOnsetFade
            ? 0.0f
            : FMath::Clamp(Config.OutputFadeInMilliseconds, 0, 500) / 1000.0f)
    {
    }

    void Process(FLocalLLMAudioChunk& Chunk)
    {
        if (!Chunk.IsValid())
            return;

        const float ChunkSeconds = static_cast<float>(Chunk.Samples.Num()) /
            FMath::Max(1.0f, static_cast<float>(Chunk.SampleRate * FMath::Max(1, Chunk.NumChannels)));
        if (!bEnabled)
        {
            for (int32 Index = 0; Index < Chunk.Samples.Num(); ++Index)
            {
                const double SampleTime = ProcessedSeconds + static_cast<double>(Index) /
                    FMath::Max(1, Chunk.SampleRate * FMath::Max(1, Chunk.NumChannels));
                const float OnsetGain = FadeInSeconds > 0.0f
                    ? FMath::Clamp(static_cast<float>(SampleTime / FadeInSeconds), 0.0f, 1.0f)
                    : 1.0f;
                Chunk.Samples[Index] *= OnsetGain;
            }
            ProcessedSeconds += ChunkSeconds;
            NormalizedSamples.Append(Chunk.Samples);
            return;
        }

        double SumSquares = 0.0;
        float Peak = 0.0f;
        for (const float Sample : Chunk.Samples)
        {
            SumSquares += static_cast<double>(Sample) * Sample;
            Peak = FMath::Max(Peak, FMath::Abs(Sample));
        }
        const float Rms = FMath::Sqrt(static_cast<float>(SumSquares / FMath::Max(1, Chunk.Samples.Num())));
        const float RmsDbfs = 20.0f * FMath::LogX(10.0f, FMath::Max(Rms, 1.0e-8f));
        RawSumSquares += SumSquares;
        RawSampleCount += Chunk.Samples.Num();
        RawPeak = FMath::Max(RawPeak, Peak);

        // Do not turn codec startup noise, fades, pauses, or nearly empty chunks into
        // audible hiss. NeuTTS can rise from roughly -60 dBFS to full speech within a
        // few frames, so a permissive floor causes a large transient boost.
        const float SpeechFloorDbfs = FMath::Max(TargetRmsDbfs - 18.0f, -50.0f);
        float DesiredGainDb = 0.0f;
        if (RmsDbfs >= SpeechFloorDbfs)
            DesiredGainDb = FMath::Clamp(TargetRmsDbfs - RmsDbfs, -MaxAttenuationDb, MaxGainDb);

        // Begin at unity. Increasing gain is deliberately gradual, while attenuation
        // reacts quickly enough to catch the first real syllable after a quiet onset.
        const float TimeConstant = DesiredGainDb < SmoothedGainDb
            ? FMath::Min(AdaptationSeconds, 0.06f)
            : AdaptationSeconds;
        const float Alpha = 1.0f - FMath::Exp(-ChunkSeconds / TimeConstant);
        SmoothedGainDb = FMath::Lerp(SmoothedGainDb, DesiredGainDb, Alpha);

        float LinearGain = FMath::Pow(10.0f, SmoothedGainDb / 20.0f);
        if (Peak > 1.0e-6f)
            LinearGain = FMath::Min(LinearGain, PeakCeiling / Peak);
        const float AppliedGainDb = 20.0f * FMath::LogX(10.0f, FMath::Max(LinearGain, 1.0e-8f));
        MinimumAppliedGainDb = FMath::Min(MinimumAppliedGainDb, AppliedGainDb);
        MaximumAppliedGainDb = FMath::Max(MaximumAppliedGainDb, AppliedGainDb);
        if (ProcessedSeconds < 0.5)
        {
            OnsetRawPeak = FMath::Max(OnsetRawPeak, Peak);
            OnsetMaximumGainDb = FMath::Max(OnsetMaximumGainDb, AppliedGainDb);
        }

        // A single gain value per 20 ms frame can introduce discontinuities that sound
        // like crackle. Ramp from the prior frame's applied gain at sample granularity.
        const int32 SampleCount = Chunk.Samples.Num();
        for (int32 Index = 0; Index < SampleCount; ++Index)
        {
            const float T = static_cast<float>(Index + 1) / FMath::Max(1, SampleCount);
            const float SampleGain = FMath::Lerp(PreviousLinearGain, LinearGain, T);
            const double SampleTime = ProcessedSeconds + static_cast<double>(Index) /
                FMath::Max(1, Chunk.SampleRate * FMath::Max(1, Chunk.NumChannels));
            const float OnsetGain = FadeInSeconds > 0.0f
                ? FMath::Clamp(static_cast<float>(SampleTime / FadeInSeconds), 0.0f, 1.0f)
                : 1.0f;
            Chunk.Samples[Index] =
                FMath::Clamp(Chunk.Samples[Index] * SampleGain * OnsetGain, -PeakCeiling, PeakCeiling);
            OutputPeak = FMath::Max(OutputPeak, FMath::Abs(Chunk.Samples[Index]));
        }
        PreviousLinearGain = LinearGain;
        ProcessedSeconds += ChunkSeconds;
        NormalizedSamples.Append(Chunk.Samples);
    }

    FString Describe() const
    {
        const float RawRms = RawSampleCount > 0
            ? FMath::Sqrt(static_cast<float>(RawSumSquares / RawSampleCount)) : 0.0f;
        const auto ToDbfs = [](const float Value)
        {
            return 20.0f * FMath::LogX(10.0f, FMath::Max(Value, 1.0e-8f));
        };
        return FString::Printf(
            TEXT("raw peak %.1f dBFS RMS %.1f dBFS; onset raw peak %.1f dBFS max gain %+.1f dB; ")
            TEXT("output peak %.1f dBFS; gain range %+.1f..%+.1f dB"),
            ToDbfs(RawPeak), ToDbfs(RawRms), ToDbfs(OnsetRawPeak), OnsetMaximumGainDb,
            ToDbfs(OutputPeak), MinimumAppliedGainDb, MaximumAppliedGainDb);
    }

    bool bEnabled = true;
    float TargetRmsDbfs = -24.0f;
    float MaxGainDb = 8.0f;
    float MaxAttenuationDb = 12.0f;
    float PeakCeiling = 0.7079f;
    float AdaptationSeconds = 0.75f;
    float FadeInSeconds = 0.04f;
    float SmoothedGainDb = 0.0f;
    float PreviousLinearGain = 1.0f;
    float MinimumAppliedGainDb = 0.0f;
    float MaximumAppliedGainDb = 0.0f;
    float OnsetMaximumGainDb = 0.0f;
    float RawPeak = 0.0f;
    float OnsetRawPeak = 0.0f;
    float OutputPeak = 0.0f;
    double RawSumSquares = 0.0;
    int64 RawSampleCount = 0;
    double ProcessedSeconds = 0.0;
    TArray<float> NormalizedSamples;
};
}

ULocalLLMTextToSpeechComponent::ULocalLLMTextToSpeechComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    Impl = MakeShared<FImpl, ESPMode::ThreadSafe>();
}

ULocalLLMTextToSpeechComponent::~ULocalLLMTextToSpeechComponent() = default;

void ULocalLLMTextToSpeechComponent::BeginPlay()
{
    Super::BeginPlay();
    if (bInitializeOnBeginPlay) InitializeTextToSpeech();
}

void ULocalLLMTextToSpeechComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CancelSpeechSynthesis();
    DestroyPlaybackObjects();
    Impl.Reset();
    Super::EndPlay(EndPlayReason);
}

void ULocalLLMTextToSpeechComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    UpdatePlaybackReceipts();
    if (!SpeechAudioComponent || !SpeechSoundWave)
    {
        SetComponentTickEnabled(false);
        return;
    }

    const bool bCanQueueMoreAudio = (Impl && Impl->bBusy.Load()) || !QueuedSpeech.IsEmpty();
    const double Now = FPlatformTime::Seconds();
    const bool bEstimatedPcmDrained = EstimatedPlaybackEndAt > 0.0 &&
        Now >= EstimatedPlaybackEndAt + PlaybackDrainGraceSeconds;
    if (!bCanQueueMoreAudio && bEstimatedPcmDrained && PlaybackReceipts.IsEmpty())
    {
        const int32 RemainingBytes = SpeechSoundWave->GetAvailableAudioByteCount();
        SpeechAudioComponent->Stop();
        CastChecked<ULocalLLMPlaybackSoundWave>(SpeechSoundWave)->ResetTrackedAudio();
        bPlaybackNeedsFreshWave = true;
        EstimatedPlaybackEndAt = 0.0;
        SetComponentTickEnabled(false);
        UE_LOG(LogLocalMultimodalLLM, Display,
            TEXT("Procedural TTS playback drained by PCM clock (reported buffered bytes=%d)"),
            RemainingBytes);
        return;
    }

    if (!SpeechAudioComponent->IsPlaying() && !bCanQueueMoreAudio)
    {
        EstimatedPlaybackEndAt = 0.0;
        SetComponentTickEnabled(false);
    }
}

FGuid ULocalLLMTextToSpeechComponent::InitializeTextToSpeech()
{
    if (!Impl || !Config.IsEnabled() || Impl->bBusy.Load())
    {
        BroadcastEvent(ELocalLLMEventType::Error, {}, {}, NAME_None,
            !Config.IsEnabled() ? TEXT("Text-to-speech is disabled or has no provider") : TEXT("Text-to-speech is busy"));
        return {};
    }

    const FGuid RequestId = FGuid::NewGuid();
    ActiveRequestId = RequestId;
    Impl->bBusy.Store(true);
    Impl->bCancelRequested.Store(false);
    BroadcastEvent(ELocalLLMEventType::TextToSpeechInitializing, RequestId, {}, NAME_None,
        FString::Printf(TEXT("Initializing %s"), *Config.Provider.ToString()));

    const TSharedPtr<FImpl, ESPMode::ThreadSafe> SharedImpl = Impl;
    const TWeakObjectPtr<ULocalLLMTextToSpeechComponent> WeakThis(this);
    const FLocalLLMTextToSpeechConfig ConfigCopy = Config;
    Async(EAsyncExecution::ThreadPool, [SharedImpl, WeakThis, ConfigCopy, RequestId]()
    {
        FString Error;
        const bool bLoaded = SharedImpl->EnsureLoaded(ConfigCopy, Error);
        AsyncTask(ENamedThreads::GameThread, [WeakThis, SharedImpl, RequestId, bLoaded, Error = MoveTemp(Error)]()
        {
            if (ULocalLLMTextToSpeechComponent* Self = WeakThis.Get())
            {
                SharedImpl->bBusy.Store(false);
                if (Self->ActiveRequestId == RequestId) Self->ActiveRequestId.Invalidate();
                Self->BroadcastEvent(bLoaded ? ELocalLLMEventType::TextToSpeechReady : ELocalLLMEventType::Error,
                    RequestId, {}, NAME_None, bLoaded ? TEXT("Text-to-speech provider ready") : Error);
                if (bLoaded) Self->DrainPendingPrewarmOrSpeech();
            }
        });
    });
    return RequestId;
}

bool ULocalLLMTextToSpeechComponent::PrewarmVoice(const FName CharacterId)
{
    return PrewarmVoiceById(Config.VoiceId, CharacterId);
}

bool ULocalLLMTextToSpeechComponent::PrewarmVoiceById(const FString& VoiceId, const FName CharacterId)
{
    if (!Impl || !Config.IsEnabled() || !Config.bPrewarmVoiceWhenSelected) return false;
    FLocalLLMTextToSpeechRequest Warmup;
    Warmup.Text = TEXT("Ready.");
    Warmup.VoiceId = VoiceId;
    FString ResolveError;
    if (!ResolveVoiceRequest(Config, Warmup, ResolveError))
    {
        BroadcastEvent(ELocalLLMEventType::Error, {}, {}, CharacterId,
            FString::Printf(TEXT("Voice prewarm failed: %s"), *ResolveError));
        return false;
    }
    const FString EffectiveVoice = Warmup.VoiceId;
    if (Impl->IsVoiceWarmed(EffectiveVoice)) return true;
    if (Impl->bBusy.Load())
    {
        bPendingVoicePrewarm = true;
        PendingPrewarmCharacterId = CharacterId;
        PendingPrewarmVoiceId = EffectiveVoice;
        return true;
    }

    const FGuid RequestId = FGuid::NewGuid();
    ActiveRequestId = RequestId;
    Impl->bBusy.Store(true);
    Impl->bCancelRequested.Store(false);
    const TSharedPtr<FImpl, ESPMode::ThreadSafe> SharedImpl = Impl;
    const TWeakObjectPtr<ULocalLLMTextToSpeechComponent> WeakThis(this);
    const FLocalLLMTextToSpeechConfig ConfigCopy = Config;
    const double PrewarmStartedAt = FPlatformTime::Seconds();
    const uint64 RequestEpoch = SpeechEpoch;
    Async(EAsyncExecution::ThreadPool,
        [SharedImpl, WeakThis, ConfigCopy, Warmup = MoveTemp(Warmup), EffectiveVoice,
            RequestId, CharacterId, PrewarmStartedAt, RequestEpoch]() mutable
    {
        FString Error;
        bool bSuccess = SharedImpl->EnsureLoaded(ConfigCopy, Error);
        if (bSuccess && !SharedImpl->IsVoiceWarmed(EffectiveVoice))
        {
            FScopeLock Lock(&SharedImpl->BackendMutex);
            bSuccess = SharedImpl->Backend->PrewarmVoice(Warmup, Error,
                [SharedImpl]() { return SharedImpl->bCancelRequested.Load(); });
            if (bSuccess) SharedImpl->MarkVoiceWarmed(EffectiveVoice);
        }
        AsyncTask(ENamedThreads::GameThread,
            [WeakThis, SharedImpl, EffectiveVoice, RequestId, CharacterId, PrewarmStartedAt, RequestEpoch,
                bSuccess, Error = MoveTemp(Error)]()
        {
            if (ULocalLLMTextToSpeechComponent* Self = WeakThis.Get())
            {
                SharedImpl->bBusy.Store(false);
                if (Self->ActiveRequestId == RequestId) Self->ActiveRequestId.Invalidate();
                if (Self->SpeechEpoch != RequestEpoch)
                {
                    Self->DrainPendingPrewarmOrSpeech();
                    return;
                }
                if (bSuccess)
                {
                    UE_LOG(LogLocalMultimodalLLM, Display,
                        TEXT("Silently prewarmed TTS voice '%s' for character '%s' in %.0f ms"),
                        *EffectiveVoice, *CharacterId.ToString(),
                        (FPlatformTime::Seconds() - PrewarmStartedAt) * 1000.0);
                    Self->DrainPendingPrewarmOrSpeech();
                }
                else
                {
                    Self->BroadcastEvent(ELocalLLMEventType::Error, RequestId, {}, CharacterId,
                        FString::Printf(TEXT("Voice prewarm failed: %s"), *Error));
                    Self->StartNextQueuedSpeech();
                }
            }
        });
    });
    return true;
}

void ULocalLLMTextToSpeechComponent::PrefetchDialogueSentence(const FGuid& DraftId, const FGuid& SessionId,
    const FName CharacterId, FLocalLLMTextToSpeechRequest Request)
{
    if (!Impl || !Impl->bReady.Load() || Impl->bBusy.Load() || !QueuedSpeech.IsEmpty() || !DraftId.IsValid() ||
        (Config.Provider != TEXT("pocket-tts") && Config.Provider != TEXT("kitten-nano")))
        return;
    Request.Text.TrimStartAndEndInline();
    FString Error;
    if (Request.Text.IsEmpty() || Request.Text.Len() > 96 || !ResolveVoiceRequest(Config, Request, Error)) return;
    DiscardPrefetchedSentence();
    Impl->bCancelRequested.Store(false);
    const auto Candidate = MakeShared<FPrefetchedSentence, ESPMode::ThreadSafe>();
    Candidate->DraftId = DraftId;
    Candidate->SessionId = SessionId;
    Candidate->CharacterId = CharacterId;
    Candidate->Request = MoveTemp(Request);
    PrefetchedSentence = Candidate;
    const auto SharedImpl = Impl;
    const auto ConfigCopy = Config;
    Async(EAsyncExecution::ThreadPool, [SharedImpl, Candidate, ConfigCopy]()
    {
        if (Candidate->bCancelled.Load() || SharedImpl->bBusy.Load() || !SharedImpl->BackendMutex.TryLock()) return;
        struct FUnlock { FCriticalSection& Mutex; ~FUnlock() { Mutex.Unlock(); } } Unlock{SharedImpl->BackendMutex};
        if (Candidate->bCancelled.Load() || SharedImpl->bBusy.Load() || !SharedImpl->Backend ||
            SharedImpl->ActiveConfig.Provider != ConfigCopy.Provider ||
            SharedImpl->ActiveConfig.ModelPath != ConfigCopy.ModelPath) return;
        Candidate->BackendRevision = SharedImpl->BackendRevision;
        FString Error;
        Candidate->bReady = SharedImpl->Backend->Synthesize(Candidate->Request, Candidate->Result, Error,
            [Candidate, SharedImpl]() { return Candidate->bCancelled.Load() || SharedImpl->bCancelRequested.Load(); },
            [Candidate](const FLocalLLMAudioChunk& Chunk)
            {
                if (!Candidate->bCancelled.Load()) Candidate->Chunks.Add(Chunk);
            });
        Candidate->bReady = Candidate->bReady && !Candidate->bCancelled.Load() && Candidate->Result.Audio.IsValid();
    });
}

void ULocalLLMTextToSpeechComponent::ApprovePrefetchedSentence(const FGuid& DraftId, const FString& FinalSegment)
{
    if (!PrefetchedSentence || PrefetchedSentence->DraftId != DraftId) return;
    if (PrefetchedSentence->Request.Text == FinalSegment.TrimStartAndEnd())
        PrefetchedSentence->bApproved = true;
    else DiscardPrefetchedSentence(DraftId);
}

void ULocalLLMTextToSpeechComponent::DiscardPrefetchedSentence(const FGuid& DraftId)
{
    if (!PrefetchedSentence || (DraftId.IsValid() && PrefetchedSentence->DraftId != DraftId)) return;
    PrefetchedSentence->bCancelled.Store(true);
    PrefetchedSentence.Reset();
}

FGuid ULocalLLMTextToSpeechComponent::SynthesizeSpeech(
    FLocalLLMTextToSpeechRequest Request, const FGuid SessionId, const FName CharacterId)
{
    if (!Impl || !Config.IsEnabled() || Request.Text.TrimStartAndEnd().IsEmpty() || Impl->bBusy.Load())
    {
        const FString Error = !Config.IsEnabled() ? TEXT("Text-to-speech is disabled or has no provider") :
            (Request.Text.TrimStartAndEnd().IsEmpty() ? TEXT("Text-to-speech input is empty") : TEXT("Text-to-speech is busy"));
        BroadcastEvent(ELocalLLMEventType::Error, {}, SessionId, CharacterId, Error);
        return {};
    }

    FString ResolveError;
    if (!ResolveVoiceRequest(Config, Request, ResolveError))
    {
        BroadcastEvent(ELocalLLMEventType::Error, {}, SessionId, CharacterId, ResolveError);
        return {};
    }
    TSharedPtr<FPrefetchedSentence, ESPMode::ThreadSafe> Prefetch;
    if (PrefetchedSentence && PrefetchedSentence->bApproved && PrefetchedSentence->SessionId == SessionId &&
        PrefetchedSentence->CharacterId == CharacterId && PrefetchedSentence->Request.Text == Request.Text.TrimStartAndEnd() &&
        PrefetchedSentence->Request.VoiceId == Request.VoiceId && PrefetchedSentence->Request.Language == Request.Language &&
        PrefetchedSentence->Request.SpeakerReferencePath == Request.SpeakerReferencePath &&
        PrefetchedSentence->Request.SpeakingRate == Request.SpeakingRate)
        Prefetch = MoveTemp(PrefetchedSentence);
    else DiscardPrefetchedSentence();

    const FGuid RequestId = FGuid::NewGuid();
    ActiveRequestId = RequestId;
    Impl->bBusy.Store(true);
    Impl->bCancelRequested.Store(false);
    if (bInsertPauseBeforeNextSpeech && Config.InterSegmentPauseMilliseconds > 0)
        RequestsNeedingLeadingPause.Add(RequestId);
    bInsertPauseBeforeNextSpeech = false;
    const FString EffectiveVoice = Request.VoiceId;
    const uint64 RequestEpoch = SpeechEpoch;
    BroadcastEvent(ELocalLLMEventType::TextToSpeechStarted, RequestId, SessionId, CharacterId,
        Request.Text, nullptr, EffectiveVoice);
    ArmSynthesisWatchdog(RequestId, SessionId, CharacterId);

    const TSharedPtr<FImpl, ESPMode::ThreadSafe> SharedImpl = Impl;
    const TWeakObjectPtr<ULocalLLMTextToSpeechComponent> WeakThis(this);
    const FLocalLLMTextToSpeechConfig ConfigCopy = Config;
    const bool bSuppressOnsetFade = bSuppressOnsetFadeForNextSynthesis;
    bSuppressOnsetFadeForNextSynthesis = false;
    const TSharedRef<FSpeechDurationGuard, ESPMode::ThreadSafe> DurationGuard =
        MakeShared<FSpeechDurationGuard, ESPMode::ThreadSafe>();
    const TSharedRef<FStreamingLoudnessNormalizer, ESPMode::ThreadSafe> LoudnessNormalizer =
        MakeShared<FStreamingLoudnessNormalizer, ESPMode::ThreadSafe>(
            ConfigCopy, bSuppressOnsetFade);
    DurationGuard->MaximumSeconds = LocalLLMSpeechTextUtils::SynthesisDurationBudget(
        ConfigCopy.Provider, ConfigCopy.MaxGeneratedSeconds, Request.Text.Len(), Request.SpeakingRate);
    Async(EAsyncExecution::ThreadPool,
        [SharedImpl, WeakThis, ConfigCopy, Request = MoveTemp(Request), RequestId, SessionId, CharacterId,
            EffectiveVoice, DurationGuard, LoudnessNormalizer, RequestEpoch, Prefetch]() mutable
    {
        FString Error;
        FLocalTextToSpeechResult Result;
        bool bSuccess = SharedImpl->EnsureLoaded(ConfigCopy, Error);
        if (bSuccess)
        {
            FScopeLock Lock(&SharedImpl->BackendMutex);
            const auto OnChunk = [SharedImpl, WeakThis, RequestId, SessionId, CharacterId, EffectiveVoice,
                    DurationGuard, LoudnessNormalizer, RequestEpoch](const FLocalLLMAudioChunk& Chunk)
                {
                    const double ChunkSeconds = Chunk.SampleRate > 0
                        ? static_cast<double>(Chunk.Samples.Num()) /
                            (Chunk.SampleRate * FMath::Max(1, Chunk.NumChannels))
                        : 0.0;
                    if (DurationGuard->StreamedSeconds + ChunkSeconds > DurationGuard->MaximumSeconds)
                    {
                        DurationGuard->bLimitReached.Store(true);
                        SharedImpl->bCancelRequested.Store(true);
                        return;
                    }
                    DurationGuard->StreamedSeconds += ChunkSeconds;
                    FLocalLLMAudioChunk OutputChunk = Chunk;
                    LoudnessNormalizer->Process(OutputChunk);
                    AsyncTask(ENamedThreads::GameThread,
                        [WeakThis, RequestId, SessionId, CharacterId, EffectiveVoice, RequestEpoch,
                            Chunk = MoveTemp(OutputChunk)]()
                    {
                        if (ULocalLLMTextToSpeechComponent* Self = WeakThis.Get(); Self && Self->SpeechEpoch == RequestEpoch)
                            Self->BroadcastEvent(ELocalLLMEventType::TextToSpeechChunk, RequestId, SessionId,
                                CharacterId, {}, &Chunk, EffectiveVoice);
                    });
                };
            if (Prefetch && Prefetch->bReady && Prefetch->BackendRevision == SharedImpl->BackendRevision &&
                !SharedImpl->bCancelRequested.Load())
            {
                UE_LOG(LogLocalMultimodalLLM, Verbose, TEXT("Reused approved first-sentence PCM for draft %s"), *Prefetch->DraftId.ToString());
                Result = MoveTemp(Prefetch->Result);
                for (const auto& Chunk : Prefetch->Chunks)
                {
                    if (SharedImpl->bCancelRequested.Load()) break;
                    OnChunk(Chunk);
                }
            }
            else if (!SharedImpl->bCancelRequested.Load())
                bSuccess = SharedImpl->Backend->Synthesize(Request, Result, Error,
                [SharedImpl]() { return SharedImpl->bCancelRequested.Load(); }, OnChunk);
        }

        // Batch-only providers must obey the same audio-duration bound before
        // their final buffer can reach playback or face animation.
        if(bSuccess&&Result.Audio.IsValid()&&static_cast<double>(Result.Audio.Samples.Num())/
            (static_cast<double>(Result.Audio.SampleRate)*FMath::Max(1,Result.Audio.NumChannels))>DurationGuard->MaximumSeconds)
        {
            DurationGuard->bLimitReached.Store(true);
            SharedImpl->bCancelRequested.Store(true);
        }
        const bool bCancelled = SharedImpl->bCancelRequested.Load();
        if (bSuccess && !bCancelled)
        {
            if (ConfigCopy.bNormalizeOutputLoudness)
            {
                UE_LOG(LogLocalMultimodalLLM, Display,
                    TEXT("TTS normalization for provider '%s' voice '%s': %s"),
                    *ConfigCopy.Provider.ToString(), *EffectiveVoice,
                    *LoudnessNormalizer->Describe());
            }
            if (LoudnessNormalizer->NormalizedSamples.Num() == Result.Audio.Samples.Num())
            {
                Result.Audio.Samples = MoveTemp(LoudnessNormalizer->NormalizedSamples);
            }
            else if (LoudnessNormalizer->NormalizedSamples.IsEmpty() && Result.Audio.IsValid())
            {
                FLocalLLMAudioChunk CompleteAudio;
                CompleteAudio.Samples = Result.Audio.Samples;
                CompleteAudio.SampleRate = Result.Audio.SampleRate;
                CompleteAudio.NumChannels = Result.Audio.NumChannels;
                LoudnessNormalizer->Process(CompleteAudio);
                Result.Audio.Samples = MoveTemp(CompleteAudio.Samples);
            }
        }
        if (bSuccess && !bCancelled) SharedImpl->MarkVoiceWarmed(EffectiveVoice);
        AsyncTask(ENamedThreads::GameThread,
            [WeakThis, SharedImpl, RequestId, SessionId, CharacterId, EffectiveVoice, bSuccess, bCancelled, DurationGuard, RequestEpoch,
                Error = MoveTemp(Error), Result = MoveTemp(Result)]() mutable
        {
            if (ULocalLLMTextToSpeechComponent* Self = WeakThis.Get())
            {
                SharedImpl->bBusy.Store(false);
                Self->ClearSynthesisWatchdog(RequestId);
                if (Self->ActiveRequestId == RequestId) Self->ActiveRequestId.Invalidate();
                if (Self->SpeechEpoch != RequestEpoch)
                {
                    Self->DrainPendingPrewarmOrSpeech();
                    return;
                }
                const bool bTimedOut = Self->TimedOutRequests.Remove(RequestId) > 0;
                if (bTimedOut)
                {
                    Self->StopSpeechPlayback();
                    Self->BroadcastEvent(ELocalLLMEventType::Error, RequestId, SessionId, CharacterId,
                        FString::Printf(TEXT("Speech synthesis timed out after %.1f seconds"),
                            Self->Config.SynthesisTimeoutSeconds));
                }
                else if (DurationGuard->bLimitReached.Load())
                {
                    Self->StopSpeechPlayback();
                    Self->BroadcastEvent(ELocalLLMEventType::Error, RequestId, SessionId, CharacterId,
                        FString::Printf(TEXT("Speech synthesis exceeded its %.2f second safety budget and was stopped"),
                            DurationGuard->MaximumSeconds));
                }
                else if (bCancelled)
                {
                    Self->BroadcastEvent(ELocalLLMEventType::TextToSpeechCancelled, RequestId, SessionId,
                        CharacterId, TEXT("Speech synthesis cancelled"), nullptr, EffectiveVoice);
                }
                else if (!bSuccess)
                {
                    Self->BroadcastEvent(ELocalLLMEventType::Error, RequestId, SessionId, CharacterId, Error);
                }
                else
                {
                    FLocalLLMAudioChunk Complete;
                    Complete.Samples = MoveTemp(Result.Audio.Samples);
                    Complete.SampleRate = Result.Audio.SampleRate;
                    Complete.NumChannels = Result.Audio.NumChannels;
                    Complete.SequenceNumber = INDEX_NONE;
                    Self->BroadcastEvent(ELocalLLMEventType::TextToSpeechCompleted, RequestId, SessionId,
                        CharacterId, TEXT("Speech synthesis completed"), &Complete,
                        Result.VoiceId.IsEmpty() ? EffectiveVoice : Result.VoiceId);
                }
                if (!Self->QueuedSpeech.IsEmpty() && bSuccess && !bCancelled)
                    Self->bInsertPauseBeforeNextSpeech = true;
                Self->DrainPendingPrewarmOrSpeech();
            }
        });
    });
    return RequestId;
}

bool ULocalLLMTextToSpeechComponent::QueueSpeech(
    FLocalLLMTextToSpeechRequest Request, const FGuid SessionId, const FName CharacterId)
{
    Request.Text.TrimStartAndEndInline();
    if (!Impl || !Config.IsEnabled() || Request.Text.IsEmpty())
    {
        BroadcastEvent(ELocalLLMEventType::Error, {}, SessionId, CharacterId,
            !Config.IsEnabled() ? TEXT("Text-to-speech is disabled or has no provider") : TEXT("Text-to-speech input is empty"));
        return false;
    }
    const bool bSpeechAlreadyQueuedOrPlaying = Impl->bBusy.Load() || !QueuedSpeech.IsEmpty() ||
        EstimatedPlaybackEndAt > FPlatformTime::Seconds();
    if (bSpeechAlreadyQueuedOrPlaying) bInsertPauseBeforeNextSpeech = true;
    const TArray<FString> Segments = LocalLLMSpeechTextUtils::SplitQueuedSpeech(
        Request.Text, Config.MaxQueuedSegmentCharacters, Config.PreferredQueuedSplitFraction);
    if (Segments.Num() > 1)
    {
        UE_LOG(LogLocalMultimodalLLM, Display,
            TEXT("Split queued TTS text into %d segments (characters=%d limit=%d preferred=%.2f)"),
            Segments.Num(), Request.Text.Len(), Config.MaxQueuedSegmentCharacters,
            Config.PreferredQueuedSplitFraction);
    }
    for (int32 SegmentIndex = 0; SegmentIndex < Segments.Num(); ++SegmentIndex)
    {
        FQueuedSpeechRequest& Queued = QueuedSpeech.AddDefaulted_GetRef();
        Queued.Request = Request;
        Queued.Request.Text = Segments[SegmentIndex];
        Queued.SessionId = SessionId;
        Queued.CharacterId = CharacterId;
        // An anti-click onset belongs at the beginning of a spoken run. Reapplying it
        // to natural clause splits or sentence-stream continuations can swallow the
        // first phoneme, particularly for softer voices such as NeuTTS Emily.
        Queued.bSuppressOnsetFade = bSpeechAlreadyQueuedOrPlaying || SegmentIndex > 0;
    }
    StartNextQueuedSpeech();
    return !Segments.IsEmpty();
}

void ULocalLLMTextToSpeechComponent::ClearQueuedSpeech()
{
    QueuedSpeech.Reset();
    bInsertPauseBeforeNextSpeech = false;
}

void ULocalLLMTextToSpeechComponent::StartNextQueuedSpeech()
{
    if (!Impl || Impl->bBusy.Load() || QueuedSpeech.IsEmpty()) return;
    FQueuedSpeechRequest Next = MoveTemp(QueuedSpeech[0]);
    QueuedSpeech.RemoveAt(0, EAllowShrinking::No);
    bSuppressOnsetFadeForNextSynthesis = Next.bSuppressOnsetFade;
    if (!SynthesizeSpeech(MoveTemp(Next.Request), Next.SessionId, Next.CharacterId).IsValid())
        StartNextQueuedSpeech();
}

void ULocalLLMTextToSpeechComponent::DrainPendingPrewarmOrSpeech()
{
    if (bPendingVoicePrewarm)
    {
        const FName CharacterId = PendingPrewarmCharacterId;
        const FString VoiceId = PendingPrewarmVoiceId;
        bPendingVoicePrewarm = false;
        PendingPrewarmCharacterId = NAME_None;
        PendingPrewarmVoiceId.Reset();
        if (!Impl->IsVoiceWarmed(VoiceId) && PrewarmVoiceById(VoiceId, CharacterId)) return;
    }
    StartNextQueuedSpeech();
}

void ULocalLLMTextToSpeechComponent::CancelSpeechSynthesis()
{
    DiscardPrefetchedSentence();
    UpdatePlaybackReceipts();
    ++SpeechEpoch;
    // Notify animation bridges immediately, even when synthesis has already finished.
    TArray<FPlaybackReceipt> Interrupted = PlaybackReceipts;
    // Facial/device buffers may outlive the renderer receipt or provider job.
    if (Interrupted.IsEmpty() && LatestSpeechContext.RequestId.IsValid())
        Interrupted.Add(LatestSpeechContext);
    LatestSpeechContext = {};
    QueuedSpeech.Reset();
    RequestsNeedingLeadingPause.Reset();
    bPendingVoicePrewarm = false;
    PendingPrewarmCharacterId = NAME_None;
    PendingPrewarmVoiceId.Reset();
    bInsertPauseBeforeNextSpeech = false;
    TimedOutRequests.Reset();
    ClearSynthesisWatchdog(ActiveRequestId);
    if (Impl && Impl->bBusy.Load()) Impl->bCancelRequested.Store(true);
    StopSpeechPlayback();
    for (const FPlaybackReceipt& Receipt : Interrupted)
        BroadcastEvent(ELocalLLMEventType::TextToSpeechCancelled, Receipt.RequestId,
            Receipt.SessionId, Receipt.CharacterId, TEXT("Speech interrupted"));
}

void ULocalLLMTextToSpeechComponent::ArmSynthesisWatchdog(
    const FGuid& RequestId, const FGuid& SessionId, const FName CharacterId)
{
    if (!GetWorld() || Config.SynthesisTimeoutSeconds <= 0.0f) return;
    GetWorld()->GetTimerManager().ClearTimer(SynthesisWatchdogTimer);
    WatchdogRequestId = RequestId;
    WatchdogSessionId = SessionId;
    WatchdogCharacterId = CharacterId;
    GetWorld()->GetTimerManager().SetTimer(SynthesisWatchdogTimer, this,
        &ULocalLLMTextToSpeechComponent::HandleSynthesisWatchdogExpired,
        FMath::Max(5.0f, Config.SynthesisTimeoutSeconds), false);
}

void ULocalLLMTextToSpeechComponent::ClearSynthesisWatchdog(const FGuid& RequestId)
{
    if (RequestId.IsValid() && WatchdogRequestId != RequestId) return;
    if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(SynthesisWatchdogTimer);
    WatchdogRequestId.Invalidate();
    WatchdogSessionId.Invalidate();
    WatchdogCharacterId = NAME_None;
}

void ULocalLLMTextToSpeechComponent::HandleSynthesisWatchdogExpired()
{
    if (!Impl || !WatchdogRequestId.IsValid() || ActiveRequestId != WatchdogRequestId ||
        !Impl->bBusy.Load())
    {
        ClearSynthesisWatchdog(WatchdogRequestId);
        return;
    }

    UE_LOG(LogLocalMultimodalLLM, Error,
        TEXT("Speech synthesis watchdog expired for %s after %.1f seconds; cancelling the stalled request"),
        *WatchdogCharacterId.ToString(), Config.SynthesisTimeoutSeconds);
    TimedOutRequests.Add(WatchdogRequestId);
    QueuedSpeech.Reset();
    bPendingVoicePrewarm = false;
    PendingPrewarmCharacterId = NAME_None;
    PendingPrewarmVoiceId.Reset();
    Impl->bCancelRequested.Store(true);
    StopSpeechPlayback();
}

void ULocalLLMTextToSpeechComponent::StopSpeechPlayback()
{
    bSceneSpeechHeld=false;
    ++SceneSpeechHoldEpoch;
    HeldSceneSpeech.Reset();
    PlaybackReceipts.Reset();
    RequestsWithStreamedAudio.Reset();
    if (SpeechAudioComponent) SpeechAudioComponent->Stop();
    if (SpeechSoundWave) CastChecked<ULocalLLMPlaybackSoundWave>(SpeechSoundWave)->ResetTrackedAudio();
    bPlaybackNeedsFreshWave = true;
    EstimatedPlaybackEndAt = 0.0;
    SetComponentTickEnabled(false);
}

void ULocalLLMTextToSpeechComponent::SetSceneSpeechHeld(bool bHeld)
{
    if(bSceneSpeechHeld==bHeld) return;
    bSceneSpeechHeld=bHeld;
    if(bHeld) return;
    const auto Epoch=SceneSpeechHoldEpoch;
    auto Events=MoveTemp(HeldSceneSpeech);
    for(const auto& E:Events)
    {
        if(SceneSpeechHoldEpoch!=Epoch) break;
        BroadcastEvent(E.Type,E.RequestId,E.SessionId,E.CharacterId,E.Text,&E.Audio,E.VoiceId);
    }
}

bool ULocalLLMTextToSpeechComponent::PlayAudioChunk(FLocalLLMAudioChunk Audio)
{
    return QueuePlaybackAudio(Audio);
}

bool ULocalLLMTextToSpeechComponent::PlayAudioChunkForRequest(FLocalLLMAudioChunk Audio, const FGuid RequestId)
{
    // A stopped stream has no live receipt, so delayed companion PCM cannot resurrect it.
    if (!PlaybackReceipts.ContainsByPredicate([&](const FPlaybackReceipt& R) { return R.RequestId == RequestId; })) return false;
    return QueuePlaybackAudio(Audio, RequestId);
}

void ULocalLLMTextToSpeechComponent::UpdatePlaybackReceipts()
{
    const ULocalLLMPlaybackSoundWave* Wave = Cast<ULocalLLMPlaybackSoundWave>(SpeechSoundWave);
    if (!Wave) return;
    const int64 Consumed = Wave->GetConsumedSampleCount();
    TArray<FPlaybackReceipt> Completed;
    for (int32 Index = 0; Index < PlaybackReceipts.Num();)
    {
        const FPlaybackReceipt& Receipt = PlaybackReceipts[Index];
        if (!Receipt.bSynthesisComplete || Receipt.ExpectedSamples <= 0 ||
            Receipt.QueuedSamples < Receipt.ExpectedSamples || Consumed < Receipt.EndSample)
        {
            ++Index;
            continue;
        }
        Completed.Add(Receipt);
        PlaybackReceipts.RemoveAt(Index);
    }
    for (const FPlaybackReceipt& Receipt : Completed)
        BroadcastEvent(ELocalLLMEventType::TextToSpeechPlaybackCompleted, Receipt.RequestId,
            Receipt.SessionId, Receipt.CharacterId, TEXT("Speech segment consumed by audio renderer"));
}

bool ULocalLLMTextToSpeechComponent::IsTextToSpeechReady() const
{
    return Impl && Impl->bReady.Load();
}

bool ULocalLLMTextToSpeechComponent::IsSpeechSynthesisBusy() const
{
    return Impl && Impl->bBusy.Load();
}

TArray<FName> ULocalLLMTextToSpeechComponent::GetAvailableTextToSpeechProviders() const
{
    return FLocalTextToSpeechBackendRegistry::GetRegisteredProviders();
}

TArray<FString> ULocalLLMTextToSpeechComponent::GetConfiguredVoiceIds() const
{
    TArray<FString> Result;
    if (!Config.VoiceId.IsEmpty()) Result.Add(Config.VoiceId);
    for (const FLocalLLMTextToSpeechVoice& Voice : Config.Voices)
    {
        if (!Voice.VoiceId.IsEmpty() && !Result.ContainsByPredicate(
            [&Voice](const FString& Existing)
            {
                return Existing.Equals(Voice.VoiceId, ESearchCase::IgnoreCase);
            }))
        {
            Result.Add(Voice.VoiceId);
        }
    }
    if (Config.Provider == FName(TEXT("pocket-tts")))
    {
        static const TCHAR* BundledVoiceIds[] =
        {
            TEXT("pocket-caro-davy"), TEXT("pocket-bill-boerst"),
            TEXT("pocket-peter-yearsley"), TEXT("pocket-stuart-bell")
        };
        for (const TCHAR* VoiceId : BundledVoiceIds)
        {
            if (!Result.ContainsByPredicate(
                [VoiceId](const FString& Existing)
                {
                    return Existing.Equals(VoiceId, ESearchCase::IgnoreCase);
                }))
            {
                Result.Add(VoiceId);
            }
        }
    }
    return Result;
}

bool ULocalLLMTextToSpeechComponent::IsSpeechPlaybackActive() const
{
    if (!SpeechAudioComponent || !SpeechAudioComponent->IsPlaying()) return false;
    if (EstimatedPlaybackEndAt <= 0.0) return true;
    return FPlatformTime::Seconds() < EstimatedPlaybackEndAt + PlaybackDrainGraceSeconds;
}

UAudioComponent* ULocalLLMTextToSpeechComponent::GetSpeechAudioComponent() const
{
    return SpeechAudioComponent;
}

USoundWaveProcedural* ULocalLLMTextToSpeechComponent::GetSpeechSoundWave() const
{
    return SpeechSoundWave;
}

bool ULocalLLMTextToSpeechComponent::GetRecentSpeechPlaybackReference(
    TArray<float>& OutSamples, int32& OutRate, int32& OutChannels) const
{
    OutRate = PlaybackSampleRate;
    OutChannels = PlaybackNumChannels;
    const ULocalLLMPlaybackSoundWave* Wave = Cast<ULocalLLMPlaybackSoundWave>(SpeechSoundWave);
    return Wave && Wave->GetRecentRenderedAudio(OutSamples,
        FMath::Max(0, PlaybackSampleRate) * FMath::Max(1, PlaybackNumChannels) / 2);
}

void ULocalLLMTextToSpeechComponent::BroadcastEvent(const ELocalLLMEventType Type, const FGuid& RequestId,
    const FGuid& SessionId, const FName CharacterId, const FString& Text, const FLocalLLMAudioChunk* Audio,
    const FString& VoiceId)
{
    if(bSceneSpeechHeld && Audio && (Type==ELocalLLMEventType::TextToSpeechChunk ||
        Type==ELocalLLMEventType::TextToSpeechCompleted))
    {
        auto& Held=HeldSceneSpeech.AddDefaulted_GetRef();
        Held.Type=Type; Held.RequestId=RequestId; Held.SessionId=SessionId;
        Held.CharacterId=CharacterId; Held.Text=Text; Held.Audio=*Audio; Held.VoiceId=VoiceId;
        return;
    }
    FLocalLLMEvent Event;
    Event.Type = Type;
    Event.RequestId = RequestId;
    Event.SessionId = SessionId;
    Event.CharacterId = CharacterId;
    Event.Text = Text;
    Event.TextToSpeechProvider = Config.Provider;
    Event.VoiceId = VoiceId;
    if (Type == ELocalLLMEventType::TextToSpeechStarted)
    {
        FPlaybackReceipt& Receipt = PlaybackReceipts.AddDefaulted_GetRef();
        Receipt.RequestId = RequestId;
        Receipt.SessionId = SessionId;
        Receipt.CharacterId = CharacterId;
        LatestSpeechContext = Receipt;
    }
    if (Type == ELocalLLMEventType::Error)
    {
        UE_LOG(LogLocalMultimodalLLM, Warning,
            TEXT("Text-to-speech error (provider=%s character=%s session=%s): %s"),
            *Config.Provider.ToString(), *CharacterId.ToString(),
            *SessionId.ToString(EGuidFormats::DigitsWithHyphensLower), *Text);
    }
    const FLocalLLMAudioChunk* EffectiveAudio = Audio;
    if (Audio)
    {
        Event.Audio = *Audio;
        const bool bFirstPcmForRequest =
            (Type == ELocalLLMEventType::TextToSpeechChunk || Type == ELocalLLMEventType::TextToSpeechCompleted) &&
            Event.Audio.IsValid() && RequestsNeedingLeadingPause.Remove(RequestId) > 0;
        if (bFirstPcmForRequest)
        {
            const int32 PauseSamples = FMath::Max(0, Event.Audio.SampleRate) *
                FMath::Max(1, Event.Audio.NumChannels) *
                FMath::Clamp(Config.InterSegmentPauseMilliseconds, 0, 1000) / 1000;
            if (PauseSamples > 0)
            {
                for (FPlaybackReceipt& Receipt : PlaybackReceipts)
                    if (Receipt.RequestId == RequestId) Receipt.LeadingPauseSamples += PauseSamples;
                TArray<float> SpacedSamples;
                SpacedSamples.Init(0.0f, PauseSamples);
                SpacedSamples.Append(Event.Audio.Samples);
                Event.Audio.Samples = MoveTemp(SpacedSamples);
                UE_LOG(LogLocalMultimodalLLM, Display,
                    TEXT("Inserted %d ms pause before queued TTS request %s"),
                    Config.InterSegmentPauseMilliseconds,
                    *RequestId.ToString(EGuidFormats::DigitsWithHyphensLower));
            }
        }
        EffectiveAudio = &Event.Audio;
    }
    if (Type == ELocalLLMEventType::TextToSpeechCompleted)
        for (FPlaybackReceipt& Receipt : PlaybackReceipts)
            if (Receipt.RequestId == RequestId)
            {
                Receipt.bSynthesisComplete = true;
                Receipt.ExpectedSamples = (Audio ? Audio->Samples.Num() : 0) + Receipt.LeadingPauseSamples;
            }
    if (Type == ELocalLLMEventType::Error && PlaybackReceipts.ContainsByPredicate(
        [&](const FPlaybackReceipt& Receipt) { return Receipt.RequestId == RequestId; }))
        StopSpeechPlayback();
    HandleAutomaticPlayback(Type, RequestId, EffectiveAudio);
#if WITH_DEV_AUTOMATION_TESTS
    if (AutomationEventObserver) AutomationEventObserver(Event);
#endif
    OnTextToSpeechEvent.Broadcast(Event);
}

void ULocalLLMTextToSpeechComponent::HandleAutomaticPlayback(const ELocalLLMEventType Type,
    const FGuid& RequestId, const FLocalLLMAudioChunk* Audio)
{
    if (!bAutoPlayAudio) return;
    if (Type == ELocalLLMEventType::TextToSpeechStarted)
    {
        RequestsWithStreamedAudio.Remove(RequestId);
    }
    else if (Type == ELocalLLMEventType::TextToSpeechChunk && Audio && Audio->IsValid())
    {
        RequestsWithStreamedAudio.Add(RequestId);
        QueuePlaybackAudio(*Audio, RequestId);
    }
    else if (Type == ELocalLLMEventType::TextToSpeechCompleted)
    {
        if (Audio && Audio->IsValid() && !RequestsWithStreamedAudio.Contains(RequestId))
            QueuePlaybackAudio(*Audio, RequestId);
        RequestsWithStreamedAudio.Remove(RequestId);
    }
    else if (Type == ELocalLLMEventType::TextToSpeechCancelled)
    {
        RequestsWithStreamedAudio.Remove(RequestId);
        StopSpeechPlayback();
    }
}

bool ULocalLLMTextToSpeechComponent::QueuePlaybackAudio(const FLocalLLMAudioChunk& Audio, const FGuid& RequestId)
{
    if (!Audio.IsValid()) return false;
    if (!EnsurePlaybackObjects(Audio.SampleRate, Audio.NumChannels))
    {
        UE_LOG(LogLocalMultimodalLLM, Warning,
            TEXT("Could not create procedural TTS playback objects (rate=%d channels=%d)"),
            Audio.SampleRate, Audio.NumChannels);
        return false;
    }

    // USoundWaveProcedural can retain a negative byte count after a completed stream
    // underruns. ResetAudio() does not clear that internal debt. Recreate the empty wave
    // once at the next request boundary; never restart it for ordinary continuation chunks.
    if (Audio.SequenceNumber == 0 && SpeechSoundWave->GetAvailableAudioByteCount() < 0)
    {
        const int32 StaleByteDebt = SpeechSoundWave->GetAvailableAudioByteCount();
        SpeechAudioComponent->Stop();
        SpeechSoundWave = NewObject<ULocalLLMPlaybackSoundWave>(this, NAME_None, RF_Transient);
        if (!SpeechSoundWave) return false;
        SpeechSoundWave->SetSampleRate(Audio.SampleRate);
        SpeechSoundWave->NumChannels = Audio.NumChannels;
        SpeechSoundWave->Duration = INDEFINITELY_LOOPING_DURATION;
        SpeechSoundWave->SoundGroup = SOUNDGROUP_Voice;
        SpeechSoundWave->bLooping = false;
        SpeechSoundWave->bCanProcessAsync = true;
        SpeechAudioComponent->SetSound(SpeechSoundWave);
        EstimatedPlaybackEndAt = 0.0;
        ApplyPlaybackSettings();
        UE_LOG(LogLocalMultimodalLLM, Display,
            TEXT("Recreated drained procedural TTS wave at request boundary (discarded stale byte debt=%d)"),
            StaleByteDebt);
    }

    TArray<int16> Pcm16;
    Pcm16.SetNumUninitialized(Audio.Samples.Num());
    for (int32 Index = 0; Index < Audio.Samples.Num(); ++Index)
    {
        const float Sample = FMath::Clamp(Audio.Samples[Index], -1.0f, 1.0f);
        Pcm16[Index] = Sample <= -1.0f ? MIN_int16 : static_cast<int16>(FMath::RoundToInt(Sample * MAX_int16));
    }
    const double Now = FPlatformTime::Seconds();
    const double ChunkSeconds = static_cast<double>(Audio.Samples.Num()) /
        static_cast<double>(Audio.SampleRate * FMath::Max(1, Audio.NumChannels));
    if (!SpeechAudioComponent->IsPlaying() || EstimatedPlaybackEndAt <= Now)
        EstimatedPlaybackEndAt = Now + ChunkSeconds;
    else
        EstimatedPlaybackEndAt += ChunkSeconds;

    ULocalLLMPlaybackSoundWave* TrackedWave = CastChecked<ULocalLLMPlaybackSoundWave>(SpeechSoundWave);
    TrackedWave->QueueTrackedAudio(reinterpret_cast<const uint8*>(Pcm16.GetData()),
        Pcm16.Num() * sizeof(int16));
    for (FPlaybackReceipt& Receipt : PlaybackReceipts)
        if (Receipt.RequestId == RequestId)
        {
            Receipt.QueuedSamples += Pcm16.Num();
            Receipt.EndSample = TrackedWave->GetQueuedSampleCount();
        }
    ApplyPlaybackSettings();
    if (!SpeechAudioComponent->IsPlaying())
    {
        SpeechAudioComponent->Play();
        UE_LOG(LogLocalMultimodalLLM, Display,
            TEXT("Started procedural TTS playback: rate=%d channels=%d queued=%d bytes spatial=%s volume=%.2f active=%s request=%s session=%s t=%.3f"),
            Audio.SampleRate, Audio.NumChannels, SpeechSoundWave->GetAvailableAudioByteCount(),
            bSpatializePlayback ? TEXT("yes") : TEXT("no"), PlaybackVolumeMultiplier,
            SpeechAudioComponent->IsPlaying() ? TEXT("yes") : TEXT("no"),*RequestId.ToString(),
            *LatestSpeechContext.SessionId.ToString(),Now);
    }
    SetComponentTickEnabled(true);
    return true;
}

bool ULocalLLMTextToSpeechComponent::EnsurePlaybackObjects(const int32 SampleRate, const int32 NumChannels)
{
    AActor* Owner = GetOwner();
    if (!Owner || !GetWorld() || GetWorld()->GetNetMode() == NM_DedicatedServer) return false;

    if (!SpeechAudioComponent)
    {
        SpeechAudioComponent = NewObject<UAudioComponent>(Owner, NAME_None, RF_Transient);
        if (!SpeechAudioComponent) return false;
        SpeechAudioComponent->bAutoActivate = false;
        SpeechAudioComponent->bAutoDestroy = false;
        if (USceneComponent* Root = Owner->GetRootComponent())
            SpeechAudioComponent->SetupAttachment(Root);
        Owner->AddInstanceComponent(SpeechAudioComponent);
        SpeechAudioComponent->RegisterComponent();
    }

    if (!SpeechSoundWave || bPlaybackNeedsFreshWave || PlaybackSampleRate != SampleRate || PlaybackNumChannels != NumChannels)
    {
        if (SpeechAudioComponent->IsPlaying()) SpeechAudioComponent->Stop();
        EstimatedPlaybackEndAt = 0.0;
        SpeechSoundWave = NewObject<ULocalLLMPlaybackSoundWave>(this, NAME_None, RF_Transient);
        if (!SpeechSoundWave) return false;
        bPlaybackNeedsFreshWave = false;
        SpeechSoundWave->SetSampleRate(SampleRate);
        SpeechSoundWave->NumChannels = NumChannels;
        SpeechSoundWave->Duration = INDEFINITELY_LOOPING_DURATION;
        SpeechSoundWave->SoundGroup = SOUNDGROUP_Voice;
        SpeechSoundWave->bLooping = false;
        SpeechSoundWave->bCanProcessAsync = true;
        PlaybackSampleRate = SampleRate;
        PlaybackNumChannels = NumChannels;
        SpeechAudioComponent->SetSound(SpeechSoundWave);
    }
    ApplyPlaybackSettings();
    return true;
}

void ULocalLLMTextToSpeechComponent::ApplyPlaybackSettings()
{
    if (!SpeechAudioComponent) return;
    SpeechAudioComponent->bAllowSpatialization = bSpatializePlayback;
    SpeechAudioComponent->SetUISound(!bSpatializePlayback);
    SpeechAudioComponent->SetVolumeMultiplier(FMath::Max(0.0f, PlaybackVolumeMultiplier));
    SpeechAudioComponent->SoundClassOverride = PlaybackSoundClass;
    SpeechAudioComponent->SetAttenuationSettings(PlaybackAttenuationSettings);
    if (AppliedMetaSoundAudioBus && AppliedMetaSoundAudioBus != MetaSoundAudioBus)
        SpeechAudioComponent->SetAudioBusSendPreEffect(AppliedMetaSoundAudioBus, 0.0f);
    if (MetaSoundAudioBus)
        SpeechAudioComponent->SetAudioBusSendPreEffect(MetaSoundAudioBus,
            FMath::Clamp(MetaSoundAudioBusSendLevel, 0.0f, 1.0f));
    AppliedMetaSoundAudioBus = MetaSoundAudioBus;
}

void ULocalLLMTextToSpeechComponent::DestroyPlaybackObjects()
{
    StopSpeechPlayback();
    if (SpeechAudioComponent)
    {
        SpeechAudioComponent->DestroyComponent();
        SpeechAudioComponent = nullptr;
    }
    SpeechSoundWave = nullptr;
    AppliedMetaSoundAudioBus = nullptr;
    PlaybackSampleRate = 0;
    PlaybackNumChannels = 0;
}

#if WITH_DEV_AUTOMATION_TESTS
struct FLocalLLMFirstSentencePrefetchCommand final : IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    TStrongObjectPtr<ULocalLLMTextToSpeechComponent> Speech;
    FGuid Session = FGuid::NewGuid();
    FGuid Draft = FGuid::NewGuid();
    FLocalLLMTextToSpeechRequest Request;
    TArray<float> Expected;
    int32 Starts = 0;
    int32 Chunks = 0;
    bool bCompleted = false;
    bool bUseNano = false;
    int32 Phase = 0;
    double Deadline = 0;

    explicit FLocalLLMFirstSentencePrefetchCommand(FAutomationTestBase* InTest, bool bInUseNano = false)
        : Test(InTest), bUseNano(bInUseNano) {}

    bool Update() override
    {
        if (Phase == 0)
        {
            Deadline = FPlatformTime::Seconds() + 90;
            Speech.Reset(NewObject<ULocalLLMTextToSpeechComponent>());
            Speech->bAutoPlayAudio = false;
            Speech->Config.Provider = TEXT("pocket-tts");
            Speech->Config.ModelPath = TEXT("Models/PocketTTS/english_18m_refl_2026-10");
            Speech->Config.VoiceId = TEXT("pocket-caro-davy");
            if (bUseNano)
            {
                Speech->Config.Provider = TEXT("kitten-nano");
                Speech->Config.ModelPath = TEXT("Saved/Benchmarks/Kitten2Tiny/nano");
                Speech->Config.VoiceId = TEXT("Eleanor");
                Speech->Config.Threads = 4;
            }
            Speech->Config.bNormalizeOutputLoudness = false;
            Speech->Config.OutputFadeInMilliseconds = 0;
            Request.Text = TEXT("Take the spare lamp by the door.");
            Request.VoiceId = Speech->Config.VoiceId;
            Speech->AutomationEventObserver = [this](const FLocalLLMEvent& Event)
            {
                if (Event.Type == ELocalLLMEventType::Error) Test->AddError(Event.Text);
                if (Event.Type == ELocalLLMEventType::TextToSpeechStarted) ++Starts;
                if (Event.Type == ELocalLLMEventType::TextToSpeechChunk) ++Chunks;
                if (Event.Type == ELocalLLMEventType::TextToSpeechCompleted)
                {
                    Test->TestTrue(TEXT("Final PCM equals the privately synthesized PCM"), Event.Audio.Samples == Expected);
                    bCompleted = true;
                }
            };
            Speech->InitializeTextToSpeech();
            Phase = 1;
        }
        if (FPlatformTime::Seconds() >= Deadline || Test->HasAnyErrors())
        {
            if (!Test->HasAnyErrors()) Test->AddError(TEXT("Timed out verifying first-sentence prefetch"));
            Speech->AutomationEventObserver = {};
            Speech->CancelSpeechSynthesis();
            return true;
        }
        if (Phase == 1 && Speech->IsTextToSpeechReady() && !Speech->IsSpeechSynthesisBusy())
        {
            Speech->PrefetchDialogueSentence(Draft, Session, TEXT("Ada"), Request);
            Speech->ApprovePrefetchedSentence(Draft, TEXT("The final draft is different."));
            Test->TestFalse(TEXT("A changed first segment discards the draft cache"), Speech->PrefetchedSentence.IsValid());
            Speech->PrefetchDialogueSentence(Draft, Session, TEXT("Ada"), Request);
            Speech->CancelSpeechSynthesis();
            Test->TestFalse(TEXT("Cancellation invalidates private audio"), Speech->PrefetchedSentence.IsValid());
            Phase = 2;
            return false;
        }
        if (Phase == 2)
        {
            // Allow transient cancelled worker work to stop before attempting best-effort prefetch again.
            if (!Speech->Impl->BackendMutex.TryLock()) return false;
            Speech->Impl->BackendMutex.Unlock();
            Speech->PrefetchDialogueSentence(Draft, Session, TEXT("Ada"), Request);
            Phase = 3;
            return false;
        }
        if (Phase == 3)
        {
            if (!Speech->Impl->BackendMutex.TryLock()) return false;
            const auto Prefetch = Speech->PrefetchedSentence;
            if (Prefetch && Prefetch->bReady) Expected = Prefetch->Result.Audio.Samples;
            Speech->Impl->BackendMutex.Unlock();
            if (Expected.IsEmpty()) return false;
            Test->TestEqual(TEXT("Private synthesis emitted no start event"), Starts, 0);
            Test->TestEqual(TEXT("Private synthesis emitted no chunks"), Chunks, 0);
            Speech->ApprovePrefetchedSentence(FGuid::NewGuid(), Request.Text);
            Test->TestFalse(TEXT("A different draft cannot approve the cached audio"), Speech->PrefetchedSentence->bApproved);
            Speech->ApprovePrefetchedSentence(Draft, Request.Text);
            Speech->SynthesizeSpeech(Request, Session, TEXT("Ada"));
            Phase = 4;
        }
        if (bCompleted)
        {
            Test->TestEqual(TEXT("Exactly one audible pipeline start"), Starts, 1);
            Test->TestTrue(TEXT("Approved audio streamed"), Chunks > 0);
            Speech->AutomationEventObserver = {};
            return true;
        }
        return false;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMFirstSentencePrefetchTest, "LocalMultimodalLLM.Speech.FirstSentencePrefetch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMFirstSentencePrefetchTest::RunTest(const FString&)
{
    if (FParse::Param(FCommandLine::Get(), TEXT("LocalLLMRunFirstSentencePrefetch")))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FLocalLLMFirstSentencePrefetchCommand(this));
        if (FParse::Param(FCommandLine::Get(), TEXT("LocalLLMRunKittenNano")))
            ADD_LATENT_AUTOMATION_COMMAND(FLocalLLMFirstSentencePrefetchCommand(this, true));
    }
    return true;
}
#endif
