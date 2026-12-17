// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "LocalLLMConversationTypes.h"
#include "LocalLLMDelegates.h"
#include "LocalLLMConversationRouterComponent.generated.h"

class ULocalLLMCharacterComponent;
class ULocalLLMCharacterSheet;
class ULocalLLMMicrophoneComponent;
class ULocalLLMSubsystem;
class ULocalLLMWorldSheet;
class FLocalLLMSoftInterruptionDetector;

/**
 * High-level default conversation path. Discovers embodied characters, creates
 * their sessions, routes push-to-talk by view/proximity, and delegates speech
 * playback to the selected character automatically.
 */
UCLASS(ClassGroup = (LocalLLM), meta = (BlueprintSpawnableComponent, DisplayName = "Local LLM Conversation Router"))
class LOCALMULTIMODALLLM_API ULocalLLMConversationRouterComponent final : public UActorComponent
{
    GENERATED_BODY()

public:
    ULocalLLMConversationRouterComponent();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

    /** Optional authoritative world context applied before character sessions are created. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation")
    TObjectPtr<ULocalLLMWorldSheet> WorldSheet;

    /** Loads Project Settings > Local Multimodal LLM > Default Model automatically. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation")
    bool bLoadDefaultModelOnBeginPlay = true;

    /** Finds every Local LLM Character component already placed in this world. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation")
    bool bAutoDiscoverCharacters = true;

    /** Routes validated generated sentences to the speaking character without Blueprint event plumbing. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation")
    bool bAutoQueueGeneratedSpeech = true;
    /** Privately synthesize a validated first sentence while the rest of the draft generates. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Conversation", meta=(AdvancedDisplay))
    bool bPrefetchFirstApprovedSentence = false;
    /** Experimental model-owned speaker/reaction choices. No round-robin fallback in this mode. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene") bool bUseSceneCoordinator = false;
    /** Nearby ready NPCs can start one ambient exchange per encounter; manual scene nodes still work. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene")
    bool bAutoStartNearbyConversations = true;
    /** When enabled, ask the loaded model once per eligible encounter whether to ignore, greet or talk. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene")
    bool bUseModelAmbientEncounterDecisions = false;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene",meta=(AdvancedDisplay,ClampMin="0",ClampMax="2"))
    int32 MaximumAudibleSceneReactions = 1;
    /** Only in opt-in directed groups. The model may choose none; never overrides Player's floor. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene",meta=(AdvancedDisplay))
    bool bPreparePlayerSilenceBackup = true;
    /** Quiet opportunity after the last line/cue, before a model-selected backup may speak. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene",meta=(AdvancedDisplay,ClampMin="0.5",ClampMax="10.0"))
    float PlayerResponseGraceSeconds = 2.0f;
    /** Experimental: prepare one conditional next turn during current group playback. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene",meta=(AdvancedDisplay))
    bool bUseGroupReplyLookahead = false;
    /** Opt-in text-only rehearsal horizon. One retains ordinary lookahead; 2..6 buffers a bounded branch. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Local LLM|Scene",meta=(AdvancedDisplay,ClampMin="1",ClampMax="6"))
    int32 GroupBufferedTurns = 1;
    UPROPERTY(BlueprintAssignable, Category="Local LLM|Scene") FLocalLLMScenePlanDelegate OnScenePlanApplied;
    /** Resume a directed group with actual player text; no game-owned semantic recipient choice. */
    UFUNCTION(BlueprintCallable, Category="Local LLM|Scene") bool SubmitScenePlayerText(const FString& Text);
    /** Optional AI Perception/stealth override. Default is a bounded forward sight/visibility check, not hearing alone. */
    UFUNCTION(BlueprintCallable, Category="Local LLM|Scene")
    void SetScenePlayerDetection(FName CharacterId, bool bDetected);
    /** Restore automatic sight for this NPC after using a game-owned perception override. */
    UFUNCTION(BlueprintCallable, Category="Local LLM|Scene")
    void ClearScenePlayerDetection(FName CharacterId);
    void NotifySceneReactionFinished(ULocalLLMCharacterComponent* Character,const FGuid& RequestId,bool bCompleted,const FString& Description);

    /** Allows routed push-to-talk to interrupt the focused reply. Soft speech detection is the default. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation")
    bool bInterruptOnPushToTalk = true;

    /** Higher values accept quieter/shorter sustained speech. Does not change transcription sensitivity. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation",
        meta = (ClampMin = "0.0", ClampMax = "1.0"))
    float InterruptionSensitivity = 0.5f;

    /** Disable to restore immediate "take the floor" interruption when the button is pressed. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay))
    bool bUseSoftInterruption = true;

    /** Experimental tool-free path: generate first, commit only renderer-confirmed speech segments. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay))
    bool bUsePresentationAwareDialogue = false;

    /** Optional camera/head/aim actor. The first local player view is used when unset. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay))
    TObjectPtr<AActor> AttentionSourceActor;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay, ClampMin = "0.0"))
    float FacingWeight = 0.60f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay, ClampMin = "0.0"))
    float ConversationFocusWeight = 0.30f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay, ClampMin = "0.0"))
    float ProximityWeight = 0.10f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay, ClampMin = "0.0", ClampMax = "1.0"))
    float MinimumRecipientScore = 0.30f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Local LLM|Conversation|Advanced",
        meta = (AdvancedDisplay, ClampMin = "0.0", ClampMax = "1.0"))
    float AmbiguityMargin = 0.04f;

    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMDialogueParticipantDelegate OnParticipantReady;

    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMDialogueParticipantDelegate OnPrimaryRecipientSelected;

    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMParticipantHeardDialogueDelegate OnParticipantHeardDialogue;

    /** Optional subtitle/UI stream. Speech queuing does not require binding this event. */
    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMTextDeltaDelegate OnCharacterText;

    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMNoRecipientDelegate OnNoRecipient;

    /** Default input Pressed node: automatically freezes the best visible nearby character. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    bool BeginRoutedPushToTalk();

    /** Default input Released node: submits the utterance to the frozen character session. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    void EndRoutedPushToTalk();

    /** Stops this router's focused reply. Does not cancel unrelated participants or worker jobs. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    bool InterruptCurrentDialogue();

    /** Tool-free group of 2..8 ready NPCs. Directed bursts of 2..11 turns may answer a final question once (12 absolute). Round-robin is exact. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    bool StartGroupConversation(const TArray<FName>& CharacterIds, const FString& Topic, int32 MaximumTurns = 6);

    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    void StopGroupConversation();

    UFUNCTION(BlueprintPure, Category = "Local LLM|Conversation")
    FLocalLLMGroupConversationState GetGroupConversationState() const { return GroupConversation; }

    UPROPERTY(BlueprintAssignable, Category = "Local LLM|Conversation|Events")
    FLocalLLMGroupConversationDelegate OnGroupConversationChanged;

    /** Deterministic alternative for interaction prompts, UI, accessibility, and scripted conversations. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    bool BeginPushToTalkForCharacter(FName CharacterId);

    /** Adds or returns the character component on an actor; session creation is automatic. */
    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    ULocalLLMCharacterComponent* CreateDialogueParticipant(AActor* CharacterActor,
        ULocalLLMCharacterSheet* CharacterSheet);

    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    bool RegisterDialogueParticipant(ULocalLLMCharacterComponent* Character);

    UFUNCTION(BlueprintCallable, Category = "Local LLM|Conversation")
    bool UnregisterDialogueParticipant(ULocalLLMCharacterComponent* Character);

    UFUNCTION(BlueprintPure, Category = "Local LLM|Conversation")
    bool FindBestRecipientFromView(FLocalLLMDialogueParticipant& OutParticipant) const;

    UFUNCTION(BlueprintPure, Category = "Local LLM|Conversation")
    TArray<FLocalLLMDialogueParticipant> GetRegisteredParticipants() const;

    UFUNCTION(BlueprintPure, Category = "Local LLM|Conversation")
    ULocalLLMMicrophoneComponent* GetConversationMicrophone() const { return MicrophoneComponent; }

    UFUNCTION(BlueprintPure, Category = "Local LLM|Conversation")
    FLocalLLMDialogueParticipant GetCurrentRecipient() const;

    static ULocalLLMConversationRouterComponent* FindRouterInWorld(const UWorld* World);
    void NotifyCharacterSpeechEvent(ULocalLLMCharacterComponent* Character, const FLocalLLMEvent& Event);

private:
    friend struct FLocalLLMPipelineLatencyCommand;
    friend class FLocalLLMSceneRouterTest;
    friend class FLocalLLMGroupMembershipTest;
    friend class FLocalLLMPlayerFloorTest;
    friend class FLocalLLMSceneSpatialTest;
    friend class FLocalLLMLiveLookaheadTest;
    friend struct FLocalLLMLiveLookaheadCommand;
    struct FPreparedSpeech;
    void BeginGroupLookahead(const FGuid& ParentSession,const FPreparedSpeech& Parent);
    bool HandleGroupLookaheadEvent(const FLocalLLMEvent& Event);
    void PrepareLookaheadChild();
    void AdvanceGroupLookahead();
    void DiscardGroupLookahead();
    bool PromoteLookaheadChild(FName SpeakerId,bool bBackup);
    bool LookaheadSceneStillValid() const;
    bool TryBufferedLookahead();
    bool HandleSceneBufferEvent(const FLocalLLMEvent& Event);
    void DiscardSceneBuffer();
    void RequestScenePlan();
    FLocalLLMSceneRequest BuildSceneRequest() const;
    bool CanSceneCharacterSeePlayer(const ULocalLLMCharacterComponent* Character, const FVector& PlayerLocation) const;
    void HandleScenePlan(const FLocalLLMEvent& Event);
    void ContinueScenePlan();
    void PauseDirectedGroupForPlayer();
    void PrepareGroupSpeaker(FName SpeakerId, bool bPlayerBackup = false);
    void AppendSceneLine(FName SpeakerId,const FString& Text);
    void PrepareScenePlayerBackup();
    void DiscardScenePlayerBackup();
    void TryReleaseScenePlayerBackup(double Now);
    void LogScenePlanDiagnostic(const TCHAR* Phase,const FGuid& Request,const FLocalLLMScenePlan& Plan,bool bApplied) const;
    void LogGroupHandoffState();
    friend class FLocalLLMRouterInterruptionTest;
    friend class FLocalLLMSoftInterruptionRouterTest;
    friend class FLocalLLMGroupRouterTest;
    friend class FLocalLLMAmbientEncounterTest;
    using FEncounterPair = TPair<FName,FName>;
    bool StartGroupConversationInternal(const TArray<FName>& CharacterIds,const FString& Topic,int32 MaximumTurns,bool bAmbient);
    bool CanEnterAmbientScene(const ULocalLLMCharacterComponent* Character) const;
    static bool InMutualSceneHearing(const ULocalLLMCharacterComponent* A,const ULocalLLMCharacterComponent* B,float Scale=1.f);
    bool CanNoticeSceneNpc(const ULocalLLMCharacterComponent* Observer,const ULocalLLMCharacterComponent* Other) const;
    FEncounterPair FindAmbientFounders(double Now=0.0) const;
    void TickAmbientConversations(double Now);
    void CancelAmbientEncounter();
    bool HandleAmbientEncounterEvent(const FLocalLLMEvent& Event);
    void ApplyAmbientEncounter(const FEncounterPair& Pair,const FString& Outcome,bool bCanTalk,double Now);
    bool CanActOnAmbientEncounter(const FEncounterPair& Pair) const;
    bool AdmitNearbySceneNpc();
    bool ValidateGroupParticipants(FString& OutReason) const;
    void PrepareNextGroupTurn();
    void EndGroupConversation(const FString& Reason, bool bCancelSpeaker);
    void IdleGroupExchange(const FString& Reason);
    void RecordGroupSegment(ULocalLLMCharacterComponent* Speaker, const FString& Text);
    bool IsCurrentGroupSession(const FGuid& SessionId) const;
    bool FilterPushToTalkAudio(const TArray<float>& Samples, int32 Rate, int32 Channels);
    bool HasPendingReply(const ULocalLLMCharacterComponent* Character) const;
    struct FPreparedSpeech
    {
        FGuid GenerationRequestId;
        FString Text;
        TArray<FString> Segments;
        TArray<int32> SegmentEnds;
        int32 NextSegment = 0;
        int32 ConfirmedCharacters = 0;
        FGuid SpeechRequestId;
        bool bReady = false;
        bool bHeldForPlayerFloor = false;
        bool bPresentationStarted = false;
        bool bHeldForLookahead = false;
        FGuid GroupConversationId;
        int32 RehearsedIndex = INDEX_NONE;
    };
    void InterruptCharacter(ULocalLLMCharacterComponent* Character);
    void StartNextPreparedSegment(ULocalLLMCharacterComponent* Character);
    void FinishPreparedSpeech(const FGuid& SessionId, bool bInterrupted);
    ULocalLLMMicrophoneComponent* EnsureMicrophoneComponent();
    void DiscoverCharacters();
    void CreatePendingSessions();
    void CreateSessionFor(ULocalLLMCharacterComponent* Character);
    void LogReadinessSummaryIfComplete() const;
    bool BeginPushToTalkForParticipant(ULocalLLMCharacterComponent* Character, bool bExplicitTarget=false);
    ULocalLLMCharacterComponent* ResolveDirectTranscriptRecipient(const FString& Transcript, ULocalLLMCharacterComponent* Fallback) const;
    bool GetAttentionView(FVector& OutLocation, FVector& OutForward) const;
    FString DescribeRecipientSelectionFailure() const;
    float ScoreParticipant(const ULocalLLMCharacterComponent* Character, const FVector& ViewLocation,
        const FVector& ViewForward, float& OutFacing, float& OutProximity, float& OutDistance) const;
    FLocalLLMDialogueParticipant MakeParticipantInfo(const ULocalLLMCharacterComponent* Character) const;
    ULocalLLMCharacterComponent* FindCharacterBySession(const FGuid& SessionId) const;
    ULocalLLMCharacterComponent* FindCharacterById(FName CharacterId) const;
    void BroadcastHearingEvents(const FString& Transcript);

    UFUNCTION()
    void HandleSubsystemEvent(const FLocalLLMEvent& Event);

    UFUNCTION()
    void HandleUserSpeechCaptured(const FString& RawTranscript, float MeasuredNoiseFloorDb,
        float VoiceThresholdDb, float SpeakerSimilarity);
    UFUNCTION() void HandleSceneMicrophoneEvent(const FLocalLLMEvent& Event);

    UPROPERTY(Transient)
    TObjectPtr<ULocalLLMMicrophoneComponent> MicrophoneComponent;

    UPROPERTY(Transient)
    TArray<TObjectPtr<ULocalLLMCharacterComponent>> Participants;

    UPROPERTY(Transient)
    TObjectPtr<ULocalLLMCharacterComponent> FrozenRecipient;
    bool bFrozenRecipientExplicit = false;

    UPROPERTY(Transient)
    TObjectPtr<ULocalLLMCharacterComponent> FocusedRecipient;

    UPROPERTY(Transient)
    TObjectPtr<ULocalLLMCharacterComponent> SoftInterruptionTarget;

    TSharedPtr<FLocalLLMSoftInterruptionDetector> SoftInterruption;
    bool bRoutedPushToTalkHeld = false;

    TWeakObjectPtr<ULocalLLMSubsystem> Subsystem;
    bool bModelReady = false;
    bool bSpeechToTextReady = false;
    FGuid SpeechToTextPreloadRequest;
    double SpeechToTextPreloadStartedAt = 0.0;
    bool bInterruptingDialogue = false;
    TMap<FGuid, FGuid> ActiveDialogueRequests;
    TMap<FGuid, FPreparedSpeech> PreparedSpeech;
    TSet<FGuid> InterruptedRequests;
    UPROPERTY(Transient)
    FLocalLLMGroupConversationState GroupConversation;
    FString GroupTopic;
    FGuid GroupGenerationRequestId;
    FGuid GroupReceiptRequestId;
    double GroupTurnStartedAt = 0.0;
    uint64 GroupContextRevision = 0;
    bool bChangingGroup = false;
    bool bGroupNextTurnPending = false;
    bool bDirectedGroup = false;
    // Nonzero only when this burst has reserved its single closing reply.
    int32 GroupLimitBeforeClosure = 0;
    TArray<FEncounterPair> UsedEncounterPairs;
    FEncounterPair PendingAmbientPair;
    double AmbientPairSince = 0;
    double AmbientStillSince = 0;
    double AmbientLastSample = 0;
    FVector AmbientFirstLocation=FVector::ZeroVector,AmbientSecondLocation=FVector::ZeroVector;
    double NextAmbientScan = 0;
    FGuid AmbientEncounterRequest;
    double AmbientDecisionDeadline = 0;
    bool bAmbientDecisionAllowsTalk = false;
    uint64 AmbientDecisionRevision = 0;
    struct FAmbientRecent { FEncounterPair Pair; double At; FString Outcome; };
    TArray<FAmbientRecent> RecentAmbientEncounters;
    // Diagnostic-only rate limiting; never used to schedule dialogue.
    FString GroupDiagnosticSignature;
    double GroupDiagnosticChangedAt = 0.0;
    double GroupDiagnosticLoggedAt = 0.0;
    bool bWaitingForScenePlayer = false;
    bool bScenePlayerJoined = false;
    TMap<FName,bool> ScenePlayerDetectionOverrides;
    int64 SceneRevision = 0;
    FGuid ScenePlanRequestId;
    FGuid ActiveSceneExecutionId;
    FLocalLLMSceneRequest PendingSceneSnapshot;
    FLocalLLMScenePlan ActiveScenePlan;
    TArray<FLocalLLMSceneLine> SceneDelivered;
    FString ScenePlayerText;
    int32 SceneAudioIndex = 0;
    bool bSceneReplyStartedUnderCue = false;
    double LastSceneCueStartedAt = -1.0;
    int32 SceneStaleRetries = 0;
    TWeakObjectPtr<ULocalLLMCharacterComponent> SceneAudioCharacter;
    // Monotonic, non-blocking gap after confirmed cue completion; never sleep the game thread.
    double SceneAudioNotBefore = 0.0;
    bool bResumeSceneAfterRejectedCapture = false;
    bool bSceneCaptureRejected = false;
    FGuid SceneBackupRequestId;
    FGuid SceneBackupSessionId;
    FLocalLLMSceneRequest SceneBackupSnapshot;
    double SceneBackupNotBefore = 0.0;
    bool bSceneInputPending = false;
    FGuid SceneInputRequestId;
    struct FDeferredHeardSegment {FGuid EntryId;FString Text;TArray<FGuid> Listeners;};
    struct FGroupLookahead
    {
        FLocalLLMExpectedDialogueParent Parent;
        FLocalLLMSceneRequest Snapshot;
        FLocalLLMScenePlan Plan;
        FGuid PlanRequest,ChildRequest,ChildSession,Confirmation;
        TArray<FGuid> Listeners;
        TArray<FDeferredHeardSegment> Delivered;
        bool bPlanReady=false,bParentComplete=false,bParentConfirmed=false;
        int32 BufferedIndex=INDEX_NONE;
    };
    FGroupLookahead GroupLookahead;
    struct FSceneTextBuffer
    {
        FGuid Id,Request;FLocalLLMSceneRequest Root;
        TArray<FLocalLLMEvent> Turns;int32 Next=0,Limit=0;bool bClosed=false;
        TMap<FName,FTransform> Transforms;
    } SceneTextBuffer;
};
