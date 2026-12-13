// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LocalLLMDelegates.h"
#include "LocalLLMTypes.h"
#include "TimerManager.h"
#include "LocalLLMTextToSpeechComponent.generated.h"

class UAudioBus;
class UAudioComponent;
class USoundAttenuation;
class USoundClass;
class USoundWaveProcedural;

/** Asynchronously synthesizes provider-neutral float PCM and can play it directly on the owning actor. */
UCLASS(ClassGroup = (LocalLLM), meta = (BlueprintSpawnableComponent))
class LOCALMULTIMODALLLM_API ULocalLLMTextToSpeechComponent final : public UActorComponent
{
    GENERATED_BODY()

public:
    ULocalLLMTextToSpeechComponent();
    virtual ~ULocalLLMTextToSpeechComponent() override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType,
        FActorComponentTickFunction* ThisTickFunction) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Text To Speech")
    FLocalLLMTextToSpeechConfig Config;

    /** Load the provider during BeginPlay to avoid first-line latency. Disabled by default to preserve resources. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Text To Speech")
    bool bInitializeOnBeginPlay = false;

    /** Stream synthesized PCM through a procedural audio component attached to this component's owner. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Text To Speech|Playback")
    bool bAutoPlayAudio = true;

    /** Permit actor-relative spatialization. Assign an attenuation asset to control range and falloff. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Text To Speech|Playback")
    bool bSpatializePlayback = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Text To Speech|Playback",
        meta = (ClampMin = "0.0", ClampMax = "4.0"))
    float PlaybackVolumeMultiplier = 1.0f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Text To Speech|Playback")
    TObjectPtr<USoundAttenuation> PlaybackAttenuationSettings;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Text To Speech|Playback")
    TObjectPtr<USoundClass> PlaybackSoundClass;

    /** Optional pre-effect send. A MetaSound can read this Audio Bus for analysis, effects, or alternate routing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Text To Speech|Playback")
    TObjectPtr<UAudioBus> MetaSoundAudioBus;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Text To Speech|Playback",
        meta = (EditCondition = "MetaSoundAudioBus != nullptr", ClampMin = "0.0", ClampMax = "1.0"))
    float MetaSoundAudioBusSendLevel = 1.0f;

    /** One stream for initialization, synthesis, PCM chunks, completion, cancellation, and errors. */
    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Text To Speech")
    FLocalLLMEventDelegate OnTextToSpeechEvent;

    /** Asynchronously creates and loads Config.Provider. Returns an invalid ID when the request is rejected immediately. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech")
    FGuid InitializeTextToSpeech();

    /**
     * Silently primes the configured voice. Safe to call repeatedly; subsequent calls are no-ops until the
     * provider configuration changes. If initialization is busy, the warmup is deferred automatically.
     */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech")
    bool PrewarmVoice(FName CharacterId);

    /** Silently primes one named voice from Config.Voices. The legacy node primes Config.VoiceId. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech")
    bool PrewarmVoiceById(const FString& VoiceId, FName CharacterId);

    /** Returns configured catalog IDs plus the legacy default voice, without duplicates. */
    UFUNCTION(BlueprintPure, Category = "Local LLM|Text To Speech")
    TArray<FString> GetConfiguredVoiceIds() const;

    /** Lazily initializes when necessary, then streams TextToSpeechChunk events and a final complete PCM event. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech")
    FGuid SynthesizeSpeech(FLocalLLMTextToSpeechRequest Request, FGuid SessionId, FName CharacterId);

    /** Queues a validated sentence and begins it immediately when the provider is idle. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech")
    bool QueueSpeech(FLocalLLMTextToSpeechRequest Request, FGuid SessionId, FName CharacterId);

    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech")
    void ClearQueuedSpeech();

    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech")
    void CancelSpeechSynthesis();

    /** Immediately stops audible speech and discards PCM already buffered for playback. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech|Playback")
    void StopSpeechPlayback();

    // Scene handoff: hold synthesized events before audible playback and face PCM.
    void SetSceneSpeechHeld(bool bHeld);
    bool IsSceneSpeechHeld() const { return bSceneSpeechHeld; }
    void PrefetchDialogueSentence(const FGuid& DraftId, const FGuid& SessionId, FName CharacterId,
        FLocalLLMTextToSpeechRequest Request);
    void ApprovePrefetchedSentence(const FGuid& DraftId, const FString& FinalSegment);
    void DiscardPrefetchedSentence(const FGuid& DraftId = {});

    /** Explicitly queues provider-neutral float PCM through the same actor-attached playback route. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech|Playback")
    bool PlayAudioChunk(FLocalLLMAudioChunk Audio);

    /** Companion/custom playback must retain the original synthesis request ID for presentation receipts. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech|Playback", meta = (AdvancedDisplay))
    bool PlayAudioChunkForRequest(FLocalLLMAudioChunk Audio, FGuid RequestId);

    /** Game-thread receipt boundary used immediately before a router interruption. */
    void RefreshSpeechPlaybackProgress() { UpdatePlaybackReceipts(); }
    bool GetRecentSpeechPlaybackReference(TArray<float>& OutSamples, int32& OutRate, int32& OutChannels) const;

    UFUNCTION(BlueprintPure, Category = "Local LLM|Text To Speech") bool IsTextToSpeechReady() const;
    UFUNCTION(BlueprintPure, Category = "Local LLM|Text To Speech") bool IsSpeechSynthesisBusy() const;
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Text To Speech") TArray<FName> GetAvailableTextToSpeechProviders() const;
    UFUNCTION(BlueprintPure, Category = "Local LLM|Text To Speech|Playback") bool IsSpeechPlaybackActive() const;
    UFUNCTION(BlueprintPure, Category = "Local LLM|Text To Speech|Playback") UAudioComponent* GetSpeechAudioComponent() const;
    UFUNCTION(BlueprintPure, Category = "Local LLM|Text To Speech|Playback") USoundWaveProcedural* GetSpeechSoundWave() const;

private:
    friend struct FLocalLLMPipelineLatencyCommand;
#if WITH_DEV_AUTOMATION_TESTS
    friend struct FLocalLLMFirstSentencePrefetchCommand;
    TFunction<void(const FLocalLLMEvent&)> AutomationEventObserver;
#endif
    friend class FLocalLLMPlaybackReceiptTest;
    struct FQueuedSpeechRequest
    {
        FLocalLLMTextToSpeechRequest Request;
        FGuid SessionId;
        FName CharacterId;
        bool bSuppressOnsetFade = false;
    };

    void StartNextQueuedSpeech();
    void DrainPendingPrewarmOrSpeech();
    void BroadcastEvent(ELocalLLMEventType Type, const FGuid& RequestId, const FGuid& SessionId,
        FName CharacterId, const FString& Text = {}, const FLocalLLMAudioChunk* Audio = nullptr,
        const FString& VoiceId = {});
    void HandleAutomaticPlayback(ELocalLLMEventType Type, const FGuid& RequestId,
        const FLocalLLMAudioChunk* Audio);
    bool QueuePlaybackAudio(const FLocalLLMAudioChunk& Audio, const FGuid& RequestId = FGuid());
    void UpdatePlaybackReceipts();
    bool EnsurePlaybackObjects(int32 SampleRate, int32 NumChannels);
    void ApplyPlaybackSettings();
    void DestroyPlaybackObjects();
    void ArmSynthesisWatchdog(const FGuid& RequestId, const FGuid& SessionId, FName CharacterId);
    void ClearSynthesisWatchdog(const FGuid& RequestId);
    void HandleSynthesisWatchdogExpired();

    struct FImpl;
    struct FPrefetchedSentence;
    TSharedPtr<FImpl, ESPMode::ThreadSafe> Impl;
    TSharedPtr<FPrefetchedSentence, ESPMode::ThreadSafe> PrefetchedSentence;
    FGuid ActiveRequestId;
    uint64 SpeechEpoch = 0;
    bool bPlaybackNeedsFreshWave = false;
    bool bSceneSpeechHeld = false;
    uint64 SceneSpeechHoldEpoch = 0;
    TArray<FLocalLLMEvent> HeldSceneSpeech;
    struct FPlaybackReceipt
    {
        FGuid RequestId;
        FGuid SessionId;
        FName CharacterId;
        int64 EndSample = 0;
        int64 QueuedSamples = 0;
        int64 ExpectedSamples = 0;
        int64 LeadingPauseSamples = 0;
        bool bSynthesisComplete = false;
    };
    TArray<FPlaybackReceipt> PlaybackReceipts;
    FPlaybackReceipt LatestSpeechContext;
    TArray<FQueuedSpeechRequest> QueuedSpeech;
    bool bPendingVoicePrewarm = false;
    FName PendingPrewarmCharacterId;
    FString PendingPrewarmVoiceId;
    TSet<FGuid> RequestsWithStreamedAudio;
    TSet<FGuid> RequestsNeedingLeadingPause;
    bool bInsertPauseBeforeNextSpeech = false;
    bool bSuppressOnsetFadeForNextSynthesis = false;
    TSet<FGuid> TimedOutRequests;
    FTimerHandle SynthesisWatchdogTimer;
    FGuid WatchdogRequestId;
    FGuid WatchdogSessionId;
    FName WatchdogCharacterId;

    UPROPERTY(Transient)
    TObjectPtr<UAudioComponent> SpeechAudioComponent;

    UPROPERTY(Transient)
    TObjectPtr<USoundWaveProcedural> SpeechSoundWave;

    UPROPERTY(Transient)
    TObjectPtr<UAudioBus> AppliedMetaSoundAudioBus;

    int32 PlaybackSampleRate = 0;
    int32 PlaybackNumChannels = 0;
    /** Wall-clock end of the PCM submitted to the procedural wave. Unreal can keep
     * a starved procedural audio component in IsPlaying() indefinitely. */
    double EstimatedPlaybackEndAt = 0.0;
};
