// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMConversationRouterComponent.h"
#include "Dialogue/LocalLLMScenePlanner.h"
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMCharacterSheet.h"
#include "LocalLLMSubsystem.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "LocalMultimodalLLMModule.h"
#include "LocalLLMMicrophoneComponent.h"
#include "Dialogue/LocalLLMSceneHandoff.h"
#include "Dialogue/LocalLLMConversationDiagnostics.h"

void ULocalLLMConversationRouterComponent::SetScenePlayerDetection(FName Id,bool bDetected)
{
    if(!Id.IsNone() && Id!=TEXT("Player")) ScenePlayerDetectionOverrides.Add(Id,bDetected);
}
void ULocalLLMConversationRouterComponent::ClearScenePlayerDetection(FName Id)
{
    ScenePlayerDetectionOverrides.Remove(Id);
}
bool ULocalLLMConversationRouterComponent::CanSceneCharacterSeePlayer(
    const ULocalLLMCharacterComponent* Character,const FVector& PlayerLocation) const
{
    if(!Character || !IsValid(Character->GetOwner()) || !GetWorld()) return false;
    if(const bool* Override=ScenePlayerDetectionOverrides.Find(Character->ResolveCharacterId())) return *Override;
    const AActor* Actor=Character->GetOwner();
    FVector Eye;FRotator Facing;Actor->GetActorEyesViewPoint(Eye,Facing);
    // Generic MetaHuman actors have no Pawn eye offset. Use their upper bounds,
    // not a ground-level ray; real Pawn/custom eyes remain authoritative.
    if(Eye.Equals(Actor->GetActorLocation()))
    {
        FVector Center,Extent;Actor->GetActorBounds(true,Center,Extent);
        if(Extent.Z>0) Eye.Z=Center.Z+Extent.Z*0.5;
    }
    const FVector Delta=PlayerLocation-Eye;
    if(Delta.ContainsNaN() || FVector::DotProduct(Facing.Vector(),Delta.GetSafeNormal())<0.5f) return false;
    const AActor* PlayerActor=AttentionSourceActor;
    const auto* Controller=GetWorld()->GetFirstPlayerController();
    if(!PlayerActor && Controller) PlayerActor=Controller->GetPawn();
    if(IsValid(PlayerActor) && PlayerActor->IsHidden()) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LocalLLMScenePlayerSight),false,Actor);
    if(IsValid(PlayerActor)) Query.AddIgnoredActor(PlayerActor);
    if(Controller && Controller->GetPawn()) Query.AddIgnoredActor(Controller->GetPawn());
    return !GetWorld()->LineTraceTestByChannel(Eye,PlayerLocation,ECC_Visibility,Query);
}

void ULocalLLMConversationRouterComponent::AppendSceneLine(const FName Id,const FString& Text)
{
    SceneDelivered.Add({Id,Text}); ++SceneRevision;
    int32 Total=0; for(const auto& L:SceneDelivered) Total+=L.Text.Len();
    while(SceneDelivered.Num()>32 || Total>16384)
    {Total-=SceneDelivered[0].Text.Len();SceneDelivered.RemoveAt(0);}
}
FLocalLLMSceneRequest ULocalLLMConversationRouterComponent::BuildSceneRequest() const
{
    FLocalLLMSceneRequest R; R.ConversationId=GroupConversation.ConversationId; R.Revision=SceneRevision;
    R.Topic=GroupTopic; R.Delivered=SceneDelivered; R.MaximumAudibleReactions=FMath::Clamp(MaximumAudibleSceneReactions,0,2);
    R.bAllowPlayerSilenceBackup=bPreparePlayerSilenceBackup && !GroupLimitBeforeClosure;
    FVector PlayerLocation,PlayerForward;
    const auto* Controller=GetWorld()?GetWorld()->GetFirstPlayerController():nullptr;
    const bool bHasPlayerView=(IsValid(AttentionSourceActor) || (Controller && Controller->IsLocalController())) &&
        GetAttentionView(PlayerLocation,PlayerForward) && !PlayerLocation.ContainsNaN() && !PlayerForward.ContainsNaN();
    R.bPlayerInHearingRange=bHasPlayerView && !GroupConversation.CharacterIds.IsEmpty();
    const FName SourceId=GroupLookahead.Parent.IsSet()?GroupLookahead.Parent.CharacterId:
        (!GroupConversation.CurrentSpeakerId.IsNone()?GroupConversation.CurrentSpeakerId:LocalLLMScenePlanner::InputSpeaker(R));
    const auto* Source=FindCharacterById(SourceId);
    auto AddGeometry=[&](FName From,FName To,const FVector& A,const FVector& AF,const FVector& B,const FVector& BF)
    {
        const FVector Delta=B-A;const double Distance=Delta.Size();
        if(!FMath::IsFinite(Distance) || AF.ContainsNaN() || BF.ContainsNaN()) return;
        const FVector Direction=Delta.GetSafeNormal(); FLocalLLMSceneSpatialRelation S;S.From=From;S.To=To;
        // Avoid replanning for sub-centimeter camera jitter. No semantic ranking.
        S.DistanceCentimeters=FMath::Clamp(FMath::RoundToFloat(float(Distance/50))*50,0.0f,1000000.0f);
        S.FromFacingTo=FMath::RoundToFloat(float(FVector::DotProduct(AF.GetSafeNormal(),Direction))*4)/4;
        S.ToFacingFrom=FMath::RoundToFloat(float(FVector::DotProduct(BF.GetSafeNormal(),-Direction))*4)/4;
        R.SpatialRelations.Add(S);
    };
    if(Subsystem.IsValid() || WorldSheet)
    {
        const auto& W=Subsystem.IsValid()?Subsystem->GetSharedWorldContext():WorldSheet->World;
        R.PublicWorldContext=W.WorldName+TEXT("\n")+W.SettingDescription+TEXT("\n")+W.CurrentLocation+TEXT("\n")+W.CurrentSituation;
        for(const auto& F:W.CanonicalFacts) R.PublicWorldContext+=TEXT("\n")+F.Key+TEXT(": ")+F.Value;
    }
    for(FName Id:GroupConversation.CharacterIds)
        if(const auto* C=FindCharacterById(Id))
        {
            auto P=C->BuildSceneParticipant();
            if(R.MaximumAudibleReactions==0) P.Transitions.RemoveAll([](const auto& A){return A.bIncludesAudio;});
            R.Participants.Add(MoveTemp(P));
            const auto* Actor=C->GetOwner();
            if(!IsValid(Actor)) {R.bPlayerInHearingRange=false;continue;}
            if(bHasPlayerView)
            {
                const double Distance=FVector::Dist(PlayerLocation,Actor->GetActorLocation());
                // Shared scene input must be hearable by every active group member.
                if(!C->bCanHear || !FMath::IsFinite(Distance) || !FMath::IsFinite(C->HearingRadiusCentimeters) ||
                    Distance>C->HearingRadiusCentimeters) R.bPlayerInHearingRange=false;
                // Proximity is a bound, not omniscient perception. Unnoticed
                // eavesdroppers contribute no location/facing to the model.
                if(FMath::IsFinite(Distance) && Distance<=C->HearingRadiusCentimeters &&
                    CanSceneCharacterSeePlayer(C,PlayerLocation)) R.PlayerDetectedBy.Add(Id);
            }
            if(Source && Source!=C && IsValid(Source->GetOwner()))
                AddGeometry(SourceId,Id,Source->GetOwner()->GetActorLocation(),Source->GetOwner()->GetActorForwardVector(),
                    Actor->GetActorLocation(),Actor->GetActorForwardVector());
        }
        else R.bPlayerInHearingRange=false;
    R.bPlayerParticipating=bScenePlayerJoined && R.bPlayerInHearingRange;
    R.bPlayerAvailable=R.bPlayerInHearingRange && (R.bPlayerParticipating || !R.PlayerDetectedBy.IsEmpty());
    if(bHasPlayerView)
        for(FName Id:GroupConversation.CharacterIds)
            if(R.bPlayerParticipating || R.PlayerDetectedBy.Contains(Id))
                if(const auto* C=FindCharacterById(Id)) if(IsValid(C->GetOwner()))
                    AddGeometry(TEXT("Player"),Id,PlayerLocation,PlayerForward,C->GetOwner()->GetActorLocation(),C->GetOwner()->GetActorForwardVector());
    return R;
}
void ULocalLLMConversationRouterComponent::RequestScenePlan()
{
    if(!GroupConversation.bActive || !Subsystem.IsValid() || ScenePlanRequestId.IsValid()) return;
    DiscardScenePlayerBackup();
    bGroupNextTurnPending=false;
    if(!GroupLimitBeforeClosure) AdmitNearbySceneNpc(); // Keep the same audience for a closing reply.
    GroupGenerationRequestId.Invalidate(); GroupReceiptRequestId.Invalidate();
    GroupConversation.CurrentSpeakerId=NAME_None;
    PendingSceneSnapshot=BuildSceneRequest(); FString Failure;
    TArray<FString> Eligibility;
    for(const auto& P:PendingSceneSnapshot.Participants)
        Eligibility.Add(FString::Printf(TEXT("%s:reply=%d,state=%s"),*P.CharacterId.ToString(),
            LocalLLMScenePlanner::MayRespond(PendingSceneSnapshot,P),*P.CurrentState.ToString()));
    UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s NPC eligibility: [%s]"),
        *GroupConversation.ConversationId.ToString(),*FString::Join(Eligibility,TEXT("; ")));
    if(LocalLLMScenePlanner::InputSpeaker(PendingSceneSnapshot)==TEXT("Player") &&
        !PendingSceneSnapshot.Participants.ContainsByPredicate([&](const auto& P){return LocalLLMScenePlanner::MayRespond(PendingSceneSnapshot,P);}))
        UE_LOG(LogLocalLLMConversationRouter,Warning,TEXT("Player input reached the group but no NPC is eligible to answer. Check Can Respond, Auto Speak Generated Dialogue and occupied scene presentation states."));
    UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s player eligibility: hearing=%d joined=%d detected_by=[%s] offered=%d last_speaker=%s"),
        *GroupConversation.ConversationId.ToString(),PendingSceneSnapshot.bPlayerInHearingRange,PendingSceneSnapshot.bPlayerParticipating,
        *FString::JoinBy(PendingSceneSnapshot.PlayerDetectedBy,TEXT(","),[](FName Id){return Id.ToString();}),
        LocalLLMScenePlanner::MayYieldToPlayer(PendingSceneSnapshot),*LocalLLMScenePlanner::InputSpeaker(PendingSceneSnapshot).ToString());
    if(!LocalLLMScenePlanner::ValidateRequest(PendingSceneSnapshot,Failure))
    {EndGroupConversation(Failure,true);return;}
    ScenePlanRequestId=Subsystem->CoordinateScene(PendingSceneSnapshot);
    UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s decision requested request=%s revision=%lld player_available=%d delivered_segments=%d"),
        *GroupConversation.ConversationId.ToString(),*ScenePlanRequestId.ToString(),SceneRevision,
        PendingSceneSnapshot.bPlayerAvailable,SceneDelivered.Num());
    GroupConversation.bCoordinatingScene=true; GroupConversation.bWaitingForPlayer=false;
    GroupTurnStartedAt=FPlatformTime::Seconds(); bWaitingForScenePlayer=false;
    OnGroupConversationChanged.Broadcast(GroupConversation);
}
void ULocalLLMConversationRouterComponent::HandleScenePlan(const FLocalLLMEvent& Event)
{
    if(!GroupConversation.bActive || !bDirectedGroup || Event.RequestId!=ScenePlanRequestId ||
        Event.ScenePlan.ConversationId!=GroupConversation.ConversationId) return;
    ScenePlanRequestId.Invalidate();
    bGroupNextTurnPending=false;
    GroupConversation.bCoordinatingScene=false;
    FString Reason;
    if(!ValidateGroupParticipants(Reason)) {EndGroupConversation(Reason,true);return;}
    if(Event.ScenePlan.Revision!=SceneRevision || LocalLLMScenePlanner::Encode(BuildSceneRequest())!=LocalLLMScenePlanner::Encode(PendingSceneSnapshot))
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s decision stale request=%s plan_revision=%lld live_revision=%lld retry=%d/2"),
            *GroupConversation.ConversationId.ToString(),*Event.RequestId.ToString(),Event.ScenePlan.Revision,SceneRevision,SceneStaleRetries+1);
        // No game-selected replacement. Ask the model again with the new availability.
        if(++SceneStaleRetries>2) EndGroupConversation(TEXT("Scene presentation changed repeatedly during coordination"),true);
        else RequestScenePlan();
        return;
    }
    SceneStaleRetries=0; ActiveScenePlan=Event.ScenePlan; SceneAudioIndex=0;SceneAudioNotBefore=0.0;
    bSceneReplyStartedUnderCue=false;
    auto* NextSpeaker=FindCharacterById(ActiveScenePlan.PrimaryResponder);
    auto* ReplySpeech=NextSpeaker?NextSpeaker->GetCharacterSpeechComponent():nullptr;
    const bool bCanOverlap=ActiveScenePlan.Floor==ELocalLLMSceneFloor::Respond && ReplySpeech &&
        !ReplySpeech->IsSpeechPlaybackActive() && !ReplySpeech->IsSpeechSynthesisBusy();
    if(!ActiveScenePlan.AudibleOrder.IsEmpty() && !LocalLLMSceneHandoff::MayUseCue(
        !SceneDelivered.IsEmpty(),bCanOverlap,LastSceneCueStartedAt,FPlatformTime::Seconds()))
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Skipping optional scene cues: heard=%d can_overlap=%d"),SceneDelivered.Num(),bCanOverlap);
        ActiveScenePlan.Reactions.RemoveAll([&](const auto& Choice){return ActiveScenePlan.AudibleOrder.Contains(Choice.CharacterId);});
        ActiveScenePlan.AudibleOrder.Reset();
    }
    LogScenePlanDiagnostic(TEXT("applied"),Event.RequestId,ActiveScenePlan,true);
    const FGuid Conversation=GroupConversation.ConversationId;
    ActiveSceneExecutionId=Event.RequestId;
    OnScenePlanApplied.Broadcast(ActiveScenePlan);
    if(!GroupConversation.bActive || GroupConversation.ConversationId!=Conversation || ActiveSceneExecutionId!=Event.RequestId) return;
    const auto Reactions=ActiveScenePlan.Reactions;
    const auto AudibleOrder=ActiveScenePlan.AudibleOrder;
    for(const auto& Choice:Reactions)
    {
        if(AudibleOrder.Contains(Choice.CharacterId)) continue;
        auto* Character=FindCharacterById(Choice.CharacterId);
        if(!Character || !Character->ExecuteSceneReaction(Choice.ReactionId,Event.RequestId))
            UE_LOG(LogLocalLLMConversationRouter,Warning,TEXT("Skipping unavailable silent scene reaction %s"),*Choice.ReactionId.ToString());
        if(!GroupConversation.bActive || GroupConversation.ConversationId!=Conversation || ActiveSceneExecutionId!=Event.RequestId) return;
    }
    ContinueScenePlan();
}
void ULocalLLMConversationRouterComponent::ContinueScenePlan()
{
    if(!GroupConversation.bActive || !bDirectedGroup || !ActiveSceneExecutionId.IsValid() || bRoutedPushToTalkHeld || bSceneInputPending) return;
    FString Reason;
    if(!ValidateGroupParticipants(Reason)) {EndGroupConversation(Reason,true);return;}
    while(SceneAudioIndex<ActiveScenePlan.AudibleOrder.Num())
    {
        if(!LocalLLMSceneHandoff::CanStartAudio(SceneAudioCharacter.IsValid(),SceneAudioNotBefore,FPlatformTime::Seconds()))return;
        const FName Id=ActiveScenePlan.AudibleOrder[SceneAudioIndex];
        const auto* Choice=ActiveScenePlan.Reactions.FindByPredicate([&](const auto& C){return C.CharacterId==Id;});
        auto* Character=FindCharacterById(Id);
        const FGuid Execution=ActiveSceneExecutionId;
        const int32 Index=SceneAudioIndex;
        SceneAudioCharacter=Character;
        if(Choice && Character && Character->ExecuteSceneReaction(Choice->ReactionId,Execution))
        {
            LastSceneCueStartedAt=FPlatformTime::Seconds();
            UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Scene cue started: plan=%s owner=%s next=%s t=%.3f"),
                *Execution.ToString(),*Id.ToString(),*ActiveScenePlan.PrimaryResponder.ToString(),LastSceneCueStartedAt);
            if(!bSceneReplyStartedUnderCue)
                if(auto* Next=FindCharacterById(ActiveScenePlan.PrimaryResponder))
                    if(auto* Speech=Next->GetCharacterSpeechComponent())
                    {
                        const FName NextId=ActiveScenePlan.PrimaryResponder;
                        bSceneReplyStartedUnderCue=true;
                        Speech->SetSceneSpeechHeld(true);
                        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Starting reply preparation under prerecorded cue: %s"),*NextId.ToString());
                        if(!PromoteLookaheadChild(NextId,false)) PrepareGroupSpeaker(NextId);
                    }
            return;
        }
        // Execution can fail after a synchronous completion callback, or a
        // listener can interrupt the scene during the callback.
        if(!GroupConversation.bActive || ActiveSceneExecutionId!=Execution || SceneAudioIndex!=Index ||
            bRoutedPushToTalkHeld || bSceneInputPending) return;
        SceneAudioCharacter.Reset();
        UE_LOG(LogLocalLLMConversationRouter,Warning,TEXT("Skipping scene audio that could not start for %s"),*Id.ToString());
        ++SceneAudioIndex;
    }
    if(FPlatformTime::Seconds()<SceneAudioNotBefore) return;
    ActiveSceneExecutionId.Invalidate();
    const auto Plan=ActiveScenePlan;
    if(bSceneReplyStartedUnderCue)
    {
        bSceneReplyStartedUnderCue=false;
        if(auto* Next=FindCharacterById(Plan.PrimaryResponder))
            if(auto* Speech=Next->GetCharacterSpeechComponent())
            {
                UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Scene reply audio gate opened: next=%s session=%s t=%.3f"),
                    *Plan.PrimaryResponder.ToString(),*Next->GetSessionId().ToString(),FPlatformTime::Seconds());
                Speech->SetSceneSpeechHeld(false);
            }
        return;
    }
    if(Plan.Floor==ELocalLLMSceneFloor::Respond)
    {if(!PromoteLookaheadChild(Plan.PrimaryResponder,false)) PrepareGroupSpeaker(Plan.PrimaryResponder);}
    else
    {
        if(!ScenePlayerText.IsEmpty() && Subsystem.IsValid())
        {
            TArray<FGuid> Listeners; for(FName Id:GroupConversation.CharacterIds) Listeners.Add(FindCharacterById(Id)->GetSessionId());
            Subsystem->RecordSharedDialogue(FGuid::NewGuid(),TEXT("Player"),ScenePlayerText,Listeners,true); ScenePlayerText.Reset();
        }
        if(Plan.Floor==ELocalLLMSceneFloor::End) IdleGroupExchange(TEXT("Model ended autonomous exchange"));
        else if(GroupLimitBeforeClosure) IdleGroupExchange(TEXT("Closing question left for Player"));
        else
        {
            bWaitingForScenePlayer=true; GroupConversation.bWaitingForPlayer=true;
            // At least this much quiet opportunity AFTER the last audible cue.
            const float Grace=FMath::IsFinite(PlayerResponseGraceSeconds)?FMath::Clamp(PlayerResponseGraceSeconds,0.5f,10.0f):2.0f;
            SceneBackupNotBefore=FPlatformTime::Seconds()+Grace;
            UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s waiting for Player: grace=%.1fs backup=%s backup_enabled=%d (no backup means wait for actual player input)"),
                *GroupConversation.ConversationId.ToString(),Grace,*Plan.PlayerSilenceBackup.ToString(),bPreparePlayerSilenceBackup);
            PrepareScenePlayerBackup();
            OnGroupConversationChanged.Broadcast(GroupConversation);
        }
    }
}
void ULocalLLMConversationRouterComponent::NotifySceneReactionFinished(ULocalLLMCharacterComponent* Character,
    const FGuid& RequestId,const bool bCompleted,const FString& Description)
{
    if(!GroupConversation.bActive || RequestId!=ActiveSceneExecutionId || Character!=SceneAudioCharacter.Get()) return;
    SceneAudioCharacter.Reset();
    UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Scene cue ended: plan=%s confirmed=%d elapsed_ms=%.1f t=%.3f"),
        *RequestId.ToString(),bCompleted,(FPlatformTime::Seconds()-LastSceneCueStartedAt)*1000.0,FPlatformTime::Seconds());
    if(bCompleted)
    {
        if(!Description.IsEmpty()) RecordGroupSegment(Character,Description);
        SceneAudioNotBefore=LocalLLMSceneHandoff::AfterCue(FPlatformTime::Seconds());
    }
    else
        UE_LOG(LogLocalLLMConversationRouter,Warning,TEXT("Skipping unconfirmed scene audio for %s; not recorded as heard"),*GetNameSafe(Character));
    ++SceneAudioIndex; ContinueScenePlan();
}
void ULocalLLMConversationRouterComponent::PauseDirectedGroupForPlayer()
{
    if(!GroupConversation.bActive || !bDirectedGroup) return;
    UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s player interruption/input boundary: speaker=%s PTT=%d STT_pending=%d"),
        *GroupConversation.ConversationId.ToString(),*GroupConversation.CurrentSpeakerId.ToString(),bRoutedPushToTalkHeld,bSceneInputPending);
    bGroupNextTurnPending=false;
    auto* Speaker=FindCharacterById(GroupConversation.CurrentSpeakerId);
    DiscardGroupLookahead();
    DiscardScenePlayerBackup();
    const FGuid PlanRequest=ScenePlanRequestId; ScenePlanRequestId.Invalidate(); ActiveSceneExecutionId.Invalidate();
    SceneAudioNotBefore=0.0;
    bSceneReplyStartedUnderCue=false;
    SceneAudioCharacter.Reset(); GroupGenerationRequestId.Invalidate(); GroupReceiptRequestId.Invalidate();
    GroupConversation.CurrentSpeakerId=NAME_None; bWaitingForScenePlayer=true;
    GroupConversation.bCoordinatingScene=false; GroupConversation.bWaitingForPlayer=true;
    if(Subsystem.IsValid() && PlanRequest.IsValid()) Subsystem->Cancel(PlanRequest);
    for(ULocalLLMCharacterComponent* C:Participants) if(C) C->CancelSceneReaction();
    if(Speaker) InterruptCharacter(Speaker);
}
bool ULocalLLMConversationRouterComponent::SubmitScenePlayerText(const FString& Text)
{
    if(!GroupConversation.bActive || !bDirectedGroup || Text.TrimStartAndEnd().IsEmpty() || Text.Len()>4096) return false;
    if(!BuildSceneRequest().bPlayerInHearingRange) return false; // Speaking can join even from outside NPC sight.
    bScenePlayerJoined=true;
    UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s player transcript accepted (joined): %s"),
        *GroupConversation.ConversationId.ToString(),*LocalLLMConversationDiagnostics::SingleLine(Text));
    PauseDirectedGroupForPlayer(); ScenePlayerText=Text.TrimStartAndEnd();
    GroupConversation.bExchangeIdle=false;GroupConversation.StopReason.Reset();
    // Every actual player contribution grants a new bounded autonomous reply
    // burst. An old NPC turn ceiling must not terminate a new player question.
    if(GroupLimitBeforeClosure)
    {
        GroupConversation.MaximumTurns=GroupLimitBeforeClosure;
        GroupLimitBeforeClosure=0;
    }
    GroupConversation.CompletedTurns=0;GroupTurnStartedAt=FPlatformTime::Seconds();
    bSceneInputPending=false; SceneInputRequestId.Invalidate();
    bResumeSceneAfterRejectedCapture=false; bSceneCaptureRejected=false;
    AppendSceneLine(TEXT("Player"),ScenePlayerText); RequestScenePlan(); return true;
}
void ULocalLLMConversationRouterComponent::HandleSceneMicrophoneEvent(const FLocalLLMEvent& Event)
{
    if(Event.Type==ELocalLLMEventType::InputRejected && bResumeSceneAfterRejectedCapture) bSceneCaptureRejected=true;
    if(!GroupConversation.bActive) return;
    if(Event.Type==ELocalLLMEventType::UtteranceSubmitted||Event.Type==ELocalLLMEventType::InputRejected||
        Event.Type==ELocalLLMEventType::SpeakerRejected||Event.Type==ELocalLLMEventType::Error)
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s microphone event=%s request=%s input_pending=%d detail=%s"),
            *GroupConversation.ConversationId.ToString(),*UEnum::GetValueAsString(Event.Type),*Event.RequestId.ToString(),
            bSceneInputPending,*LocalLLMConversationDiagnostics::SingleLine(Event.Text,512));
    }
    if(Event.Type==ELocalLLMEventType::UtteranceSubmitted)
    {
        bSceneInputPending=true; SceneInputRequestId=Event.RequestId;
        DiscardGroupLookahead();
        DiscardScenePlayerBackup();
    }
    else if(Event.Type==ELocalLLMEventType::InputRejected || Event.Type==ELocalLLMEventType::SpeakerRejected)
    {
        bSceneInputPending=false; SceneInputRequestId.Invalidate();
        // A silent capture reserves the floor but need not destroy a prepared backup.
        const float Grace=FMath::IsFinite(PlayerResponseGraceSeconds)?FMath::Clamp(PlayerResponseGraceSeconds,0.5f,10.0f):2.0f;
        SceneBackupNotBefore=FPlatformTime::Seconds()+Grace;
    }
    else if(Event.Type==ELocalLLMEventType::Error && bSceneInputPending &&
        (!SceneInputRequestId.IsValid() || Event.RequestId==SceneInputRequestId))
    {
        bSceneInputPending=false; SceneInputRequestId.Invalidate();
        // Failed transcription is not evidence Player chose silence. Stay waiting.
        bGroupNextTurnPending=false;
        DiscardScenePlayerBackup();
        if(bDirectedGroup) PauseDirectedGroupForPlayer();
        else EndGroupConversation(TEXT("Player transcription failed"),false);
    }
}

void ULocalLLMConversationRouterComponent::PrepareScenePlayerBackup()
{
    if(PromoteLookaheadChild(ActiveScenePlan.PlayerSilenceBackup,true)) return;
    if(!bPreparePlayerSilenceBackup || ActiveScenePlan.PlayerSilenceBackup.IsNone() ||
        !bWaitingForScenePlayer || bSceneInputPending || bRoutedPushToTalkHeld || !Subsystem.IsValid()) return;
    auto* C=FindCharacterById(ActiveScenePlan.PlayerSilenceBackup);
    if(!C || HasPendingReply(C) || !C->BuildSceneParticipant().bMayRespond) return;
    SceneBackupSnapshot=BuildSceneRequest();
    PrepareGroupSpeaker(ActiveScenePlan.PlayerSilenceBackup,true);
}

void ULocalLLMConversationRouterComponent::DiscardScenePlayerBackup()
{
    const FGuid Request=SceneBackupRequestId, Session=SceneBackupSessionId;
    if(Request.IsValid())
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s private Player-silence backup retired request=%s session=%s (not a spoken line)"),
            *GroupConversation.ConversationId.ToString(),*Request.ToString(),*Session.ToString());
    }
    SceneBackupRequestId.Invalidate(); SceneBackupSessionId.Invalidate();
    SceneBackupSnapshot={};
    if(!Request.IsValid()) return;
    PreparedSpeech.Remove(Session); ActiveDialogueRequests.Remove(Session);
    InterruptedRequests.Add(Request);
    // Request-scoped cancellation handles both in-flight generation and a ready
    // scene ledger. Zero-presented scene drafts are discarded, not spoken history.
    if(Subsystem.IsValid()) Subsystem->Cancel(Request);
}

void ULocalLLMConversationRouterComponent::TryReleaseScenePlayerBackup(const double Now)
{
    if(!GroupConversation.bActive || !bDirectedGroup || !bWaitingForScenePlayer ||
        !SceneBackupRequestId.IsValid() || bRoutedPushToTalkHeld || bSceneInputPending ||
        (MicrophoneComponent && MicrophoneComponent->IsListening()) || Now<SceneBackupNotBefore) return;
    FString Reason;
    auto Current=BuildSceneRequest(), Expected=SceneBackupSnapshot;
    // A listener finishing its planned nod/cooldown is expected, not new dialogue.
    // Keep identity, eligibility, profiles, world facts and heard text dependencies.
    for(auto* Snapshot:{&Current,&Expected}) for(auto& P:Snapshot->Participants)
    {P.CurrentState=NAME_None;P.Transitions.Reset();}
    if(!bPreparePlayerSilenceBackup || !ValidateGroupParticipants(Reason) ||
        SceneRevision!=SceneBackupSnapshot.Revision ||
        LocalLLMScenePlanner::Encode(Current)!=LocalLLMScenePlanner::Encode(Expected))
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s backup release rejected request=%s: enabled=%d valid_members_reason=%s revision=%lld expected=%lld snapshot_changed=%d"),
            *GroupConversation.ConversationId.ToString(),*SceneBackupRequestId.ToString(),bPreparePlayerSilenceBackup,
            *LocalLLMConversationDiagnostics::SingleLine(Reason,256),SceneRevision,SceneBackupSnapshot.Revision,
            LocalLLMScenePlanner::Encode(Current)!=LocalLLMScenePlanner::Encode(Expected));
        DiscardScenePlayerBackup(); return;
    }
    auto* C=FindCharacterBySession(SceneBackupSessionId);
    auto* Pending=PreparedSpeech.Find(SceneBackupSessionId);
    if(!C || !C->BuildSceneParticipant().bMayRespond || !Pending ||
        Pending->GenerationRequestId!=SceneBackupRequestId || Pending->GroupConversationId!=GroupConversation.ConversationId)
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s backup release rejected request=%s: missing/ineligible participant or mismatched prepared reply"),
            *GroupConversation.ConversationId.ToString(),*SceneBackupRequestId.ToString());
        DiscardScenePlayerBackup(); return;
    }
    if(!Pending->bReady) return;
    Pending->bHeldForPlayerFloor=false;
    const FGuid Generation=SceneBackupRequestId, Session=SceneBackupSessionId;
    const FString Text=Pending->Text;
    SceneBackupRequestId.Invalidate(); SceneBackupSessionId.Invalidate(); SceneBackupSnapshot={};
    GroupGenerationRequestId=Generation; GroupReceiptRequestId.Invalidate();
    GroupConversation.CurrentSpeakerId=C->ResolveCharacterId(); GroupConversation.bWaitingForPlayer=false;
    bWaitingForScenePlayer=false; FocusedRecipient=C; GroupTurnStartedAt=Now;
    UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s Player silence backup released -> %s request=%s"),
        *GroupConversation.ConversationId.ToString(),*C->ResolveCharacterId().ToString(),*Generation.ToString());
    OnGroupConversationChanged.Broadcast(GroupConversation);
    // Broadcast only at release. A private candidate must not appear as subtitles.
    if(!GroupConversation.bActive || GroupGenerationRequestId!=Generation || !PreparedSpeech.Contains(Session)) return;
    if(bRoutedPushToTalkHeld || bSceneInputPending) {PauseDirectedGroupForPlayer();return;}
    OnCharacterText.Broadcast(Generation,Session,C->ResolveCharacterId(),Text);
    if(GroupConversation.bActive && GroupGenerationRequestId==Generation && !bRoutedPushToTalkHeld && !bSceneInputPending)
    {
        if(const auto* Released=PreparedSpeech.Find(Session)) BeginGroupLookahead(Session,*Released);
        StartNextPreparedSegment(C);
    }
    else if(GroupConversation.bActive && GroupGenerationRequestId==Generation) PauseDirectedGroupForPlayer();
}
