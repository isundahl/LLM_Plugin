// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Dialogue/LocalLLMConversationDiagnostics.h"
#include "LocalLLMConversationRouterComponent.h"
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMMicrophoneComponent.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "LocalMultimodalLLMModule.h"

void ULocalLLMConversationRouterComponent::LogScenePlanDiagnostic(const TCHAR* Phase,const FGuid& Request,
    const FLocalLLMScenePlan& Plan,const bool bApplied) const
{
    using namespace LocalLLMConversationDiagnostics;
    if(bApplied)
    {
        UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s decision applied (request=%s): %s"),
            *Plan.ConversationId.ToString(),*Request.ToString(),*PlanSummary(Plan));
    }
    else
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s decision %s (request=%s; conditional, not executed): %s"),
            *Plan.ConversationId.ToString(),Phase,*Request.ToString(),*PlanSummary(Plan));
    }
}

void ULocalLLMConversationRouterComponent::LogGroupHandoffState()
{
    if(!GroupConversation.bActive||!UE_LOG_ACTIVE(LogLocalLLMConversationRouter,Verbose))return;
    const double Now=FPlatformTime::Seconds();
    const auto* Character=FindCharacterById(GroupConversation.CurrentSpeakerId);
    const auto* Pending=Character?PreparedSpeech.Find(Character->GetSessionId()):nullptr;
    const auto* Speech=Character?Character->GetCharacterSpeechComponent():nullptr;
    const auto* Child=PreparedSpeech.Find(GroupLookahead.ChildSession);
    const auto* Backup=PreparedSpeech.Find(SceneBackupSessionId);
    const bool bMicOpen=MicrophoneComponent&&MicrophoneComponent->IsListening();
    const bool bPlaying=Speech&&Speech->IsSpeechPlaybackActive();
    const bool bSynthesizing=Speech&&Speech->IsSpeechSynthesisBusy();
    const bool bGracePending=bWaitingForScenePlayer&&Now<SceneBackupNotBefore;
    const TCHAR* Wait=TEXT("idle/no scheduled action");
    if(GroupConversation.bExchangeIdle)Wait=TEXT("exchange quiet; group membership retained");
    else if(bRoutedPushToTalkHeld)Wait=TEXT("push-to-talk held");
    else if(bSceneInputPending)Wait=TEXT("player transcription pending");
    else if(SceneAudioCharacter.IsValid())Wait=TEXT("authored cue playback/receipt");
    else if(ActiveSceneExecutionId.IsValid())Wait=TEXT("scene reactions/handoff gap");
    else if(bWaitingForScenePlayer)
    {
        if(!SceneBackupRequestId.IsValid())Wait=TEXT("Player owns floor; no prepared backup");
        else if(bMicOpen)Wait=TEXT("Player microphone open; backup held");
        else if(bGracePending)Wait=TEXT("Player response grace; backup held");
        else if(!Backup||!Backup->bReady)Wait=TEXT("Player silence backup generation");
        else Wait=TEXT("Player silence backup ready; release eligibility check");
    }
    else if(GroupReceiptRequestId.IsValid())Wait=TEXT("final presented-history receipt");
    else if(ScenePlanRequestId.IsValid())Wait=TEXT("next-speaker decision");
    else if(GroupLookahead.Confirmation.IsValid())Wait=TEXT("lookahead parent confirmation");
    else if(GroupLookahead.Parent.IsSet()&&GroupLookahead.bParentComplete)
    {
        if(!GroupLookahead.bPlanReady)Wait=TEXT("lookahead decision/rehearsal");
        else if(GroupLookahead.ChildRequest.IsValid()&&(!Child||!Child->bReady))Wait=TEXT("lookahead reply generation");
        else Wait=TEXT("lookahead promotion/eligibility");
    }
    else if(bPlaying||bSynthesizing)Wait=TEXT("current NPC synthesis/playback");
    else if(Pending&&!Pending->bReady)Wait=TEXT("current NPC reply generation");
    else if(Pending)Wait=TEXT("current NPC segment/playback receipt");
    else if(bGroupNextTurnPending)Wait=TEXT("next turn queued");

    const FString State=FString::Printf(
        TEXT("wait=%s turns=%d/%d speaker=%s PTT=%d STT_pending=%d mic_open=%d "
             "generation=%s receipt=%s plan=%s cue=%d playback=%d synthesis=%d "
             "prepared=%d ready=%d segment=%d/%d "
             "lookahead_parent=%s parent_complete=%d parent_confirmed=%d plan_request=%s plan_ready=%d "
             "child=%s child_ready=%d confirmation=%s rehearsal=%s buffered=%d "
             "backup=%s backup_ready=%d grace_pending=%d"),
        Wait,GroupConversation.CompletedTurns,GroupConversation.MaximumTurns,*GroupConversation.CurrentSpeakerId.ToString(),
        bRoutedPushToTalkHeld,bSceneInputPending,bMicOpen,*GroupGenerationRequestId.ToString(),*GroupReceiptRequestId.ToString(),
        *ScenePlanRequestId.ToString(),SceneAudioCharacter.IsValid(),bPlaying,bSynthesizing,
        Pending!=nullptr,Pending&&Pending->bReady,Pending?Pending->NextSegment:0,Pending?Pending->Segments.Num():0,
        *GroupLookahead.Parent.GenerationRequestId.ToString(),GroupLookahead.bParentComplete,GroupLookahead.bParentConfirmed,
        *GroupLookahead.PlanRequest.ToString(),GroupLookahead.bPlanReady,*GroupLookahead.ChildRequest.ToString(),Child&&Child->bReady,
        *GroupLookahead.Confirmation.ToString(),*SceneTextBuffer.Request.ToString(),SceneTextBuffer.Turns.Num(),
        *SceneBackupRequestId.ToString(),Backup&&Backup->bReady,bGracePending);
    if(LocalLLMConversationDiagnostics::Poll(State,Now,GroupDiagnosticSignature,GroupDiagnosticChangedAt,GroupDiagnosticLoggedAt))
    {
        UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Group %s handoff state (unchanged %.1fs, turn age %.1fs): %s"),
            *GroupConversation.ConversationId.ToString(),Now-GroupDiagnosticChangedAt,FMath::Max(0.0,Now-GroupTurnStartedAt),*State);
    }
}
