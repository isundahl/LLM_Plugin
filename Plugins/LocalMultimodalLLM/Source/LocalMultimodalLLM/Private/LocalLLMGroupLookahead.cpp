// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMConversationRouterComponent.h"
#include "Dialogue/LocalLLMGrounding.h"
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMCharacterSheet.h"
#include "LocalLLMSubsystem.h"
#include "Dialogue/LocalLLMScenePlanner.h"
#include "Dialogue/LocalLLMLookaheadSafety.h"
#include "Dialogue/LocalLLMConversationDiagnostics.h"
#include "LocalMultimodalLLMModule.h"
#include "GameFramework/Actor.h"

bool ULocalLLMConversationRouterComponent::LookaheadSceneStillValid() const
{
    FString Reason;
    if(!GroupConversation.bActive || !GroupLookahead.Parent.IsSet() || !ValidateGroupParticipants(Reason) ||
        GroupLookahead.Snapshot.ConversationId!=GroupConversation.ConversationId) return false;
    auto Now=BuildSceneRequest(),Then=GroupLookahead.Snapshot;
    // Only this parent's renderer-confirmed segments may change while planning.
    Now.Delivered.Reset();Then.Delivered.Reset();Now.ExpectedParent={};Then.ExpectedParent={};
    return LocalLLMScenePlanner::Encode(Now)==LocalLLMScenePlanner::Encode(Then);
}
void ULocalLLMConversationRouterComponent::BeginGroupLookahead(const FGuid& ParentSession,const FPreparedSpeech& Parent)
{
    if(!bUseGroupReplyLookahead || GroupLookahead.Parent.IsSet() || !GroupConversation.bActive || !Subsystem.IsValid() ||
        bRoutedPushToTalkHeld || bSceneInputPending || GroupConversation.CompletedTurns+1>=GroupConversation.MaximumTurns ||
        Parent.GroupConversationId!=GroupConversation.ConversationId || Parent.bHeldForLookahead || Parent.bHeldForPlayerFloor ||
        !LocalLLMLookaheadSafety::IsSingleSpeakerDraft(Parent.Text,GroupConversation.CharacterIds)) return;
    auto* Speaker=FindCharacterBySession(ParentSession);if(!Speaker) return;
    GroupLookahead.Parent.SessionId=ParentSession;GroupLookahead.Parent.GenerationRequestId=Parent.GenerationRequestId;
    GroupLookahead.Parent.CharacterId=Speaker->ResolveCharacterId();GroupLookahead.Parent.Text=Parent.Text;
    GroupLookahead.Snapshot=BuildSceneRequest();GroupLookahead.Snapshot.ExpectedParent=GroupLookahead.Parent;
    for(FName Id:GroupConversation.CharacterIds) if(Id!=Speaker->ResolveCharacterId())
        GroupLookahead.Listeners.Add(FindCharacterById(Id)->GetSessionId());
    if(bDirectedGroup)
    {
        if(!TryBufferedLookahead()) GroupLookahead.PlanRequest=Subsystem->CoordinateScene(GroupLookahead.Snapshot);
    }
    else
    {
        GroupLookahead.bPlanReady=true;GroupLookahead.Plan.ConversationId=GroupConversation.ConversationId;
        GroupLookahead.Plan.Floor=ELocalLLMSceneFloor::Respond;
        GroupLookahead.Plan.PrimaryResponder=GroupConversation.CharacterIds[(GroupConversation.CompletedTurns+1)%GroupConversation.CharacterIds.Num()];
        PrepareLookaheadChild();
    }
    UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Lookahead began during %s playback preparation"),*GroupLookahead.Parent.CharacterId.ToString());
}
void ULocalLLMConversationRouterComponent::PrepareLookaheadChild()
{
    if(!GroupLookahead.bPlanReady || GroupLookahead.ChildRequest.IsValid() || !Subsystem.IsValid() || !LookaheadSceneStillValid()) return;
    const auto& Plan=GroupLookahead.Plan;
    // Optional prerecorded backchannels are presentation, not prerequisites
    // for drafting the next reply. Never assume they have been heard.
    const bool bBackup=Plan.Floor==ELocalLLMSceneFloor::WaitForPlayer;
    const FName Id=bBackup?Plan.PlayerSilenceBackup:Plan.PrimaryResponder;
    if(Id.IsNone() || Plan.Floor==ELocalLLMSceneFloor::End || Id==GroupLookahead.Parent.CharacterId) return;
    auto* C=FindCharacterById(Id);if(!C || HasPendingReply(C) || !C->BuildSceneParticipant().bMayRespond) return;
    FString Direction=TEXT("Keep your spoken turn to one or two short sentences.");
    Direction+=LocalLLMScenePlanner::SpokenContext(BuildSceneRequest(),Id);
    if(bBackup) Direction+=TEXT("\nPlayer owns the next turn. This is a PRIVATE clarification/continuation ONLY for use if Player remains silent. Do not mention this scheduling condition.");
    if(C->CharacterSheet && C->CharacterSheet->Character.bUseAuthoritativeWorldGrounding)
        Direction+=LocalLLMGrounding::ContinuationRule();
    GroupLookahead.ChildSession=C->GetSessionId();
    if(GroupLookahead.BufferedIndex!=INDEX_NONE)
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Adopting buffered turn %d for %s"),GroupLookahead.BufferedIndex,*Id.ToString());
        GroupLookahead.ChildRequest=Subsystem->AdoptRehearsedTurn(SceneTextBuffer.Id,GroupLookahead.BufferedIndex,GroupLookahead.Parent,C->GetSessionId());
        ++SceneTextBuffer.Next;
    }
    else GroupLookahead.ChildRequest=Subsystem->PrepareLookahead(C->GetSessionId(),Direction,GroupLookahead.Parent,
        bBackup?NAME_None:LocalLLMScenePlanner::KnownNpcReplyAddressee(GroupLookahead.Snapshot,Id));
    FPreparedSpeech P;P.GenerationRequestId=GroupLookahead.ChildRequest;P.GroupConversationId=GroupConversation.ConversationId;P.bHeldForLookahead=true;P.RehearsedIndex=GroupLookahead.BufferedIndex;
    PreparedSpeech.Add(C->GetSessionId(),P);ActiveDialogueRequests.Add(C->GetSessionId(),P.GenerationRequestId);
}
void ULocalLLMConversationRouterComponent::DiscardGroupLookahead()
{
    DiscardSceneBuffer();
    auto Old=MoveTemp(GroupLookahead);GroupLookahead={};
    if(!Old.Parent.IsSet()) return;
    if(Old.ChildRequest.IsValid())
    {
        PreparedSpeech.Remove(Old.ChildSession);ActiveDialogueRequests.Remove(Old.ChildSession);InterruptedRequests.Add(Old.ChildRequest);
        if(Subsystem.IsValid()) Subsystem->Cancel(Old.ChildRequest);
    }
    if(Subsystem.IsValid() && Old.PlanRequest.IsValid()) Subsystem->Cancel(Old.PlanRequest);
    if(!Subsystem.IsValid() || Old.bParentConfirmed) return;
    auto ValidListeners=[&](const TArray<FGuid>& Input)
    {
        TArray<FGuid> Out;for(const auto& Id:Input) if(auto* C=FindCharacterBySession(Id)) if(C->IsDialogueParticipantReady()) Out.Add(Id);return Out;
    };
    // Same immutable ID/listeners as native confirmation makes the race between
    // stop and confirmation idempotent: no duplicate full parent observation.
    if(Old.bParentComplete)
    {
        const auto Listeners=ValidListeners(Old.Listeners);
        if(!Listeners.IsEmpty()) Subsystem->RecordSharedDialogue(Old.Parent.GenerationRequestId,Old.Parent.CharacterId,Old.Parent.Text,Listeners);
    }
    else for(const auto& Segment:Old.Delivered)
    {
        const auto Listeners=ValidListeners(Segment.Listeners);
        if(!Listeners.IsEmpty()) Subsystem->RecordSharedDialogue(Segment.EntryId,Old.Parent.CharacterId,Segment.Text,Listeners);
    }
}
bool ULocalLLMConversationRouterComponent::HandleGroupLookaheadEvent(const FLocalLLMEvent& E)
{
    if(HandleSceneBufferEvent(E)) return true;
    if(!GroupLookahead.Parent.IsSet()) return false;
    if(E.RequestId==GroupLookahead.PlanRequest && GroupLookahead.PlanRequest.IsValid())
    {
        if(E.Type==ELocalLLMEventType::ScenePlanReady)
        {
            LogScenePlanDiagnostic(TEXT("lookahead ready"),E.RequestId,E.ScenePlan,false);
            GroupLookahead.PlanRequest.Invalidate();
            if(!LookaheadSceneStillValid()) {const bool Done=GroupLookahead.bParentComplete;DiscardGroupLookahead();if(Done) PrepareNextGroupTurn();return true;}
            GroupLookahead.Plan=E.ScenePlan;GroupLookahead.bPlanReady=true;PrepareLookaheadChild();AdvanceGroupLookahead();return true;
        }
        if(E.Type==ELocalLLMEventType::Error)
        {
            UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s lookahead decision failed request=%s: %s"),
                *GroupConversation.ConversationId.ToString(),*E.RequestId.ToString(),*LocalLLMConversationDiagnostics::SingleLine(E.Text,512));
            const bool Done=GroupLookahead.bParentComplete;DiscardGroupLookahead();if(Done) PrepareNextGroupTurn();return true;
        }
    }
    if(E.RequestId==GroupLookahead.Confirmation && GroupLookahead.Confirmation.IsValid())
    {
        if(E.Type==ELocalLLMEventType::DialogueParentConfirmed)
        {
            UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s lookahead parent confirmed request=%s child=%s"),
                *GroupConversation.ConversationId.ToString(),*E.RequestId.ToString(),*GroupLookahead.ChildRequest.ToString());
            GroupLookahead.bParentConfirmed=true;GroupLookahead.Confirmation.Invalidate();AdvanceGroupLookahead();return true;
        }
        if(E.Type==ELocalLLMEventType::Error) {UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Lookahead confirmation failed: %s"),*E.Text);DiscardGroupLookahead();PrepareNextGroupTurn();return true;}
    }
    if(E.RequestId==GroupLookahead.ChildRequest && GroupLookahead.ChildRequest.IsValid() &&
        (E.Type==ELocalLLMEventType::Error || E.Type==ELocalLLMEventType::TurnCompleted))
    {UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Lookahead child retired: %s"),*E.Text);const bool Done=GroupLookahead.bParentComplete;DiscardGroupLookahead();if(Done) PrepareNextGroupTurn();return true;}
    return false;
}
void ULocalLLMConversationRouterComponent::AdvanceGroupLookahead()
{
    // The confirmed draft is already reserved by an applied handoff. Do not
    // apply its plan a second time while a prerecorded cue is playing.
    if(ActiveSceneExecutionId.IsValid()) return;
    // A previous speaker may still be draining its final audio callback when
    // chosen as a future listener/respondent. Retry once it is genuinely idle;
    // otherwise a valid cached return turn silently falls back to regeneration.
    if(GroupLookahead.Parent.IsSet() && GroupLookahead.bPlanReady && !bRoutedPushToTalkHeld && !bSceneInputPending)
        PrepareLookaheadChild();
    if(!GroupLookahead.Parent.IsSet() || !GroupLookahead.bParentComplete || !GroupLookahead.bPlanReady ||
        bRoutedPushToTalkHeld || bSceneInputPending) return;
    if(!LookaheadSceneStillValid()) {DiscardGroupLookahead();PrepareNextGroupTurn();return;}
    if(bDirectedGroup && AdmitNearbySceneNpc())
    {
        // A draft built for the old roster cannot speak for the new group.
        DiscardGroupLookahead();PrepareNextGroupTurn();return;
    }
    if(GroupLookahead.ChildRequest.IsValid())
    {
        const auto* P=PreparedSpeech.Find(GroupLookahead.ChildSession);
        if(!P || !P->bReady) return;
        if(!LocalLLMLookaheadSafety::IsSingleSpeakerDraft(P->Text,GroupConversation.CharacterIds))
        {DiscardGroupLookahead();PrepareNextGroupTurn();return;}
        if(!GroupLookahead.bParentConfirmed)
        {
            if(!GroupLookahead.Confirmation.IsValid()) GroupLookahead.Confirmation=Subsystem->ConfirmDialogueParent(
                GroupLookahead.Parent,GroupLookahead.ChildSession,GroupLookahead.ChildRequest,GroupLookahead.Listeners);
            return;
        }
    }
    // Parent receipt is now authoritative. Rebase only the revision, never the
    // chosen identity/actions. Revalidate asset availability before applying.
    const auto Plan=GroupLookahead.Plan;const auto Child=GroupLookahead.ChildRequest;
    if(!Child.IsValid()) DiscardGroupLookahead(); // Publish fully delivered parent before normal generation.
    if(!bDirectedGroup)
    {
        if(!PromoteLookaheadChild(Plan.PrimaryResponder,false)) PrepareGroupSpeaker(Plan.PrimaryResponder);
        return;
    }
    FLocalLLMEvent Ready;Ready.Type=ELocalLLMEventType::ScenePlanReady;Ready.RequestId=FGuid::NewGuid();Ready.ScenePlan=Plan;
    GroupConversation.CurrentSpeakerId=NAME_None;
    Ready.ScenePlan.Revision=SceneRevision;ScenePlanRequestId=Ready.RequestId;PendingSceneSnapshot=BuildSceneRequest();
    HandleScenePlan(Ready);
}
bool ULocalLLMConversationRouterComponent::PromoteLookaheadChild(const FName SpeakerId,const bool bBackup)
{
    if(!GroupLookahead.bParentConfirmed || !GroupLookahead.ChildRequest.IsValid() || !GroupConversation.bActive) return false;
    auto* C=FindCharacterBySession(GroupLookahead.ChildSession);auto* P=PreparedSpeech.Find(GroupLookahead.ChildSession);
    if(!C || C->ResolveCharacterId()!=SpeakerId || !P || !P->bReady || !C->BuildSceneParticipant().bMayRespond) return false;
    const auto Generation=GroupLookahead.ChildRequest,Session=GroupLookahead.ChildSession;
    const FString Text=P->Text;P->bHeldForLookahead=false;P->bHeldForPlayerFloor=bBackup;
    GroupLookahead={};
    if(bBackup)
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s lookahead promoted to PRIVATE Player-silence backup -> %s request=%s (held, not spoken)"),
            *GroupConversation.ConversationId.ToString(),*SpeakerId.ToString(),*Generation.ToString());
        SceneBackupRequestId=Generation;SceneBackupSessionId=Session;SceneBackupSnapshot=BuildSceneRequest();return true;
    }
    bGroupNextTurnPending=false;
    GroupGenerationRequestId=Generation;GroupReceiptRequestId.Invalidate();GroupConversation.CurrentSpeakerId=SpeakerId;
    GroupConversation.bWaitingForPlayer=false;FocusedRecipient=C;GroupTurnStartedAt=FPlatformTime::Seconds();
    UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s lookahead reply released -> %s turn=%d/%d request=%s"),
        *GroupConversation.ConversationId.ToString(),*SpeakerId.ToString(),GroupConversation.CompletedTurns+1,GroupConversation.MaximumTurns,*Generation.ToString());
    OnGroupConversationChanged.Broadcast(GroupConversation);
    if(!GroupConversation.bActive || GroupGenerationRequestId!=Generation || bRoutedPushToTalkHeld || bSceneInputPending) return true;
    OnCharacterText.Broadcast(Generation,Session,SpeakerId,Text);
    if(GroupConversation.bActive && GroupGenerationRequestId==Generation && !bRoutedPushToTalkHeld && !bSceneInputPending)
    {BeginGroupLookahead(Session,PreparedSpeech.FindChecked(Session));StartNextPreparedSegment(C);}
    return true;
}

void ULocalLLMConversationRouterComponent::DiscardSceneBuffer()
{
    const auto Id=SceneTextBuffer.Id,Request=SceneTextBuffer.Request;SceneTextBuffer={};
    if(Subsystem.IsValid())
    {
        if(Request.IsValid())Subsystem->Cancel(Request);
        if(Id.IsValid())Subsystem->Cancel(Id);
    }
}
bool ULocalLLMConversationRouterComponent::TryBufferedLookahead()
{
    if(!bDirectedGroup || GroupBufferedTurns<2 || !Subsystem.IsValid() || !GroupLookahead.Parent.IsSet())return false;
    if(GroupLookahead.bPlanReady)return true; // Later rehearsal events cannot replace this handoff's plan.
    // Compare current real scene, not speculative text. Delivered progress and the
    // source NPC's geometry naturally change; player geometry/eligibility does not.
    auto Stable=[](FLocalLLMSceneRequest R)
    {
        R.Revision=0;R.Delivered.Reset();R.ExpectedParent={};R.Conditional.Reset();
        R.SpatialRelations.RemoveAll([](const auto& S){return S.From!=TEXT("Player");});
        return LocalLLMScenePlanner::Encode(R);
    };
    bool Moved=false;
    for(const auto& Pair:SceneTextBuffer.Transforms)
    {
        const auto* C=FindCharacterById(Pair.Key);const auto* A=C?C->GetOwner():nullptr;
        if(!A || FVector::DistSquared(A->GetActorLocation(),Pair.Value.GetLocation())>2500.0 ||
            FVector::DotProduct(A->GetActorForwardVector(),Pair.Value.GetRotation().GetForwardVector())<0.95)Moved=true;
    }
    if(SceneTextBuffer.Id.IsValid() && (Moved || Stable(SceneTextBuffer.Root)!=Stable(BuildSceneRequest())))
    {UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Scene buffer snapshot changed"));DiscardSceneBuffer();}
    if(!SceneTextBuffer.Id.IsValid())
    {
        SceneTextBuffer.Id=FGuid::NewGuid();SceneTextBuffer.Root=GroupLookahead.Snapshot;
        for(const auto& P:SceneTextBuffer.Root.Participants)
            if(const auto* C=FindCharacterById(P.CharacterId))if(const auto* A=C->GetOwner())SceneTextBuffer.Transforms.Add(P.CharacterId,A->GetActorTransform());
        SceneTextBuffer.Limit=FMath::Min(FMath::Clamp(GroupBufferedTurns,2,6),GroupConversation.MaximumTurns-GroupConversation.CompletedTurns-1);
        if(SceneTextBuffer.Limit<1){SceneTextBuffer={};return false;}
        SceneTextBuffer.Request=Subsystem->RehearseScene(SceneTextBuffer.Root,SceneTextBuffer.Id,SceneTextBuffer.Limit);
        return true;
    }
    if(!SceneTextBuffer.Turns.IsValidIndex(SceneTextBuffer.Next))
    {
        if(SceneTextBuffer.Request.IsValid())return true;
        DiscardSceneBuffer();return false; // Horizon exhausted; normal lookahead continues.
    }
    const auto Turn=SceneTextBuffer.Turns[SceneTextBuffer.Next];
    if(Turn.Text.IsEmpty())DiscardSceneBuffer(); // Boundary is consumed once through the ordinary handoff.
    GroupLookahead.Plan=Turn.ScenePlan;GroupLookahead.bPlanReady=true;
    if(!Turn.Text.IsEmpty())GroupLookahead.BufferedIndex=SceneTextBuffer.Next;
    // Boundary (Player/End/reaction) has no cached reply. Existing handoff owns it.
    PrepareLookaheadChild();AdvanceGroupLookahead();return true;
}
bool ULocalLLMConversationRouterComponent::HandleSceneBufferEvent(const FLocalLLMEvent& E)
{
    if(!SceneTextBuffer.Request.IsValid() || E.RequestId!=SceneTextBuffer.Request)return false;
    if(E.Type!=ELocalLLMEventType::SceneRehearsalReady && E.Type!=ELocalLLMEventType::Error)return true;
    SceneTextBuffer.Request.Invalidate();
    if(E.Type==ELocalLLMEventType::Error || E.SceneBufferId!=SceneTextBuffer.Id ||
        E.SceneBufferIndex!=SceneTextBuffer.Turns.Num() || !LookaheadSceneStillValid())
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Scene rehearsal discarded; returning to one-turn lookahead: %s"),*E.Text);
        DiscardSceneBuffer();
        if(GroupLookahead.Parent.IsSet() && !GroupLookahead.bPlanReady)
            GroupLookahead.PlanRequest=Subsystem->CoordinateScene(GroupLookahead.Snapshot);
        return true;
    }
    SceneTextBuffer.Turns.Add(E);
    LogScenePlanDiagnostic(TEXT("rehearsal ready"),E.RequestId,E.ScenePlan,false);
    SceneTextBuffer.bClosed=E.ScenePlan.Floor!=ELocalLLMSceneFloor::Respond || !E.ScenePlan.Reactions.IsEmpty();
    TryBufferedLookahead();
    if(SceneTextBuffer.Id.IsValid() && !SceneTextBuffer.bClosed && SceneTextBuffer.Turns.Num()<SceneTextBuffer.Limit)
        SceneTextBuffer.Request=Subsystem->RehearseScene(SceneTextBuffer.Root,SceneTextBuffer.Id,0);
    return true;
}
