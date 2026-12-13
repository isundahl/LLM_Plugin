// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMConversationRouterComponent.h"
#include "Dialogue/LocalLLMSceneHandoff.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "AudioDevice.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

void ULocalLLMCharacterComponent::SetScenePresentationState(FName State,const bool bOccupied)
{
    ScenePresentationState=State.IsNone()?FName(TEXT("idle")):State;
    bScenePresentationOccupied=bOccupied;
}
const FLocalLLMSceneReactionDefinition* ULocalLLMCharacterComponent::FindSceneReaction(const FName Id) const
{
    const FLocalLLMSceneReactionDefinition* Found=nullptr;
    for(const auto& A:SceneReactions) if(A.Id==Id) { if(Found) return nullptr; Found=&A; }
    return Found;
}
FLocalLLMSceneParticipant ULocalLLMCharacterComponent::BuildSceneParticipant() const
{
    FLocalLLMSceneParticipant P; P.CharacterId=ResolveCharacterId(); P.SessionId=SessionId;
    P.PublicDescription=ScenePublicDescription; P.CurrentState=ScenePresentationState;
    P.bMayRespond=bCanRespond && bAutoSpeakGeneratedDialogue && !bScenePresentationOccupied;
    if(bScenePresentationOccupied || SceneReactionRequestId.IsValid()) return P;
    for(const auto& A:SceneReactions)
    {
        if(A.Id.IsNone() || FindSceneReaction(A.Id)!=&A || A.Meaning.Len()>256 ||
            !FMath::IsFinite(A.MaximumSeconds) || A.MaximumSeconds<0.1f || A.MaximumSeconds>3.0f ||
            (!A.Montage && !A.Audio && !A.bBlueprintHandled) ||
            (!A.AllowedFromStates.IsEmpty() && !A.AllowedFromStates.Contains(ScenePresentationState)) ||
            SceneReactionCooldowns.FindRef(A.Id)>FPlatformTime::Seconds()) continue;
        float Duration=A.MaximumSeconds;
        if(A.Audio)
        {
            const auto* Wave=Cast<USoundWave>(A.Audio);
            if(!Wave || Wave->bLooping) continue;
            Duration=A.Audio->GetDuration();
            if(!FMath::IsFinite(Duration) || Duration<=0 || Duration>A.MaximumSeconds) continue;
        }
        FLocalLLMSceneTransition T; T.Id=A.Id; T.Meaning=A.Meaning; T.bIncludesAudio=A.Audio!=nullptr; T.DurationSeconds=Duration;
        P.Transitions.Add(T);
        if(P.Transitions.Num()==16) break;
    }
    return P;
}
bool ULocalLLMCharacterComponent::ExecuteSceneReaction(const FName Id,const FGuid& PlanRequestId)
{
    if(!PlanRequestId.IsValid() || !IsValid(GetOwner()) || !GetWorld()) return false;
    const auto P=BuildSceneParticipant();
    if(!P.Transitions.ContainsByPredicate([&](const auto& T){return T.Id==Id;})) return false;
    const auto* Source=FindSceneReaction(Id); if(!Source) return false;
    // Copy across arbitrary Blueprint callbacks; the catalog can be edited by a listener.
    const auto A=*Source;
    UAnimInstance* Anim=nullptr;
    if(A.Montage)
    {
        auto* Mesh=Cast<USkeletalMeshComponent>(SceneReactionMesh.GetComponent(GetOwner()));
        if(!Mesh) if(const auto* Character=Cast<ACharacter>(GetOwner())) Mesh=Character->GetMesh();
        if(!Mesh)
        {
            TArray<USkeletalMeshComponent*> Meshes; GetOwner()->GetComponents(Meshes);
            for(auto* Candidate:Meshes) if(Candidate->GetFName()==TEXT("Body")) {Mesh=Candidate;break;}
        }
        Anim=Mesh?Mesh->GetAnimInstance():nullptr;
        if(!Anim || Anim->Montage_Play(A.Montage)<=0) return false;
    }
    SceneReactionRequestId=PlanRequestId; ActiveSceneReactionId=Id;
    PreviousSceneState=ScenePresentationState; ScenePresentationState=Id;
    SceneReactionAnimInstance=Anim; ActiveSceneMontage=A.Montage;
    ActiveSceneAudibleDescription=A.AudibleDescription; SceneAudioPercent=0.0f;
    SceneReactionCooldowns.Add(Id,FPlatformTime::Seconds()+A.MaximumSeconds+2.0);
    if(A.Audio)
    {
        SceneReactionAudioDuration=A.Audio->GetDuration();
        SceneReactionAudioStartedAt=FPlatformTime::Seconds();
        auto* Root=GetOwner()->GetRootComponent();
        if(!Root || GetWorld()->IsNetMode(NM_DedicatedServer)) {CompleteSceneReaction(false);return false;}
        FAudioDevice::FCreateComponentParams Params(GetWorld(),GetOwner());
        Params.SetLocation(Root->GetComponentLocation());
        Params.bStopWhenOwnerDestroyed=true;
        SceneReactionAudio=FAudioDevice::CreateComponent(A.Audio,Params);
        if(!SceneReactionAudio) {CompleteSceneReaction(false);return false;}
        SceneReactionAudio->AttachToComponent(Root,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
        SceneReactionAudio->bAllowSpatialization=Params.ShouldUseAttenuation();
        SceneReactionAudio->bAutoDestroy=false;
        SceneReactionAudio->OnAudioFinished.AddUniqueDynamic(this,&ULocalLLMCharacterComponent::HandleSceneAudioFinished);
        SceneReactionAudio->OnAudioPlaybackPercent.AddUniqueDynamic(this,&ULocalLLMCharacterComponent::HandleSceneAudioPercent);
        // Play snapshots these bindings into the audio thread's active sound.
        // SpawnSoundAttached plays before returning, too early to bind them.
        SceneReactionAudio->Play();
        if(SceneReactionRequestId!=PlanRequestId || !SceneReactionAudio) return false;
        if(!SceneReactionAudio->IsPlaying()) {CompleteSceneReaction(false);return false;}
    }
    GetWorld()->GetTimerManager().SetTimer(SceneReactionTimer,
        FTimerDelegate::CreateWeakLambda(this,[this,bAudio=A.Audio!=nullptr] {CompleteSceneReaction(!bAudio);}),
        A.Audio?float(SceneReactionAudioDuration+0.12):A.MaximumSeconds,false);
    OnSceneReactionRequested.Broadcast(Id,false);
    return SceneReactionRequestId==PlanRequestId; // A callback may have stopped the scene.
}
void ULocalLLMCharacterComponent::HandleSceneAudioPercent(const USoundWave*,const float Percent)
{if(FMath::IsFinite(Percent)) SceneAudioPercent=FMath::Max(SceneAudioPercent,Percent);}
void ULocalLLMCharacterComponent::HandleSceneAudioFinished()
{
    CompleteSceneReaction(LocalLLMSceneHandoff::CueFinishedNaturally(
        FPlatformTime::Seconds()-SceneReactionAudioStartedAt,SceneReactionAudioDuration,SceneAudioPercent));
}
void ULocalLLMCharacterComponent::CancelSceneReaction() { CompleteSceneReaction(false); }
void ULocalLLMCharacterComponent::CompleteSceneReaction(const bool bCompleted)
{
    if(!SceneReactionRequestId.IsValid()) return;
    const FGuid Request=SceneReactionRequestId; const FName Id=ActiveSceneReactionId;
    const bool bAudio=SceneReactionAudio!=nullptr;
    const FString Description=ActiveSceneAudibleDescription; ActiveSceneAudibleDescription.Reset();
    SceneReactionRequestId.Invalidate(); ActiveSceneReactionId=NAME_None;
    if(GetWorld()) GetWorld()->GetTimerManager().ClearTimer(SceneReactionTimer);
    UAudioComponent* Audio=SceneReactionAudio; SceneReactionAudio=nullptr;
    if(Audio)
    {
        if(!bCompleted) SceneReactionCooldowns.Add(Id,FPlatformTime::Seconds()+15.0);
        UE_LOG(LogTemp,Verbose,TEXT("Scene cue receipt: owner=%s plan=%s completed=%d playback_percent=%.3f"),
            *ResolveCharacterId().ToString(),*Request.ToString(),bCompleted,SceneAudioPercent);
        Audio->OnAudioFinished.RemoveDynamic(this,&ULocalLLMCharacterComponent::HandleSceneAudioFinished);
        Audio->OnAudioPlaybackPercent.RemoveDynamic(this,&ULocalLLMCharacterComponent::HandleSceneAudioPercent);
        Audio->Stop();
        Audio->DestroyComponent();
    }
    if(auto* Anim=SceneReactionAnimInstance.Get()) if(ActiveSceneMontage) Anim->Montage_Stop(0.15f,ActiveSceneMontage);
    SceneReactionAnimInstance.Reset(); ActiveSceneMontage=nullptr;
    if(ScenePresentationState==Id) ScenePresentationState=PreviousSceneState;
    if(!bCompleted) OnSceneReactionRequested.Broadcast(Id,true);
    if(ConversationRouter && bAudio) ConversationRouter->NotifySceneReactionFinished(this,Request,bCompleted,Description);
}
