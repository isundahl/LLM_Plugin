// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
// Included inside FLlamaCppBackend. All operations run on the one inference worker.
virtual bool SupportsSceneRehearsal() const override { return true; }
virtual void RehearseScene(const FLocalLLMSceneRequest& Input,const FGuid& BufferId,
    const int32 MaximumTurns,const FGuid& RequestId) override
{
    if(CancelCheck()){Error(RequestId,TEXT("Queued rehearsal cancelled before start"));return;}
    if(!EnsureLoaded(RequestId)) return;
    FString Failure;
    if(!LocalLLMScenePlanner::ValidateRequest(Input,Failure) || !Tools.IsEmpty() ||
        !Input.ExpectedParent.IsSet() || MaximumTurns<0 || MaximumTurns>6)
    {Error(RequestId,TEXT("Rehearsal requires a bounded tool-free scene and native anchor: ")+Failure);return;}
    if(!SceneRehearsal.Id.IsValid())
    {
        if(MaximumTurns==0 || !BufferId.IsValid() || !MatchesExpectedParent(Input.ExpectedParent) || Input.ExpectedParent.Text.Len()>2048)
        {Error(RequestId,TEXT("Rehearsal anchor is stale or too large"));return;}
        FSceneRehearsal New;New.Id=BufferId;New.Scene=Input;New.Limit=MaximumTurns;
        int64 BaselineCharacters=0;
        for(const auto& P:Input.Participants)
        {
            const auto* S=Sessions.Find(P.SessionId);
            if(!S || S->Character.CharacterId!=P.CharacterId ||
                (P.SessionId!=Input.ExpectedParent.SessionId && (S->Presentation.IsPending() || S->PendingRollback.IsSet())) ||
                S->Character.DevelopedCanon.bEnableCharacterProposals)
            {Error(RequestId,TEXT("Rehearsal needs matching idle listeners and no canon proposals"));return;}
            FCharacterSessionState Base;Base.Character=S->Character;Base.History=S->History;
            Base.CompactedMemory=S->CompactedMemory;Base.CompactedTurnCount=S->CompactedTurnCount;
            BaselineCharacters+=Base.CompactedMemory.Len();
            for(const auto& H:Base.History)BaselineCharacters+=H.GetAttributedContent().Len();
            if(BaselineCharacters>131072){Error(RequestId,TEXT("Rehearsal baseline exceeds 128K text characters"));return;}
            New.Baselines.Add(P.SessionId,MoveTemp(Base));
        }
        SceneRehearsal=MoveTemp(New);
    }
    if(SceneRehearsal.Id!=BufferId || SceneRehearsal.bClosed || SceneRehearsal.Turns.Num()>=SceneRehearsal.Limit ||
        SceneRehearsal.Scene.ConversationId!=Input.ConversationId)
    {Error(RequestId,TEXT("Rehearsal branch is closed, exhausted or replaced"));return;}
    SceneRehearsal.Requests.Add(RequestId);
    // One command rehearses ONE turn, returning to foreground scheduling between turns.
    // Temporary sessions share the loaded model. They never publish their history/events.
    TArray<FGuid> Scratch;
    FLocalLLMSceneRequest Scene=SceneRehearsal.Scene;
    Scene.Conditional.Add({Scene.ExpectedParent.CharacterId,Scene.ExpectedParent.Text});
    for(const auto& T:SceneRehearsal.Turns)Scene.Conditional.Add({T.Plan.PrimaryResponder,T.Text});
    const auto Last=Scene.Conditional.Last();
    Scene.Conditional.Pop(); // Current conditional line has its own ExpectedParent field.
    FLocalLLMEvent CapturedPlan,CapturedReply;FString ErrorText;
    auto SavedSink=EventSink;
    EventSink=[&](FLocalLLMEvent&& E)
    {
        if(E.Type==ELocalLLMEventType::Error)ErrorText=E.Text;
        else if(E.Type==ELocalLLMEventType::ScenePlanReady)CapturedPlan=MoveTemp(E);
        else if(E.Type==ELocalLLMEventType::DialoguePrepared)CapturedReply=MoveTemp(E);
    };
    ON_SCOPE_EXIT
    {
        EventSink=MoveTemp(SavedSink);
        for(const auto& Id:Scratch){InvalidateSessionContext(Id);Sessions.Remove(Id);}
    };
    for(auto& P:Scene.Participants)
    {
        const FGuid Real=P.SessionId,Id=FGuid::NewGuid();Scratch.Add(Id);
        FCharacterSessionState Copy=SceneRehearsal.Baselines.FindChecked(Real);
        P.SessionId=Id;
        // A quoted hypothetical continuation, not a committed observation/claim.
        Copy.Character.CustomSystemPrompt+=TEXT("\nYou are rehearsing a CONDITIONAL conversation. Future lines in this direction are not yet heard, executed actions or world facts. Speak only as your own character if the whole dependency chain is eventually delivered.");
        Sessions.Add(Id,MoveTemp(Copy));
        if(P.CharacterId==Last.SpeakerId)
        {
            Scene.ExpectedParent.SessionId=Id;Scene.ExpectedParent.CharacterId=Last.SpeakerId;
            Scene.ExpectedParent.GenerationRequestId=FGuid::NewGuid();Scene.ExpectedParent.Text=Last.Text;
            FLocalLLMDialoguePresentationState State;State.GenerationRequestId=Scene.ExpectedParent.GenerationRequestId;
            State.SessionId=Id;State.CharacterId=P.CharacterId;State.GeneratedText=Last.Text;State.bSceneDirection=true;
            Sessions.FindChecked(Id).Presentation.Begin(State);
        }
    }
    CoordinateScene(Scene,RequestId);
    FRehearsedTurn Turn;Turn.Plan=CapturedPlan.ScenePlan;
    if(ErrorText.IsEmpty() && CapturedPlan.Type!=ELocalLLMEventType::ScenePlanReady)ErrorText=TEXT("Rehearsal produced no plan");
    // Do not speculate beyond player floors or authored reactions. Their actual outcome
    // is a dependency, not an excuse to assume consent or synthesize fake cue receipts.
    const bool Boundary=Turn.Plan.Floor!=ELocalLLMSceneFloor::Respond || !Turn.Plan.Reactions.IsEmpty();
    if(ErrorText.IsEmpty() && !Boundary && !CancelCheck())
    {
        const auto* P=Scene.Participants.FindByPredicate([&](const auto& X){return X.CharacterId==Turn.Plan.PrimaryResponder;});
        if(!P)ErrorText=TEXT("Unknown rehearsed responder");
        else
        {
            const FString Direction=FString(TEXT("[Private conditional scene rehearsal, not player speech]\n"))+
                LocalLLMScenePlanner::SpokenContext(Scene,P->CharacterId,true)+
                TEXT("\nAssuming those conditional lines finish, keep your spoken turn to one or two short sentences.")+
                LocalLLMGrounding::ConversationReplyFrame(P->CharacterId,LocalLLMScenePlanner::InputSpeaker(Scene));
            const FName Peer=LocalLLMScenePlanner::KnownNpcReplyAddressee(Scene,P->CharacterId);
            TGuardValue<FString> PeerLine(Sessions.FindChecked(P->SessionId).RehearsalPeerLine,
                Peer==Last.SpeakerId?Last.Text:FString());
            PrepareDialogue(P->SessionId,Direction,RequestId,true,Peer);
            Turn.Text=CapturedReply.Presentation.GeneratedText;
            TArray<FName> Names;for(const auto& Person:Scene.Participants)Names.Add(Person.CharacterId);
            if(Turn.Text.Len()>2048 || !LocalLLMLookaheadSafety::IsSingleSpeakerDraft(Turn.Text,Names))
                ErrorText=TEXT("Rehearsed text exceeded its limit or failed the single-speaker guard");
        }
    }
    if(CancelCheck())ErrorText=TEXT("Rehearsal cancelled");
    if(!ErrorText.IsEmpty())
    {SceneRehearsal={};SavedSink(MakeEvent(ELocalLLMEventType::Error,RequestId,ErrorText));return;}
    SceneRehearsal.bClosed=Boundary;
    const int32 Index=SceneRehearsal.Turns.Add(MoveTemp(Turn));
    const auto& Added=SceneRehearsal.Turns[Index];
    FLocalLLMEvent Ready=MakeEvent(ELocalLLMEventType::SceneRehearsalReady,RequestId,Added.Text);
    Ready.SceneBufferId=BufferId;Ready.SceneBufferIndex=Index;Ready.ScenePlan=Added.Plan;
    SavedSink(MoveTemp(Ready));
}

virtual void AdoptRehearsedTurn(const FGuid& BufferId,const int32 Index,
    const FLocalLLMExpectedDialogueParent& Parent,const FGuid& SessionId,const FGuid& RequestId) override
{
    if(CancelCheck()){Error(RequestId,TEXT("Queued rehearsal adoption cancelled before start"));return;}
    auto* S=FindSession(SessionId,RequestId);
    if(!S)return;
    if(BufferId!=SceneRehearsal.Id || Index!=SceneRehearsal.Adopted || !SceneRehearsal.Turns.IsValidIndex(Index) ||
        !MatchesExpectedParent(Parent) || SessionId==Parent.SessionId || S->PendingRollback.IsSet())
    {Error(RequestId,TEXT("Rehearsed turn has stale, out-of-order or busy dependencies"),SessionId);return;}
    auto& Turn=SceneRehearsal.Turns[Index];
    const FName ExpectedSpeaker=Index?SceneRehearsal.Turns[Index-1].Plan.PrimaryResponder:SceneRehearsal.Scene.ExpectedParent.CharacterId;
    const FString& ExpectedText=Index?SceneRehearsal.Turns[Index-1].Text:SceneRehearsal.Scene.ExpectedParent.Text;
    const FGuid ExpectedGeneration=Index?SceneRehearsal.Turns[Index-1].ActualGeneration:SceneRehearsal.Scene.ExpectedParent.GenerationRequestId;
    if(Parent.CharacterId!=ExpectedSpeaker || Parent.Text!=ExpectedText || Parent.GenerationRequestId!=ExpectedGeneration ||
        S->Character.CharacterId!=Turn.Plan.PrimaryResponder || Turn.Text.IsEmpty() ||
        Turn.Plan.Floor!=ELocalLLMSceneFloor::Respond || !Turn.Plan.Reactions.IsEmpty())
    {Error(RequestId,TEXT("Rehearsed line does not match its exact parent and actor"),SessionId);return;}
    for(const auto& Pair:Sessions)if(Pair.Value.ExpectedParent.IsSet())
    {Error(RequestId,TEXT("Only one rehearsed turn may await presentation"),SessionId);return;}
    BeginConversationTurn(*S);S->ExpectedParent=Parent;
    FLocalLLMDialoguePresentationState State;State.GenerationRequestId=RequestId;State.SessionId=SessionId;
    State.CharacterId=S->Character.CharacterId;State.DialogueEventId=S->ActiveDialogueEventId;
    State.GeneratedText=Turn.Text;State.bSceneDirection=true;State.StoredMessageCount=S->History.Num();S->Presentation.Begin(State);
    Turn.ActualGeneration=RequestId;++SceneRehearsal.Adopted;
    FLocalLLMEvent E=MakeEvent(ELocalLLMEventType::DialoguePrepared,RequestId,{},SessionId,State.CharacterId);
    E.Presentation=MoveTemp(State);EventSink(MoveTemp(E));
}
