// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMConversationRouterComponent.h"

#include "GameFramework/Actor.h"
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMCharacterSheet.h"
#include "Dialogue/LocalLLMScenePlanner.h"
#include "Dialogue/LocalLLMGrounding.h"
#include "Dialogue/LocalLLMConversationDiagnostics.h"
#include "LocalLLMSubsystem.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "LocalMultimodalLLMModule.h"

bool ULocalLLMConversationRouterComponent::IsCurrentGroupSession(const FGuid& SessionId) const
{
    const ULocalLLMCharacterComponent* Speaker = FindCharacterById(GroupConversation.CurrentSpeakerId);
    return GroupConversation.bActive && Speaker && Speaker->GetSessionId() == SessionId;
}

bool ULocalLLMConversationRouterComponent::ValidateGroupParticipants(FString& OutReason) const
{
    if (GroupConversation.bActive && Subsystem.IsValid() &&
        GroupContextRevision != Subsystem->GetDialogueContextRevision())
    {
        OutReason = TEXT("Authoritative world, character, model, history, or tools changed");
        return false;
    }
    for (const FName Id : GroupConversation.CharacterIds)
    {
        const ULocalLLMCharacterComponent* Character = FindCharacterById(Id);
        if (!IsValid(Character) || !IsValid(Character->GetOwner()) ||
            !Character->IsDialogueParticipantReady() || !Character->GetSessionId().IsValid() ||
            !Character->bCanHear || (!bDirectedGroup && (!Character->bCanRespond || !Character->bAutoSpeakGeneratedDialogue)) ||
            !IsValid(Character->GetCharacterSpeechComponent()))
        {
            OutReason = FString::Printf(TEXT("Group character '%s' must be registered, ready, able to hear/respond, and auto-speaking"), *Id.ToString());
            return false;
        }
        for (const FName OtherId : GroupConversation.CharacterIds)
        {
            const ULocalLLMCharacterComponent* Other = FindCharacterById(OtherId);
            if (Other && Other != Character && IsValid(Other->GetOwner()) &&
                FVector::Dist(Character->GetOwner()->GetActorLocation(), Other->GetOwner()->GetActorLocation()) >
                    Character->HearingRadiusCentimeters)
            {
                OutReason = TEXT("Group participants must remain in mutual hearing range");
                return false;
            }
        }
    }
    return true;
}

bool ULocalLLMConversationRouterComponent::StartGroupConversation(const TArray<FName>& CharacterIds,
    const FString& Topic, const int32 MaximumTurns)
{
    return StartGroupConversationInternal(CharacterIds,Topic,MaximumTurns,false);
}

bool ULocalLLMConversationRouterComponent::StartGroupConversationInternal(const TArray<FName>& CharacterIds,
    const FString& Topic,const int32 MaximumTurns,bool bAmbient)
{
    if (bChangingGroup || GroupConversation.bActive || bRoutedPushToTalkHeld || !bModelReady || !Subsystem.IsValid() ||
        !bAutoQueueGeneratedSpeech || !Subsystem->GetRegisteredTools().IsEmpty() ||
        CharacterIds.Num() < 2 || CharacterIds.Num() > 8 ||
        MaximumTurns < 1 || MaximumTurns > 12 || Topic.TrimStartAndEnd().IsEmpty() || Topic.Len() > 512)
    {
        UE_LOG(LogLocalLLMConversationRouter, Warning,
            TEXT("Cannot start group: needs an idle ready router, no registered tools, auto speech, 2..8 NPC IDs, 1..12 turns, and a 1..512 character topic"));
        return false;
    }
    TSet<FName> Unique;
    for (const FName Id : CharacterIds)
    {
        if (Id.IsNone() || Unique.Contains(Id))
        {
            UE_LOG(LogLocalLLMConversationRouter, Warning, TEXT("Cannot start group: character IDs must be nonempty and unique"));
            return false;
        }
        Unique.Add(Id);
    }
    // Do not overlay a scripted exchange on already queued speech (including non-group NPCs).
    for (const ULocalLLMCharacterComponent* Character : Participants)
        if (HasPendingReply(Character))
        {
            UE_LOG(LogLocalLLMConversationRouter, Display, TEXT("Cannot start group while '%s' has pending generation or speech"),
                *Character->ResolveCharacterId().ToString());
            return false;
        }

    FLocalLLMGroupConversationState Previous = GroupConversation;
    bDirectedGroup=bAmbient || bUseSceneCoordinator;
    GroupConversation = {};
    GroupConversation.CharacterIds = CharacterIds;
    FString Reason;
    if (!ValidateGroupParticipants(Reason))
    {
        GroupConversation = MoveTemp(Previous);
        UE_LOG(LogLocalLLMConversationRouter, Warning, TEXT("Cannot start group: %s"), *Reason);
        return false;
    }
    GroupConversation.ConversationId = FGuid::NewGuid();
    GroupConversation.MaximumTurns = MaximumTurns;
    GroupLimitBeforeClosure = 0;
    GroupConversation.bActive = true;
    CancelAmbientEncounter();
    // Explicit scenes also consume an encounter, so stopping one doesn't
    // immediately cause the same pair to start talking again automatically.
    for(int32 A=0;A<CharacterIds.Num();++A)
        for(int32 B=A+1;B<CharacterIds.Num();++B)
        {
            const auto First=CharacterIds[A],Second=CharacterIds[B];
            if(UsedEncounterPairs.Num()<128)
                UsedEncounterPairs.AddUnique(First.LexicalLess(Second)?FEncounterPair(First,Second):FEncounterPair(Second,First));
        }
    PendingAmbientPair={};
    GroupDiagnosticSignature.Reset();GroupDiagnosticChangedAt=GroupDiagnosticLoggedAt=0.0;
    bGroupNextTurnPending=false;
    GroupContextRevision = Subsystem->GetDialogueContextRevision();
    GroupTopic = Topic.TrimStartAndEnd();
    bSceneInputPending=false; SceneInputRequestId.Invalidate();
    SceneDelivered.Reset(); ScenePlayerText.Reset(); SceneRevision=0; SceneStaleRetries=0; bWaitingForScenePlayer=false;SceneAudioNotBefore=0.0; LastSceneCueStartedAt=-1.0;
    bScenePlayerJoined=false; // An NPC exchange never silently enrolls a nearby player.
    SetComponentTickEnabled(true);
    UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s started: NPCs=%d directed=%d lookahead=%d buffered_turns=%d max_turns=%d player_backup=%d"),
        *GroupConversation.ConversationId.ToString(),CharacterIds.Num(),bDirectedGroup,bUseGroupReplyLookahead,GroupBufferedTurns,MaximumTurns,bPreparePlayerSilenceBackup);
    PrepareNextGroupTurn();
    return GroupConversation.bActive;
}

void ULocalLLMConversationRouterComponent::PrepareNextGroupTurn()
{
    if (!GroupConversation.bActive || GroupConversation.bExchangeIdle) return;
    if(bRoutedPushToTalkHeld || bSceneInputPending) return;
    bGroupNextTurnPending=false;
    FString Reason;
    if (!ValidateGroupParticipants(Reason)) { EndGroupConversation(Reason, true); return; }
    ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get();
    if (!LocalSubsystem) { EndGroupConversation(TEXT("Subsystem unavailable"), true); return; }
    if(bDirectedGroup) { RequestScenePlan(); return; }
    const int32 SpeakerIndex = GroupConversation.CompletedTurns % GroupConversation.CharacterIds.Num();
    PrepareGroupSpeaker(GroupConversation.CharacterIds[SpeakerIndex]);
}

void ULocalLLMConversationRouterComponent::PrepareGroupSpeaker(const FName SpeakerId, const bool bPlayerBackup)
{
    ULocalLLMSubsystem* LocalSubsystem=Subsystem.Get();
    ULocalLLMCharacterComponent* Speaker=FindCharacterById(SpeakerId);
    FString Reason;
    if(!GroupConversation.bActive || !LocalSubsystem || !ValidateGroupParticipants(Reason) || !Speaker ||
        !Speaker->BuildSceneParticipant().bMayRespond) {EndGroupConversation(TEXT("Selected responder is no longer eligible"),true);return;}
    if(!bPlayerBackup)
    {
        bGroupNextTurnPending=false;
        GroupConversation.CurrentSpeakerId = Speaker->ResolveCharacterId();
        GroupConversation.bWaitingForPlayer=false; GroupConversation.bCoordinatingScene=false;
        FocusedRecipient = Speaker;
    }
    TArray<FString> Names;
    for (const FName Id : GroupConversation.CharacterIds)
        if(Id!=SpeakerId) Names.Add(FindCharacterById(Id)->ResolveDisplayName());
    FString Direction = FString::Printf(
        TEXT("Nearby participants: %s.\n%sKeep your spoken turn to one or two short sentences."),
        *FString::Join(Names, TEXT(", ")),
        *(SceneDelivered.IsEmpty() && GroupConversation.CompletedTurns==0
            ? LocalLLMGrounding::SceneOpeningTopic(GroupTopic) : FString()));
    FName ReplyAddressee=ScenePlayerText.IsEmpty()?NAME_None:FName(TEXT("Player"));
    if(bDirectedGroup)
    {
        auto Scene=BuildSceneRequest();
        Direction+=LocalLLMScenePlanner::SpokenContext(Scene,SpeakerId,false,GroupLimitBeforeClosure!=0);
        if(ReplyAddressee.IsNone() && !bPlayerBackup)
            ReplyAddressee=LocalLLMScenePlanner::KnownNpcReplyAddressee(Scene,SpeakerId);
    }
    else if(GroupConversation.CharacterIds.Num()==2)
        for(FName Id:GroupConversation.CharacterIds) if(Id!=SpeakerId) ReplyAddressee=Id;
    if(Speaker->CharacterSheet && Speaker->CharacterSheet->Character.bUseAuthoritativeWorldGrounding)
        Direction+=LocalLLMGrounding::ContinuationRule();
    if(GroupLimitBeforeClosure)
        Direction+=TEXT("\nAnswer the last speaker's question in character in one brief statement. If unsure, say so. Leave it there without a new question or task.");
    if(bPlayerBackup) Direction+=TEXT("\nThis is a PRIVATE backup for use ONLY if Player remains silent after their response window. "
        "Player has NOT answered. Offer a brief clarification, gentle follow-up, or natural continuation in your own voice. "
        "Do not answer for Player, assume agreement/consent, invent their response, or script anyone else's words. "
        "Do not mention the scheduler, backup, or waiting timer.");
    const FName GroupInputSpeaker=ReplyAddressee.IsNone() && !bPlayerBackup && !SceneDelivered.IsEmpty()
        ? SceneDelivered.Last().SpeakerId : NAME_None;
    const FGuid Generation = ScenePlayerText.IsEmpty()
        ? LocalSubsystem->PrepareSceneDialogueForSession(Speaker->GetSessionId(), Direction,ReplyAddressee,
            SceneDelivered.IsEmpty() && GroupConversation.CompletedTurns==0 && !bPlayerBackup,GroupInputSpeaker)
        : LocalSubsystem->PrepareAddressedPlayerDialogueForSession(Speaker->GetSessionId(),ScenePlayerText);
    if(!ScenePlayerText.IsEmpty())
    {
        // Other NPCs receive attributed heard input, never a forced response.
        TArray<FGuid> Listeners;
        for(FName Id:GroupConversation.CharacterIds) if(Id!=SpeakerId) Listeners.Add(FindCharacterById(Id)->GetSessionId());
        LocalSubsystem->RecordSharedDialogue(FGuid::NewGuid(),TEXT("Player"),ScenePlayerText,Listeners,true);
        ScenePlayerText.Reset();
    }
    if(bPlayerBackup)
    {
        SceneBackupRequestId=Generation;
        SceneBackupSessionId=Speaker->GetSessionId();
    }
    else
    {
        GroupGenerationRequestId=Generation;
        GroupReceiptRequestId.Invalidate();
        GroupTurnStartedAt = FPlatformTime::Seconds();
    }
    ActiveDialogueRequests.Add(Speaker->GetSessionId(), Generation);
    FPreparedSpeech Pending;
    Pending.GenerationRequestId = Generation;
    Pending.GroupConversationId = GroupConversation.ConversationId;
    Pending.bHeldForPlayerFloor=bPlayerBackup;
    PreparedSpeech.Add(Speaker->GetSessionId(), MoveTemp(Pending));
    UE_LOG(LogLocalLLMConversationRouter, Display, TEXT("Group %s turn %d/%d -> %s%s"),
        *GroupConversation.ConversationId.ToString(), GroupConversation.CompletedTurns + 1,
        GroupConversation.MaximumTurns, *SpeakerId.ToString(), bPlayerBackup?TEXT(" (private silence backup)"):TEXT(""));
    OnGroupConversationChanged.Broadcast(GroupConversation);
}

void ULocalLLMConversationRouterComponent::StopGroupConversation()
{
    EndGroupConversation(TEXT("Stopped by game"), true);
}

void ULocalLLMConversationRouterComponent::IdleGroupExchange(const FString& Reason)
{
    if(!GroupConversation.bActive) return;
    if(!bDirectedGroup) {EndGroupConversation(Reason,false);return;} // Preserve legacy finite scheduler behavior.
    bGroupNextTurnPending=false;
    DiscardGroupLookahead();DiscardScenePlayerBackup();
    const FGuid Plan=ScenePlanRequestId;ScenePlanRequestId.Invalidate();
    if(Subsystem.IsValid() && Plan.IsValid()) Subsystem->Cancel(Plan);
    GroupGenerationRequestId.Invalidate();GroupReceiptRequestId.Invalidate();ActiveSceneExecutionId.Invalidate();
    ActiveScenePlan={};SceneAudioCharacter.Reset();SceneAudioNotBefore=0;
    GroupConversation.CurrentSpeakerId=NAME_None;
    GroupConversation.bExchangeIdle=true;GroupConversation.bCoordinatingScene=false;GroupConversation.bWaitingForPlayer=false;
    GroupConversation.StopReason=Reason;bWaitingForScenePlayer=false;
    // Keep identity, NPC membership, Player membership and delivered transcript.
    // Tick still checks exits; idle is not a failed generation/receipt timeout.
    SetComponentTickEnabled(true);
    UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s exchange idle; membership retained (NPCs=%d player_joined=%d): %s"),
        *GroupConversation.ConversationId.ToString(),GroupConversation.CharacterIds.Num(),bScenePlayerJoined,*Reason);
    OnGroupConversationChanged.Broadcast(GroupConversation);
}

void ULocalLLMConversationRouterComponent::EndGroupConversation(const FString& Reason, const bool bCancelSpeaker)
{
    if (!GroupConversation.bActive) return;
    TGuardValue<bool> Changing(bChangingGroup, true);
    ULocalLLMCharacterComponent* Speaker = FindCharacterById(GroupConversation.CurrentSpeakerId);
    GroupConversation.bActive = false;
    GroupConversation.bExchangeIdle = false;
    bGroupNextTurnPending=false;
    DiscardGroupLookahead();
    DiscardScenePlayerBackup();
    bSceneInputPending=false; SceneInputRequestId.Invalidate();
    GroupConversation.bWaitingForPlayer=false; GroupConversation.bCoordinatingScene=false;
    GroupConversation.StopReason = Reason;
    GroupGenerationRequestId.Invalidate();
    GroupReceiptRequestId.Invalidate();
    const FGuid PlanRequest=ScenePlanRequestId; ScenePlanRequestId.Invalidate();
    ActiveScenePlan={}; ActiveSceneExecutionId.Invalidate(); SceneAudioCharacter.Reset(); bWaitingForScenePlayer=false;SceneAudioNotBefore=0.0;
    if(Subsystem.IsValid() && PlanRequest.IsValid()) Subsystem->Cancel(PlanRequest);
    if(bCancelSpeaker) for(ULocalLLMCharacterComponent* Character:Participants) if(Character) Character->CancelSceneReaction();
    SetComponentTickEnabled(bAutoStartNearbyConversations);
    if (bCancelSpeaker && Speaker) InterruptCharacter(Speaker);
    UE_LOG(LogLocalLLMConversationRouter, Display, TEXT("Group ended after %d/%d complete turns: %s (group=%s)"),
        GroupConversation.CompletedTurns, GroupConversation.MaximumTurns,
        *LocalLLMConversationDiagnostics::SingleLine(Reason),*GroupConversation.ConversationId.ToString());
    OnGroupConversationChanged.Broadcast(GroupConversation);
}

void ULocalLLMConversationRouterComponent::RecordGroupSegment(ULocalLLMCharacterComponent* Speaker,
    const FString& Text)
{
    ULocalLLMSubsystem* LocalSubsystem = Subsystem.Get();
    if (!LocalSubsystem || !IsValid(Speaker) || !IsValid(Speaker->GetOwner()) || Text.IsEmpty()) return;
    if(bDirectedGroup && GroupConversation.bActive && GroupConversation.CharacterIds.Contains(Speaker->ResolveCharacterId()))
        AppendSceneLine(Speaker->ResolveCharacterId(),Text);
    UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s heard segment speaker=%s: %s"),
        *GroupConversation.ConversationId.ToString(),*Speaker->ResolveCharacterId().ToString(),
        *LocalLLMConversationDiagnostics::SingleLine(Text));
    const bool bDeferred=GroupLookahead.Parent.IsSet() && Speaker->GetSessionId()==GroupLookahead.Parent.SessionId;
    // Conservative receipt: fully consumed segment, current audibility. No unspoken suffix or private context.
    // Bystanders may observe but observation alone never schedules a response.
    TArray<FGuid> Listeners;
    TArray<FGuid> Deferred;
    for (ULocalLLMCharacterComponent* Listener : Participants)
    {
        if (!IsValid(Listener) || Listener == Speaker || !IsValid(Listener->GetOwner()) || !Listener->bCanHear ||
            !Listener->IsDialogueParticipantReady()) continue;
        const float Distance = FVector::Dist(Speaker->GetOwner()->GetActorLocation(), Listener->GetOwner()->GetActorLocation());
        if (Distance > Listener->HearingRadiusCentimeters) continue;
        if(bDeferred && GroupLookahead.Listeners.Contains(Listener->GetSessionId()))
        {Deferred.Add(Listener->GetSessionId());continue;}
        if(HasPendingReply(Listener)) continue;
        Listeners.AddUnique(Listener->GetSessionId());
    }
    if (!Listeners.IsEmpty())
        LocalSubsystem->RecordSharedDialogue(FGuid::NewGuid(), Speaker->ResolveCharacterId(), Text, Listeners);
    if(!Deferred.IsEmpty()) GroupLookahead.Delivered.Add({FGuid::NewGuid(),Text,Deferred});
}

void ULocalLLMConversationRouterComponent::TickComponent(const float DeltaTime, const ELevelTick TickType,
    FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
    if (!GroupConversation.bActive)
    {
        if(bAutoStartNearbyConversations || AmbientEncounterRequest.IsValid())TickAmbientConversations(FPlatformTime::Seconds());
        return;
    }
    LogGroupHandoffState();
    FString Reason;
    if (!ValidateGroupParticipants(Reason)) EndGroupConversation(Reason, true);
    else if(GroupConversation.bExchangeIdle)
    {
        if(bScenePlayerJoined && !BuildSceneRequest().bPlayerInHearingRange)
            EndGroupConversation(TEXT("Player left the idle group's shared hearing range"),false);
        return;
    }
    else if (FPlatformTime::Seconds() - GroupTurnStartedAt > 120.0)
        EndGroupConversation(TEXT("Group turn timed out (generation, playback, or receipt stalled)"), true);
    else
    {
        if(bScenePlayerJoined && !BuildSceneRequest().bPlayerInHearingRange) bScenePlayerJoined=false;
        if(bDirectedGroup && bWaitingForScenePlayer && !bRoutedPushToTalkHeld && !bSceneInputPending &&
            !BuildSceneRequest().bPlayerAvailable)
        {
            // Player left the shared hearing boundary. Invalidate their old
            // silence backup and ask the model who remains, never pick in code.
            DiscardScenePlayerBackup();RequestScenePlan();
        }
        AdvanceGroupLookahead();TryReleaseScenePlayerBackup(FPlatformTime::Seconds());
        if(bDirectedGroup && ActiveSceneExecutionId.IsValid() && !SceneAudioCharacter.IsValid() &&
            !bRoutedPushToTalkHeld && !bSceneInputPending)ContinueScenePlan();
        if(bGroupNextTurnPending && !GroupLookahead.Parent.IsSet() && !bRoutedPushToTalkHeld && !bSceneInputPending)
            PrepareNextGroupTurn();
        if(GroupConversation.bActive && !bRoutedPushToTalkHeld && !bSceneInputPending)
            if(auto* C=FindCharacterById(GroupConversation.CurrentSpeakerId))
                if(const auto* P=PreparedSpeech.Find(C->GetSessionId()))
                    if(P->bReady && !P->bPresentationStarted && !P->bHeldForLookahead && !P->bHeldForPlayerFloor)
                    {BeginGroupLookahead(C->GetSessionId(),*P);StartNextPreparedSegment(C);}
    }
}
