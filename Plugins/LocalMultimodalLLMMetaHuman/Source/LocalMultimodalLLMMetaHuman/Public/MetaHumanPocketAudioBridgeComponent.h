#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LocalLLMTypes.h"
#include "TimerManager.h"
#include "MetaHumanPocketAudioBridgeComponent.generated.h"

class ULocalLLMTextToSpeechComponent;
class FMetaHumanPocketLiveLinkSource;
class UAnimationAsset;
class UAnimInstance;
class USkeletalMesh;
class USkeletalMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FMetaHumanPocketBridgeStateDelegate, bool, bReady, const FString&, Message);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(
    FMetaHumanPocketSpeakingStateDelegate, bool, bSpeaking);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(
    FMetaHumanPocketCharacterSpeakingStateDelegate, FName, CharacterId, bool, bSpeaking);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
    FMetaHumanPocketVoiceStateDelegate, FName, CharacterId, bool, bReady, const FString&, Message);

/**
 * Project-side demo adapter that streams LocalMultimodalLLM float PCM directly into
 * Unreal 5.8's real-time MetaHuman audio-animation solver and publishes Live Link curves.
 */
UCLASS(Blueprintable, ClassGroup=(LocalLLMDemo), meta=(BlueprintSpawnableComponent,
    DisplayName="Local LLM MetaHuman Bridge"))
class LOCALMULTIMODALLLMMETAHUMAN_API UMetaHumanPocketAudioBridgeComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UMetaHumanPocketAudioBridgeComponent();

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

    /** Attaches a bridge and sets both IDs before BeginPlay. Pass a subclass to use its authored defaults.
     * With the base class, keep the actor's body animation and project TTS configuration.
     * Returns null if the owner already has a bridge or if either ID is empty.
     */
    UFUNCTION(BlueprintCallable, Category="Local LLM Demo|MetaHuman",
        meta=(DisplayName="Add Runtime MetaHuman Bridge"))
    static UMetaHumanPocketAudioBridgeComponent* AddRuntimeMetaHumanBridge(AActor* Owner,
        FName LiveLinkSubjectName, FName CharacterId,
        TSubclassOf<UMetaHumanPocketAudioBridgeComponent> BridgeClass = nullptr);

    /** Component to observe. When empty, the first TTS component on the owner is used or created. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|MetaHuman")
    TObjectPtr<ULocalLLMTextToSpeechComponent> TextToSpeechComponent;

    /** Must match the Live Link subject selected by this MetaHuman's facial animation setup. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|MetaHuman")
    FName LiveLinkSubjectName = TEXT("LLM_MetaHuman");

    /** Stable character identifier supplied to TTS events. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|Character")
    FName CharacterId = TEXT("Character");

    /** Lowest latency supported by Epic's real-time audio solver. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|MetaHuman",
        meta=(ClampMin="80", ClampMax="240", UIMin="80", UIMax="240"))
    int32 SolverLookaheadMilliseconds = 80;

    /** Lets the bridge own playback timing so facial curves and speech can be calibrated together. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|MetaHuman")
    bool bSynchronizePlaybackWithFace = true;

    /**
     * Additional delay applied to audible PCM after it is submitted to the facial solver.
     * Keep this independent from SolverLookaheadMilliseconds: the solver still needs its
     * analysis window even when this is zero. Increase only if the voice audibly leads the lips.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|MetaHuman",
        meta=(ClampMin="0", ClampMax="500", UIMin="0", UIMax="250"))
    int32 AudiblePlaybackDelayMilliseconds = 0;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|MetaHuman")
    bool bInitializeOnBeginPlay = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|Text To Speech")
    bool bInitializeTextToSpeechOnBeginPlay = true;

    /**
     * Gives an assembled MetaHuman a looping body idle by driving the bundled
     * Manny-to-MetaHuman retarget AnimBP. Disable when another animation system owns the body.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|Body Animation")
    bool bConfigureBundledBodyIdle = true;

    /** Optional looping Manny animation. Empty uses the project's bundled MM_Idle. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|Body Animation",
        meta=(EditCondition="bConfigureBundledBodyIdle"))
    TSoftObjectPtr<UAnimationAsset> BodyIdleAnimation;

    /**
     * Optional source skeleton for the body idle. Empty uses the standard UE 5.8
     * SKM_Manny_Simple template asset. Set this together with a compatible
     * retarget AnimBP when the project uses a different source skeleton.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|Body Animation",
        meta=(EditCondition="bConfigureBundledBodyIdle", AdvancedDisplay))
    TSoftObjectPtr<USkeletalMesh> BodyIdleSourceMesh;

    /**
     * Optional retarget AnimBP for this MetaHuman body. Empty selects the bundled
     * male/female medium-narrow MetaHuman retargeter used by the walkthrough.
     */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|Body Animation",
        meta=(EditCondition="bConfigureBundledBodyIdle", AdvancedDisplay))
    TSoftClassPtr<UAnimInstance> BodyIdleRetargetAnimInstanceClass;

    /** Applied to the resolved TTS component so a placed bridge is self-contained. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|Text To Speech")
    FLocalLLMTextToSpeechConfig TextToSpeechConfig;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|Text To Speech")
    bool bApplyTextToSpeechConfig = true;

    UPROPERTY(BlueprintAssignable, Category="Local LLM Demo|MetaHuman")
    FMetaHumanPocketBridgeStateDelegate OnBridgeStateChanged;

    UPROPERTY(BlueprintAssignable, Category="Local LLM Demo|MetaHuman")
    FMetaHumanPocketSpeakingStateDelegate OnSpeakingStateChanged;

    /** Character-aware version used by shared multi-character coordinators. */
    UPROPERTY(BlueprintAssignable, Category="Local LLM Demo|MetaHuman")
    FMetaHumanPocketCharacterSpeakingStateDelegate OnCharacterSpeakingStateChanged;

    /** Reports provider initialization separately for each character voice. */
    UPROPERTY(BlueprintAssignable, Category="Local LLM Demo|Text To Speech")
    FMetaHumanPocketVoiceStateDelegate OnVoiceStateChanged;

    /** Neutral PCM queued during startup so Epic's facial solver is ready before real speech. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM Demo|MetaHuman",
        meta=(ClampMin="0", ClampMax="2000"))
    int32 FaceSolverWarmupMilliseconds = 1000;

    /** Creates the PCM-backed Live Link source and binds the TTS stream. Safe to call more than once. */
    UFUNCTION(BlueprintCallable, Category="Local LLM Demo|MetaHuman")
    bool InitializeMetaHumanAudioBridge();

    /** Creates the hidden Manny animation source and activates the matching MetaHuman retarget AnimBP. */
    UFUNCTION(BlueprintCallable, Category="Local LLM Demo|Body Animation")
    bool InitializeMetaHumanBodyIdle();

    /** Convenience node for the demo graph; streams speech and facial animation together. */
    UFUNCTION(BlueprintCallable, Category="Local LLM Demo|Text To Speech")
    FGuid Speak(const FString& Text, const FString& VoiceId = TEXT(""), float SpeakingRate = 1.0f);

    /** Silently primes this character's configured voice without driving playback or facial animation. */
    UFUNCTION(BlueprintCallable, Category="Local LLM Demo|Text To Speech")
    bool PrewarmVoice();

    /** Queues a validated response sentence so streamed LLM output never collides with active speech. */
    UFUNCTION(BlueprintCallable, Category="Local LLM Demo|Text To Speech")
    bool QueueSpeech(const FString& Text, FGuid SessionId, const FString& VoiceId = TEXT(""),
        float SpeakingRate = 1.0f);

    /** Allows any provider-neutral PCM source to drive the same MetaHuman Live Link subject. */
    UFUNCTION(BlueprintCallable, Category="Local LLM Demo|MetaHuman")
    bool PushAudioChunk(const FLocalLLMAudioChunk& Audio);

    UFUNCTION(BlueprintPure, Category="Local LLM Demo|MetaHuman")
    bool IsBridgeReady() const;

    UFUNCTION(BlueprintPure, Category="Local LLM Demo|Text To Speech")
    bool IsTextToSpeechReady() const;

private:
    UFUNCTION()
    void HandleTextToSpeechEvent(const FLocalLLMEvent& Event);

    void ReleaseDelayedPlayback();
    void PollForPlaybackCompletion();
    void WarmupFaceSolver();
    void ResetSpeechTelemetry(bool bResetPlaybackState = true);
    void ShutdownBridge();
    bool ResolveTextToSpeechComponent();

    TSharedPtr<FMetaHumanPocketLiveLinkSource> LiveLinkSource;
    FGuid LiveLinkSourceGuid;
    bool bBoundToTextToSpeech = false;
    bool bPlaybackReleased = false;
    TArray<FLocalLLMAudioChunk> PendingPlaybackChunks;
    TArray<FGuid> PendingPlaybackRequestIds;
    double PendingPlaybackSeconds = 0.0;
    FTimerHandle PlaybackDelayTimer;
    FTimerHandle PlaybackCompletionTimer;
    int32 FaceChunkCount = 0;
    int64 FaceSampleCount = 0;
    int64 AudioValueCount = 0;
    double AudioSumSquares = 0.0;
    float AudioPeak = 0.0f;
    double SpeechStartedAt = 0.0;
    double FirstFaceChunkAt = 0.0;
    bool bSpeaking = false;
    bool bAudibleSpeaking = false;
    bool bFaceSolverWarmed = false;

    UPROPERTY(Transient)
    TObjectPtr<USkeletalMeshComponent> BodyIdleSource;
};
