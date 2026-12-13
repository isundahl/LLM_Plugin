// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"
#include "LocalLLMTypes.h"
#include "Dialogue/LocalLLMDecisionHarness.h"

using FLocalLLMEventSink = TFunction<void(FLocalLLMEvent&&)>;

#if WITH_DEV_AUTOMATION_TESTS
/** Maintainer probe only: no worker/Blueprint API and no production decision policy. */
struct FLocalLLMDecisionProbeResult
{
    FString Error, Choice, UnrestrictedTopPiece;
    TArray<double> Probabilities;
    int32 PromptTokens = 0, ReusedTokens = 0, HistoryMessages = 0;
    bool bFullReset = false, bHistoryUnchanged = false;
    double TotalMs = 0, PrefillMs = 0, ActivationMs = 0, ScoringMs = 0, AllowedMass = 0;
    int64 SavedSequenceBytes = 0;
};
struct FLocalLLMCacheAudit
{
    bool bPrefixOnly = false, bActive = false;
    int32 RetainedTokens = 0;
    FString History;
};
/** Synthetic game-owned action snapshot for the native planner experiment only. */
struct FLocalLLMPlannerActionProbe
{
    enum class EState { CanRequest, Blocked, ConfirmedComplete };
    FString Id, Description, Evidence;
    EState State=EState::Blocked;
};
struct FLocalLLMPlannerActionTrace
{
    FString Draft, SafetyVerdict, Decision;
};
#endif
// Shared private control decoder. These are not public Blueprint/provider promises.
struct FLocalLLMStructuredProbeResult
{
    FString Text,Error;
    double TotalMs=0;
    int32 GeneratedTokens=0;
    bool bHistoryUnchanged=false;
};
/** Cooperative, per-job limits. No changes to the loaded model's normal generation settings. */
struct FLocalLLMBackgroundProbeBudget
{
    int32 OutputTokens=384, ThinkingTokens=0;
    double TotalMs=12000, ThinkingMs=1000;
    bool bVerifyGreedy=false, bUnconstrained=false, bCapturePrompt=false, bUseMtp=true, bVerifyMtpTarget=false;
    bool bRetainPrompt=false,bProfilePhases=false,bColdPrompt=false;
    /** Count-only test observer, e.g. request cancellation after real decoder progress. No private text. */
    TFunction<void(int32)> TokenProgress;
};
struct FLocalLLMBackgroundProbeResult : FLocalLLMStructuredProbeResult
{
    int32 ThinkingTokens=0;
    double ThinkingMs=0;
    bool bAborted=false, bThinkingForcedClosed=false, bComplete=false;
    int32 GrammarFallbacks=0, VerifiedGrammarTokens=0;
    double SamplingMs=0;
    // Opt-in synthetic maintainer audit only; never populated by normal runtime requests.
    FString RenderedPrompt;
    int32 PromptTokens=0;
    int32 MtpDrafted=0,MtpAccepted=0,MtpBatches=0;
    int32 MtpReferenceTokens=0;
    double MtpReferenceMaxLogitDifference=0,MtpReferenceMaxChoiceGap=0;
    double FormatMs=0,TokenizeMs=0,ActivationMs=0,PrefillMs=0,DecodeMs=0,SamplerSetupMs=0,CleanupMs=0;
    int32 ReusedTokens=0,RetainedPromptTokens=0;
    bool bFullReset=false;
};
/** Internal phase counters; only the development audit API exposes these. */
struct FLocalLLMSceneProbeResult
{
    int32 Evaluations = 0, PromptTokens = 0, ReusedTokens = 0, FullResets = 0;
    int32 GeneratedTokens = 0;
    double PrefillMs = 0, GenerationMs = 0, FirstChoiceMs = 0;
    double PresentationMs = 0, SpeakerMs = 0;
    double FirstPresentationReadyMs = 0;
    int32 PresentationSlots = 0;
    FString RawPlan;
};
class ILocalMultimodalBackend
{
public:
    virtual ~ILocalMultimodalBackend() = default;
    virtual void LoadModel(const FLocalLLMModelConfig& Config, const FGuid& RequestId) = 0;
    virtual void UnloadModel(const FGuid& RequestId) = 0;
    virtual void CreateSession(const FGuid& SessionId, const FLocalLLMCharacterProfile& Character, const FGuid& RequestId) = 0;
    virtual void UpdateSession(const FGuid& SessionId, const FLocalLLMCharacterProfile& Character, const FGuid& RequestId) = 0;
    virtual void DestroySession(const FGuid& SessionId, const FGuid& RequestId) = 0;
    virtual void UpdateWorldContext(const FLocalLLMWorldContext& World, const FGuid& RequestId) = 0;
    virtual void UpdateTools(const TArray<FLocalLLMToolDefinition>& Tools, const FGuid& RequestId) = 0;
    virtual void SubmitToolResult(const FGuid& SessionId, const FGuid& ToolCallId, const FString& ResultJson, bool bSuccess, const FGuid& RequestId) = 0;
    virtual void SubmitText(const FGuid& SessionId, const FString& Prompt, const FGuid& RequestId) = 0;
    virtual void PrepareDialogue(const FGuid& SessionId, const FString& Prompt, const FGuid& RequestId,
        bool bSceneDirection = false,FName ReplyAddressee=NAME_None,bool bNpcPairOpening=false,
        FName GroupInputSpeaker=NAME_None) = 0;
    virtual void RecordDialogueObservation(const FGuid& SessionId, FName SpeakerId,
        const FString& PresentedText, const FGuid& RequestId) = 0;
    virtual void RecordSharedDialogue(const FGuid& EntryId, FName SpeakerId,
        const FString& PresentedText, const TArray<FGuid>& ListenerSessions, const FGuid& RequestId, bool bPlayerSpeech = false) = 0;
    virtual void ReportDialoguePresentation(const FGuid& SessionId, const FGuid& GenerationRequestId,
        int32 PresentedCharacters, ELocalLLMDialoguePresentationStatus Status, const FGuid& RequestId) = 0;
    virtual void SubmitImage(const FGuid& SessionId, const FLocalLLMImageInput& Image, const FString& Prompt, const FGuid& RequestId) = 0;
    virtual void SubmitAudio(const FGuid& SessionId, const FLocalLLMAudioInput& Audio, const FString& Prompt, const FGuid& RequestId) = 0;
    virtual bool SupportsNativeAudio() const = 0;
    virtual void EvaluateRelationship(const FGuid& SessionId, bool bApplyChanges, const FGuid& RequestId) = 0;
    virtual void SetRelationshipRating(const FGuid& SessionId, FName CriterionName, int32 Rating, const FGuid& RequestId) = 0;
    virtual void CompactConversation(const FGuid& SessionId, const FGuid& RequestId) = 0;
    virtual void UndoLastConversationTurn(const FGuid& SessionId, const FGuid& RequestId) = 0;
    virtual void Cancel(const FGuid& RequestId) = 0;
    virtual void ResetConversation(const FGuid& SessionId, const FGuid& RequestId) = 0;
    virtual void CoordinateScene(const FLocalLLMSceneRequest& Scene, const FGuid& RequestId) = 0;
    virtual void DecideAmbientEncounter(const FString& Context,bool bCanTalk,const FGuid& RequestId) = 0;
    virtual void PrepareLookahead(const FGuid& SessionId, const FString& Direction,
        const FLocalLLMExpectedDialogueParent& Parent, const FGuid& RequestId,FName ReplyAddressee=NAME_None) = 0;
    virtual void ConfirmDialogueParent(const FLocalLLMExpectedDialogueParent& Parent,
        const FGuid& ChildSession, const FGuid& ChildGeneration, const TArray<FGuid>& Listeners, const FGuid& RequestId) = 0;
    // Internal text-only rehearsal. Backends without it retain ordinary one-turn lookahead.
    virtual bool SupportsSceneRehearsal() const { return false; }
    virtual void RehearseScene(const FLocalLLMSceneRequest&,const FGuid&,int32,const FGuid& RequestId)
    { }
    virtual void AdoptRehearsedTurn(const FGuid&,int32,const FLocalLLMExpectedDialogueParent&,
        const FGuid&,const FGuid&) { }
    /** Lowest-priority, cancellable maintenance. False means busy/aborted; retry after backoff. */
    virtual bool EnrichCharacter(const FGuid&,const FGuid&,bool bRetainMemory=true,bool bGenerateBrief=true) { return true; }
#if WITH_EDITOR
    virtual FLocalLLMBackgroundProbeResult GenerateEditorCharacterDraft(const FGuid&,const FString&,const FString&)
    { FLocalLLMBackgroundProbeResult Out;Out.Error=TEXT("Character drafting is unavailable on this backend.");return Out; }
#endif
#if WITH_DEV_AUTOMATION_TESTS
    /** Empty choices primes the real session prompt only; otherwise score single-token option codes. */
    virtual FLocalLLMDecisionProbeResult ProbeDecision(const FGuid& SessionId, const FString& DataAndQuestion,
        const TArray<FString>& Choices, bool bCold, bool bSystemHarness, bool bFewShot = false,
        ELocalLLMDecisionTask Task = ELocalLLMDecisionTask::Legacy, bool bSemanticGrounding = false)
    {
        FLocalLLMDecisionProbeResult Result;
        Result.Error = TEXT("Decision probe is unsupported by this backend");
        return Result;
    }
    virtual FLocalLLMCacheAudit AuditCommittedCache(const FGuid& SessionId) { return {}; }
    virtual FString AuditEnrichment(const FGuid& SessionId) { return {}; }
    virtual bool ProbeActionAwareEnrichment(const FGuid&,const FGuid&,
        const TArray<FLocalLLMPlannerActionProbe>&,FLocalLLMPlannerActionTrace&,bool bActionOnly) { return false; }
    /** Restore exact previously spoken words in a text-only regression fixture. */
    virtual bool ReplayOwnSpeechForTest(const FGuid&,const FString&,const FGuid&,bool bCaptureReceipt=false) { return false; }
    /** Experiment-only prompt data; never recorded as dialogue or lore. */
    virtual bool SetReplyCardForTest(const FGuid&,const FString&,const FGuid&) { return false; }
    /** Offline diagnostic ceiling only: hands the turn's correct objective to the model. */
    virtual bool SetProbeObjectiveForTest(const FGuid&,const FString&,const FGuid&) { return false; }
    /** Matched probe: supply public discussion progress only to the NPC floor decision. */
    virtual void CoordinateSceneWithProgressForTest(const FLocalLLMSceneRequest& Scene,
        const FString&,bool,const FGuid& RequestId) { CoordinateScene(Scene,RequestId); }
    /** Keep delivered history fixed; change only the highlighted latest spoken turn. */
    virtual void CoordinateSceneWithSpokenTurnForTest(const FLocalLLMSceneRequest& Scene,
        const FString&,const FGuid& RequestId,bool bNarrowHandoff=false,bool bPreserveBackup=false)
    { CoordinateScene(Scene,RequestId); }
    enum class EPersonaProbeLane : uint8
    {
        Off, Baseline, Minimal, IdentityOnly, Structured, LeanRecent, LeanRecall, LeanSpeakerAware, LeanOwnSpeech,
        LeanNativeChat, FusedTranscript, SplitTranscript, FusedTranscriptState, FusedTranscriptAuthoritativeState, FusedTranscriptObjective,
        RuntimeReplyRoles, RuntimeReportedSpeech, RuntimeCompactTranscript, RuntimeAttributionReading,
        RuntimePlayerActorFrame, RuntimeGroupChat, RuntimeGroupChatAddress
    };
    /** Local offline fixture override; never enabled on a real player session. */
    virtual bool ConfigurePersonaProbe(const FGuid&,EPersonaProbeLane,FName,const FString&,const FString&,const FGuid&)
    { return false; }
    virtual FString ReadPersonaProbePrompt(const FGuid&) const { return {}; }
    /** Offline A/B only: replace writing guidance without disabling evidence or action guards. */
    virtual bool EnableImprovWritingForTest(const FGuid&,const FGuid&) { return false; }
    /** Move one authored fact's reminder; never change the authored profile or stored history. */
    virtual bool PlaceBackgroundFactForTest(const FGuid&,const FString&,bool,const FGuid&) { return false; }
    /** Offline structured-prose probe only; generated control text never enters spoken history. */
    virtual FLocalLLMStructuredProbeResult ProbeStructured(const FGuid&,const FString&,const FString&,int32)
    { FLocalLLMStructuredProbeResult R;R.Error=TEXT("Structured probe unsupported");return R; }
    virtual FLocalLLMBackgroundProbeResult ProbeBackground(const FGuid&,const FString&,const FString&,
        const FLocalLLMBackgroundProbeBudget&)
    { FLocalLLMBackgroundProbeResult R;R.Error=TEXT("Background probe unsupported");return R; }
    /** Replay a synthetic, already-rendered Gemma fixture through the bounded control decoder. */
    virtual FLocalLLMBackgroundProbeResult ProbeRenderedGemma(const FGuid&,const FString&,
        const FLocalLLMBackgroundProbeBudget&)
    { FLocalLLMBackgroundProbeResult R;R.Error=TEXT("Rendered Gemma probe unsupported");return R; }
    virtual FLocalLLMSceneProbeResult AuditLastScene() const { return {}; }
#endif
};

using FLocalLLMCancelCheck = TFunction<bool()>;

TUniquePtr<ILocalMultimodalBackend> CreateLocalLLMBackend(
    ELocalLLMBackend Backend,
    FLocalLLMEventSink EventSink,
    FLocalLLMCancelCheck CancelCheck);
TUniquePtr<ILocalMultimodalBackend> CreateLlamaCppBackend(FLocalLLMEventSink EventSink, FLocalLLMCancelCheck CancelCheck);
