// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Backends/ILocalMultimodalBackend.h"
#include "Dialogue/LocalLLMPresentationLedger.h"
#include "Dialogue/LocalLLMSharedTranscript.h"

namespace
{
struct FMockHistoryTurn
{
    FString Text;
    FLocalLLMSharedTranscript::FEntry SharedObservation;
    FMockHistoryTurn() = default;
    FMockHistoryTurn(const FString& InText) : Text(InText) {}
    FMockHistoryTurn(FLocalLLMSharedTranscript::FEntry InEntry) : SharedObservation(MoveTemp(InEntry)) {}
};

FLocalLLMEvent MakeTextEvent(const ELocalLLMEventType Type, const FGuid& RequestId, FString Text = {}, const FGuid& SessionId = {}, const FName CharacterId = NAME_None)
{
    FLocalLLMEvent Event;
    Event.Type = Type;
    Event.RequestId = RequestId;
    Event.SessionId = SessionId;
    Event.CharacterId = CharacterId;
    Event.Text = MoveTemp(Text);
    return Event;
}

class FMockLocalLLMBackend final : public ILocalMultimodalBackend
{
public:
    explicit FMockLocalLLMBackend(FLocalLLMEventSink&& InEventSink) : EventSink(MoveTemp(InEventSink)) {}
    virtual void CoordinateScene(const FLocalLLMSceneRequest&, const FGuid& RequestId) override
    {
        EventSink(MakeTextEvent(ELocalLLMEventType::Error,RequestId,
            TEXT("Scene coordination requires the native model; mock never substitutes a semantic choice")));
    }
    virtual void DecideAmbientEncounter(const FString&,bool bCanTalk,const FGuid& RequestId) override
    {
        EventSink(MakeTextEvent(ELocalLLMEventType::AmbientEncounterDecided,RequestId,
            bCanTalk?TEXT("talk"):TEXT("greet"),{},NAME_None));
    }
    virtual void PrepareLookahead(const FGuid&, const FString&, const FLocalLLMExpectedDialogueParent&, const FGuid& R,FName) override
    { EventSink(MakeTextEvent(ELocalLLMEventType::Error,R,TEXT("Native lookahead is not simulated by Mock"))); }
    virtual void ConfirmDialogueParent(const FLocalLLMExpectedDialogueParent&,const FGuid&,const FGuid&,const TArray<FGuid>&,const FGuid& R) override
    { EventSink(MakeTextEvent(ELocalLLMEventType::Error,R,TEXT("Native parent confirmation requires the native model"))); }

    virtual void LoadModel(const FLocalLLMModelConfig& Config, const FGuid& RequestId) override
    {
        for (const TPair<FGuid, FLocalLLMPresentationLedger>& Pair : Presentations)
            FinalizePendingPresentation(Pair.Key, RequestId);
        bLoaded = true;
        Presentations.Reset();
        EventSink(MakeTextEvent(ELocalLLMEventType::ModelLoaded, RequestId,
            Config.ModelPath.IsEmpty() ? TEXT("Mock backend loaded") : FString::Printf(TEXT("Mock backend loaded: %s"), *Config.DisplayName)));
    }
    virtual void UnloadModel(const FGuid& RequestId) override
    {
        for (const TPair<FGuid, FLocalLLMPresentationLedger>& Pair : Presentations)
            FinalizePendingPresentation(Pair.Key, RequestId);
        bLoaded = false;
        Presentations.Reset();
        EventSink(MakeTextEvent(ELocalLLMEventType::ModelUnloaded, RequestId));
    }
    virtual void CreateSession(const FGuid& SessionId, const FLocalLLMCharacterProfile& Character, const FGuid& RequestId) override
    {
        FinalizePendingPresentation(SessionId, RequestId);
        Sessions.Add(SessionId, Character);
        Presentations.Remove(SessionId);
        EventSink(MakeTextEvent(ELocalLLMEventType::SessionCreated, RequestId, TEXT("Session created"), SessionId, Character.CharacterId));
    }
    virtual void UpdateSession(const FGuid& SessionId, const FLocalLLMCharacterProfile& Character, const FGuid& RequestId) override
    {
        FinalizePendingPresentation(SessionId, RequestId);
        Sessions.Add(SessionId, Character);
        EventSink(MakeTextEvent(ELocalLLMEventType::SessionCreated, RequestId, TEXT("Session updated"), SessionId, Character.CharacterId));
    }
    virtual void DestroySession(const FGuid& SessionId, const FGuid& RequestId) override
    {
        const FName CharacterId = Sessions.FindRef(SessionId).CharacterId;
        Sessions.Remove(SessionId);
        Presentations.Remove(SessionId);
        Histories.Remove(SessionId);
        EventSink(MakeTextEvent(ELocalLLMEventType::SessionDestroyed, RequestId, TEXT("Session destroyed"), SessionId, CharacterId));
    }
    virtual void UpdateWorldContext(const FLocalLLMWorldContext& World, const FGuid& RequestId) override
    {
        SharedWorld = World;
        for (const TPair<FGuid, FLocalLLMPresentationLedger>& Pair : Presentations)
            FinalizePendingPresentation(Pair.Key, RequestId);
        EventSink(MakeTextEvent(ELocalLLMEventType::TurnCompleted, RequestId, TEXT("Shared world context updated")));
    }
    virtual void UpdateTools(const TArray<FLocalLLMToolDefinition>& InTools, const FGuid& RequestId) override
    {
        for (const TPair<FGuid, FLocalLLMPresentationLedger>& Pair : Presentations)
            FinalizePendingPresentation(Pair.Key, RequestId);
        Tools = InTools;
        EventSink(MakeTextEvent(ELocalLLMEventType::TurnCompleted, RequestId, TEXT("Tool registry updated")));
    }
    virtual void SubmitToolResult(const FGuid& SessionId, const FGuid&, const FString& ResultJson, bool, const FGuid& RequestId) override
    {
        SubmitText(SessionId, FString::Printf(TEXT("Mock tool result: %s"), *ResultJson), RequestId);
    }
    virtual void SubmitText(const FGuid& SessionId, const FString& Prompt, const FGuid& RequestId) override
    {
        if (!EnsureLoaded(RequestId)) return;
        if (!EnsureAvailable(SessionId, RequestId)) return;
        const FName CharacterId = Sessions.FindRef(SessionId).CharacterId;
        const FString Response = FString::Printf(TEXT("Mock response: %s"), *Prompt);
        Histories.FindOrAdd(SessionId).Add(Prompt);
        Histories.FindOrAdd(SessionId).Add(Response);
        EventSink(MakeTextEvent(ELocalLLMEventType::TextDelta, RequestId, Response, SessionId, CharacterId));
        EventSink(MakeTextEvent(ELocalLLMEventType::TurnCompleted, RequestId, {}, SessionId, CharacterId));
    }
    virtual void PrepareDialogue(const FGuid& SessionId, const FString& Prompt, const FGuid& RequestId,
        const bool bSceneDirection = false,FName = NAME_None,bool = false,FName = NAME_None) override
    {
        if (!EnsureLoaded(RequestId) || !EnsureAvailable(SessionId, RequestId)) return;
        const FLocalLLMCharacterProfile& Character = Sessions.FindChecked(SessionId);
        if (!Tools.IsEmpty() || (Character.bUseGeneratedContext && Character.DevelopedCanon.bEnableCharacterProposals))
        {
            EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId,
                TEXT("Prepared dialogue currently requires a tool-free session"), SessionId));
            return;
        }
        FLocalLLMDialoguePresentationState State;
        State.GenerationRequestId = RequestId;
        State.SessionId = SessionId;
        State.CharacterId = Sessions.FindChecked(SessionId).CharacterId;
        State.DialogueEventId = FGuid::NewGuid();
        State.PlayerText = bSceneDirection ? FString() : Prompt;
        State.bSceneDirection = bSceneDirection;
        State.GeneratedText = FString::Printf(TEXT("Mock response: %s"), *Prompt);
        State.StoredMessageCount = Histories.FindOrAdd(SessionId).Num();
        Presentations.FindOrAdd(SessionId).Begin(State);
        FLocalLLMEvent Prepared = MakeTextEvent(ELocalLLMEventType::DialoguePrepared, RequestId,
            TEXT("Dialogue prepared; awaiting presentation receipt"), SessionId, State.CharacterId);
        Prepared.Presentation = State;
        Prepared.DialogueEventId = State.DialogueEventId;
        EventSink(MoveTemp(Prepared));
    }
    virtual void ReportDialoguePresentation(const FGuid& SessionId, const FGuid& GenerationRequestId,
        const int32 PresentedCharacters, const ELocalLLMDialoguePresentationStatus Status,
        const FGuid& RequestId) override
    {
        FLocalLLMPresentationLedger* Ledger = Presentations.Find(SessionId);
        FString ReceiptError;
        if (!Ledger || !Ledger->ApplyReceipt(GenerationRequestId, PresentedCharacters, Status, ReceiptError))
        {
            EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId,
                Ledger ? ReceiptError : TEXT("No prepared reply exists for this session"), SessionId));
            return;
        }
        FLocalLLMDialoguePresentationState State = Ledger->GetState();
        TArray<FMockHistoryTurn>& History = Histories.FindOrAdd(SessionId);
        if (!Ledger->IsPending())
        {
            if (!State.PlayerText.IsEmpty()) History.Add(State.PlayerText);
            const FString AssistantText = Ledger->GetAssistantHistoryText();
            if (!AssistantText.IsEmpty()) History.Add(AssistantText);
        }
        State.StoredMessageCount = History.Num();
        FLocalLLMEvent Updated = MakeTextEvent(ELocalLLMEventType::DialoguePresentationUpdated, RequestId,
            State.PresentedText, SessionId, State.CharacterId);
        Updated.Presentation = State;
        Updated.DialogueEventId = State.DialogueEventId;
        EventSink(MoveTemp(Updated));
        if (!Ledger->IsPending())
        {
            FLocalLLMEvent Completed = MakeTextEvent(ELocalLLMEventType::TurnCompleted, GenerationRequestId,
                Status == ELocalLLMDialoguePresentationStatus::Discarded ? TEXT("Unpresented scene draft discarded") :
                Status == ELocalLLMDialoguePresentationStatus::Interrupted
                    ? TEXT("Presented dialogue interrupted") : TEXT("Presented dialogue completed"),
                SessionId, State.CharacterId);
            Completed.Presentation = State;
            Completed.DialogueEventId = State.DialogueEventId;
            EventSink(MoveTemp(Completed));
        }
    }
    virtual void RecordDialogueObservation(const FGuid& SessionId, const FName SpeakerId,
        const FString& PresentedText, const FGuid& RequestId) override
    {
        RecordSharedDialogue(FGuid::NewGuid(), SpeakerId, PresentedText, { SessionId }, RequestId);
    }
    virtual void RecordSharedDialogue(const FGuid& EntryId, const FName SpeakerId,
        const FString& PresentedText, const TArray<FGuid>& ListenerSessions, const FGuid& RequestId, bool bPlayerSpeech = false) override
    {
        for (const FGuid& SessionId : ListenerSessions)
        {
            if (!EnsureAvailable(SessionId, RequestId)) return;
            if (SpeakerId == Sessions.FindChecked(SessionId).CharacterId)
            {
                EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId, TEXT("Self observation is invalid"), SessionId));
                return;
            }
        }
        FString ReceiptError;
        bool bNew = false;
        const auto Entry = SharedTranscript.Record(EntryId, SpeakerId, PresentedText, ListenerSessions, ReceiptError, &bNew, bPlayerSpeech);
        if (!Entry)
        {
            EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId, ReceiptError));
            return;
        }
        for (const FGuid& SessionId : ListenerSessions)
        {
            if (bNew) Histories.FindOrAdd(SessionId).Add(Entry);
            EventSink(MakeTextEvent(ELocalLLMEventType::DialogueObservationRecorded, RequestId,
                PresentedText, SessionId, Sessions.FindChecked(SessionId).CharacterId));
        }
    }

    virtual void SubmitImage(const FGuid& SessionId, const FLocalLLMImageInput&, const FString& Prompt, const FGuid& RequestId) override
    {
        SubmitText(SessionId, FString::Printf(TEXT("[Mock image] %s"), *Prompt), RequestId);
    }
    virtual void SubmitAudio(const FGuid& SessionId, const FLocalLLMAudioInput& Audio, const FString& Prompt, const FGuid& RequestId) override
    {
        if (!EnsureLoaded(RequestId)) return;
        if (!EnsureAvailable(SessionId, RequestId)) return;
        const double Duration = static_cast<double>(Audio.Samples.Num()) / static_cast<double>(Audio.SampleRate * Audio.NumChannels);
        const FName CharacterId = Sessions.FindRef(SessionId).CharacterId;
        Histories.FindOrAdd(SessionId).Add(Prompt);
        Histories.FindOrAdd(SessionId).Add(FString::Printf(TEXT("Mock audio response (%.2f seconds): %s"), Duration, *Prompt));
        EventSink(MakeTextEvent(ELocalLLMEventType::TextDelta, RequestId,
            FString::Printf(TEXT("Mock audio response (%.2f seconds): %s"), Duration, *Prompt), SessionId, CharacterId));
        EventSink(MakeTextEvent(ELocalLLMEventType::TurnCompleted, RequestId, {}, SessionId, CharacterId));
    }
    virtual bool SupportsNativeAudio() const override { return true; }
    virtual void EvaluateRelationship(const FGuid& SessionId, const bool bApplyChanges, const FGuid& RequestId) override
    {
        if (!EnsureAvailable(SessionId, RequestId)) return;
        FLocalLLMCharacterProfile* Character = Sessions.Find(SessionId);
        if (!Character)
        {
            EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId, TEXT("Character session does not exist"), SessionId));
            return;
        }
        FLocalLLMEvent Event = MakeTextEvent(ELocalLLMEventType::RelationshipEvaluated, RequestId,
            TEXT("Mock evaluator returned no relationship change"), SessionId, Character->CharacterId);
        Event.Relationship.TargetId = Character->RelationshipEvaluation.TargetId;
        Event.Relationship.TargetDisplayName = Character->RelationshipEvaluation.TargetDisplayName;
        Event.Relationship.Confidence = 2;
        Event.Relationship.bApplied = bApplyChanges;
        for (const FLocalLLMRelationshipCriterion& Criterion : Character->RelationshipEvaluation.Criteria)
        {
            FLocalLLMRelationshipCriterionResult Result;
            Result.Name = Criterion.Name;
            Result.PreviousRating = Criterion.Rating;
            Result.NewRating = Criterion.Rating;
            Event.Relationship.Criteria.Add(Result);
        }
        EventSink(MoveTemp(Event));
    }
    virtual void SetRelationshipRating(const FGuid& SessionId, const FName CriterionName, const int32 Rating, const FGuid& RequestId) override
    {
        if (!EnsureAvailable(SessionId, RequestId)) return;
        FLocalLLMCharacterProfile* Character = Sessions.Find(SessionId);
        if (!Character)
        {
            EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId, TEXT("Character session does not exist"), SessionId));
            return;
        }
        for (FLocalLLMRelationshipCriterion& Criterion : Character->RelationshipEvaluation.Criteria)
        {
            if (Criterion.Name.IsEqual(CriterionName))
            {
                const int32 PreviousRating = Criterion.Rating;
                Criterion.Rating = FMath::Clamp(Rating, 0, 10);
                FLocalLLMEvent Event = MakeTextEvent(ELocalLLMEventType::RelationshipEvaluated, RequestId,
                    TEXT("Relationship rating updated"), SessionId, Character->CharacterId);
                Event.Relationship.TargetId = Character->RelationshipEvaluation.TargetId;
                Event.Relationship.TargetDisplayName = Character->RelationshipEvaluation.TargetDisplayName;
                Event.Relationship.bApplied = true;
                FLocalLLMRelationshipCriterionResult Result;
                Result.Name = Criterion.Name;
                Result.PreviousRating = PreviousRating;
                Result.SuggestedDelta = Criterion.Rating - PreviousRating;
                Result.AppliedDelta = Result.SuggestedDelta;
                Result.NewRating = Criterion.Rating;
                Event.Relationship.Criteria.Add(Result);
                EventSink(MoveTemp(Event));
                return;
            }
        }
        EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId, TEXT("Relationship criterion does not exist"), SessionId, Character->CharacterId));
    }
    virtual void CompactConversation(const FGuid& SessionId, const FGuid& RequestId) override
    {
        if (!EnsureAvailable(SessionId, RequestId)) return;
        EventSink(MakeTextEvent(ELocalLLMEventType::ConversationCompacted, RequestId,
            TEXT("Mock conversation compacted"), SessionId, Sessions.FindRef(SessionId).CharacterId));
    }
    virtual void UndoLastConversationTurn(const FGuid& SessionId, const FGuid& RequestId) override
    {
        const bool bWasPending = Presentations.Contains(SessionId) && Presentations[SessionId].IsPending();
        Presentations.Remove(SessionId);
        FLocalLLMEvent Event = MakeTextEvent(ELocalLLMEventType::ConversationTurnUndone, RequestId,
            TEXT("Mock conversation turn undone"), SessionId, Sessions.FindRef(SessionId).CharacterId);
        Event.Rollback.bUndone = true;
        Event.Rollback.RemovedMessageCount = bWasPending ? 0 : FMath::Min(2, Histories.FindOrAdd(SessionId).Num());
        if (Event.Rollback.RemovedMessageCount > 0)
            Histories[SessionId].SetNum(Histories[SessionId].Num() - Event.Rollback.RemovedMessageCount);
        Event.Rollback.DialogueEventId = FGuid::NewGuid();
        Event.DialogueEventId = Event.Rollback.DialogueEventId;
        EventSink(MoveTemp(Event));
    }
    virtual void Cancel(const FGuid& RequestId) override
    {
        for (const TPair<FGuid, FLocalLLMPresentationLedger>& Pair : Presentations)
            if (Pair.Value.IsPending() && Pair.Value.GetState().GenerationRequestId == RequestId)
            {
                FinalizePendingPresentation(Pair.Key, RequestId);
                return;
            }
        EventSink(MakeTextEvent(ELocalLLMEventType::TurnCompleted, RequestId, TEXT("Cancelled")));
    }
    virtual void ResetConversation(const FGuid& SessionId, const FGuid& RequestId) override
    {
        Presentations.Remove(SessionId);
        Histories.Remove(SessionId);
        EventSink(MakeTextEvent(ELocalLLMEventType::TurnCompleted, RequestId, TEXT("Conversation reset"), SessionId, Sessions.FindRef(SessionId).CharacterId));
    }

private:
    void FinalizePendingPresentation(const FGuid& SessionId, const FGuid& RequestId)
    {
        FLocalLLMPresentationLedger* Ledger = Presentations.Find(SessionId);
        if (!Ledger || !Ledger->IsPending()) return;
        const FLocalLLMDialoguePresentationState State = Ledger->GetState();
        ReportDialoguePresentation(SessionId, State.GenerationRequestId, State.PresentedText.Len(),
            State.bSceneDirection && State.Status==ELocalLLMDialoguePresentationStatus::Ready && State.PresentedText.IsEmpty()
                ? ELocalLLMDialoguePresentationStatus::Discarded : ELocalLLMDialoguePresentationStatus::Interrupted, RequestId);
    }
    bool EnsureAvailable(const FGuid& SessionId, const FGuid& RequestId)
    {
        if (!Sessions.Contains(SessionId) ||
            (Presentations.Contains(SessionId) && Presentations[SessionId].IsPending()))
        {
            EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId,
                TEXT("Session is missing or a prepared reply is awaiting its final presentation receipt"), SessionId));
            return false;
        }
        return true;
    }
    bool EnsureLoaded(const FGuid& RequestId)
    {
        if (bLoaded) return true;
        EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId, TEXT("No model is loaded")));
        return false;
    }
    FLocalLLMEventSink EventSink;
    bool bLoaded = false;
    TMap<FGuid, FLocalLLMCharacterProfile> Sessions;
    TMap<FGuid, FLocalLLMPresentationLedger> Presentations;
    TMap<FGuid, TArray<FMockHistoryTurn>> Histories;
    FLocalLLMSharedTranscript SharedTranscript;
    FLocalLLMWorldContext SharedWorld;
    TArray<FLocalLLMToolDefinition> Tools;
};

class FUnavailableLlamaCppBackend final : public ILocalMultimodalBackend
{
public:
    explicit FUnavailableLlamaCppBackend(FLocalLLMEventSink&& InEventSink) : EventSink(MoveTemp(InEventSink)) {}
    virtual void CoordinateScene(const FLocalLLMSceneRequest&,const FGuid& RequestId) override {ReportUnavailable(RequestId);}
    virtual void DecideAmbientEncounter(const FString&,bool,const FGuid& RequestId) override {ReportUnavailable(RequestId);}
    virtual void PrepareLookahead(const FGuid&,const FString&,const FLocalLLMExpectedDialogueParent&,const FGuid& R,FName) override {ReportUnavailable(R);}
    virtual void ConfirmDialogueParent(const FLocalLLMExpectedDialogueParent&,const FGuid&,const FGuid&,const TArray<FGuid>&,const FGuid& R) override {ReportUnavailable(R);}
    virtual void LoadModel(const FLocalLLMModelConfig&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void UnloadModel(const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void CreateSession(const FGuid&, const FLocalLLMCharacterProfile&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void UpdateSession(const FGuid&, const FLocalLLMCharacterProfile&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void DestroySession(const FGuid&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void UpdateWorldContext(const FLocalLLMWorldContext&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void UpdateTools(const TArray<FLocalLLMToolDefinition>&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void SubmitToolResult(const FGuid&, const FGuid&, const FString&, bool, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void SubmitText(const FGuid&, const FString&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void PrepareDialogue(const FGuid&, const FString&, const FGuid& RequestId, bool = false,FName = NAME_None,bool = false,FName = NAME_None) override { ReportUnavailable(RequestId); }
    virtual void RecordDialogueObservation(const FGuid&, FName, const FString&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void RecordSharedDialogue(const FGuid&, FName, const FString&, const TArray<FGuid>&, const FGuid& RequestId, bool = false) override { ReportUnavailable(RequestId); }
    virtual void ReportDialoguePresentation(const FGuid&, const FGuid&, int32,
        ELocalLLMDialoguePresentationStatus, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void SubmitImage(const FGuid&, const FLocalLLMImageInput&, const FString&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void SubmitAudio(const FGuid&, const FLocalLLMAudioInput&, const FString&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual bool SupportsNativeAudio() const override { return false; }
    virtual void EvaluateRelationship(const FGuid&, bool, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void SetRelationshipRating(const FGuid&, FName, int32, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void CompactConversation(const FGuid&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void UndoLastConversationTurn(const FGuid&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void Cancel(const FGuid& RequestId) override { ReportUnavailable(RequestId); }
    virtual void ResetConversation(const FGuid&, const FGuid& RequestId) override { ReportUnavailable(RequestId); }

private:
    void ReportUnavailable(const FGuid& RequestId)
    {
#if LOCAL_MULTIMODAL_LLM_WITH_LLAMA
        EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId,
            TEXT("llama.cpp artifacts were detected, but the native backend adapter has not been implemented yet.")));
#else
        EventSink(MakeTextEvent(ELocalLLMEventType::Error, RequestId,
            TEXT("llama.cpp support is not compiled in. Add pinned LlamaCpp artifacts before selecting this backend.")));
#endif
    }
    FLocalLLMEventSink EventSink;
};
}

TUniquePtr<ILocalMultimodalBackend> CreateLocalLLMBackend(
    const ELocalLLMBackend Backend,
    FLocalLLMEventSink EventSink,
    FLocalLLMCancelCheck CancelCheck)
{
    switch (Backend)
    {
    case ELocalLLMBackend::Mock:
        return MakeUnique<FMockLocalLLMBackend>(MoveTemp(EventSink));
    case ELocalLLMBackend::LlamaCpp:
#if LOCAL_MULTIMODAL_LLM_WITH_LLAMA
        return CreateLlamaCppBackend(MoveTemp(EventSink), MoveTemp(CancelCheck));
#else
        return MakeUnique<FUnavailableLlamaCppBackend>(MoveTemp(EventSink));
#endif
    default:
        checkNoEntry();
        return MakeUnique<FMockLocalLLMBackend>(MoveTemp(EventSink));
    }
}
