// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "LocalLLMConversationRouterComponent.h"
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMCharacterSheet.h"
#include "LocalLLMSubsystem.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "Dialogue/LocalLLMGrounding.h"
#include "CollisionQueryParams.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "LocalMultimodalLLMModule.h"

namespace
{
constexpr double AmbientMovingSpeed=35.0; // centimeters/second
constexpr double AmbientConversationDwell=3.0;
constexpr double AmbientSocialDistance=600.0;
bool AppearsMoving(const AActor* Actor)
{
    return IsValid(Actor) && Actor->GetVelocity().SizeSquared()>FMath::Square(AmbientMovingSpeed);
}

bool MentionsName(const FString& Text,const FString& Name)
{
    if(Name.IsEmpty())return false;
    auto IsWord=[](TCHAR C){return FChar::IsAlnum(C) || C==TEXT('_');};
    for(int32 At=Text.Find(Name);At!=INDEX_NONE;
        At=Text.Find(Name,ESearchCase::IgnoreCase,ESearchDir::FromStart,At+1))
    {
        const int32 End=At+Name.Len();
        if((At==0 || !IsWord(Text[At-1])) && (End==Text.Len() || !IsWord(Text[End])))return true;
    }
    return false;
}
}

bool ULocalLLMConversationRouterComponent::CanEnterAmbientScene(const ULocalLLMCharacterComponent* C) const
{
    return IsValid(C) && IsValid(C->GetOwner()) && !C->ResolveCharacterId().IsNone() &&
        C->ResolveCharacterId()!=TEXT("Player") && C->bCanHear && C->bCanRespond &&
        C->bAutoSpeakGeneratedDialogue && C->IsDialogueParticipantReady() &&
        C->GetSessionId().IsValid() && IsValid(C->GetCharacterSpeechComponent()) &&
        !HasPendingReply(C) && C->BuildSceneParticipant().bMayRespond;
}

bool ULocalLLMConversationRouterComponent::InMutualSceneHearing(const ULocalLLMCharacterComponent* A,
    const ULocalLLMCharacterComponent* B,float Scale)
{
    if(!IsValid(A) || !IsValid(B) || A==B || !IsValid(A->GetOwner()) || !IsValid(B->GetOwner()) ||
        A->GetOwner()==B->GetOwner() || !A->bCanHear || !B->bCanHear ||
        !FMath::IsFinite(A->HearingRadiusCentimeters) || !FMath::IsFinite(B->HearingRadiusCentimeters))return false;
    const auto Radius=FMath::Min(A->HearingRadiusCentimeters,B->HearingRadiusCentimeters)*Scale;
    return Radius>0 && FVector::DistSquared(A->GetOwner()->GetActorLocation(),B->GetOwner()->GetActorLocation())<=FMath::Square(Radius);
}

bool ULocalLLMConversationRouterComponent::CanNoticeSceneNpc(const ULocalLLMCharacterComponent* Observer,
    const ULocalLLMCharacterComponent* Other) const
{
    if(!InMutualSceneHearing(Observer,Other) || !GetWorld())return false;
    const auto* A=Observer->GetOwner();const auto* B=Other->GetOwner();
    if(A->IsHidden() || B->IsHidden())return false;
    auto View=[](const AActor* Actor,FVector& Pos,FRotator& Facing)
    {
        Actor->GetActorEyesViewPoint(Pos,Facing);
        if(Pos.Equals(Actor->GetActorLocation()))
        {
            FVector Center,Extent;Actor->GetActorBounds(true,Center,Extent);
            Pos.Z+=Extent.Z*0.5;
        }
    };
    FVector Eye,Target;FRotator Facing,Unused;
    View(A,Eye,Facing);View(B,Target,Unused);
    const FVector Delta=Target-Eye;
    if(Delta.ContainsNaN() || (Delta.SizeSquared()>FMath::Square(200.f) &&
        FVector::DotProduct(Facing.Vector(),Delta.GetSafeNormal())<0.5))return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(LocalLLMSceneNpcSight),false,A);
    Query.AddIgnoredActor(B);
    return !GetWorld()->LineTraceTestByChannel(Eye,Target,ECC_Visibility,Query);
}

ULocalLLMConversationRouterComponent::FEncounterPair ULocalLLMConversationRouterComponent::FindAmbientFounders(double Now) const
{
    FEncounterPair Best;
    double BestDistance=MAX_dbl;
    TArray<ULocalLLMCharacterComponent*> Ready;
    for(ULocalLLMCharacterComponent* C:Participants)if(CanEnterAmbientScene(C))Ready.Add(C);
    for(int32 A=0;A<Ready.Num();++A)
        for(int32 B=A+1;B<Ready.Num();++B)
        {
            auto* First=Ready[A];auto* Second=Ready[B];
            const auto X=First->ResolveCharacterId(),Y=Second->ResolveCharacterId();
            if(X==Y || !InMutualSceneHearing(First,Second))continue;
            const FEncounterPair Candidate=X.LexicalLess(Y)?FEncounterPair(X,Y):FEncounterPair(Y,X);
            const double Distance=FVector::DistSquared(First->GetOwner()->GetActorLocation(),Second->GetOwner()->GetActorLocation());
            const bool bTieWins=Distance==BestDistance &&
                (Candidate.Key.LexicalLess(Best.Key) || (Candidate.Key==Best.Key && Candidate.Value.LexicalLess(Best.Value)));
            if(Distance>FMath::Square(AmbientSocialDistance) ||
                (Distance>BestDistance || (Distance==BestDistance && !bTieWins)) ||
                UsedEncounterPairs.Contains(Candidate) ||
                RecentAmbientEncounters.ContainsByPredicate([&](const auto& Recent)
                    {return Recent.Pair==Candidate && Recent.Outcome!=TEXT("ignore") && Now-Recent.At>=0 && Now-Recent.At<20;}) ||
                !CanNoticeSceneNpc(First,Second) || !CanNoticeSceneNpc(Second,First))continue;
            Best=Candidate;BestDistance=Distance;
        }
    return Best;
}

void ULocalLLMConversationRouterComponent::TickAmbientConversations(double Now)
{
    if(AmbientEncounterRequest.IsValid())
    {
        if(!bUseModelAmbientEncounterDecisions || Now>=AmbientDecisionDeadline || !CanActOnAmbientEncounter(PendingAmbientPair))
            CancelAmbientEncounter();
        return;
    }
    if(Now<NextAmbientScan)return;
    NextAmbientScan=Now+0.75;
    // Keep an encounter consumed until the pair separates beyond a small
    // band. Brief movement across the threshold must not restart a scene.
    UsedEncounterPairs.RemoveAll([&](const auto& Pair)
    {return !InMutualSceneHearing(FindCharacterById(Pair.Key),FindCharacterById(Pair.Value),1.15f);});
    if(!bModelReady || !Subsystem.IsValid() || bRoutedPushToTalkHeld || bSceneInputPending ||
       !bAutoQueueGeneratedSpeech || !Subsystem->GetRegisteredTools().IsEmpty() || UsedEncounterPairs.Num()>=128)
    {PendingAmbientPair={};return;}
    for(ULocalLLMCharacterComponent* C:Participants)
        if(HasPendingReply(C)){PendingAmbientPair={};return;}
    const auto Pair=FindAmbientFounders(Now);
    const auto* A=FindCharacterById(Pair.Key);const auto* B=FindCharacterById(Pair.Value);
    if(!A || !B){PendingAmbientPair={};return;}
    const FVector First=A->GetOwner()->GetActorLocation(),Second=B->GetOwner()->GetActorLocation();
    if(Pair!=PendingAmbientPair)
    {
        PendingAmbientPair=Pair;AmbientPairSince=AmbientStillSince=AmbientLastSample=Now;
        AmbientFirstLocation=First;AmbientSecondLocation=Second;return;
    }
    const auto MovementThreshold=FMath::Square(AmbientMovingSpeed*FMath::Max(0.1,Now-AmbientLastSample));
    const bool bPassing=AppearsMoving(A->GetOwner()) || AppearsMoving(B->GetOwner()) ||
        FVector::DistSquared(First,AmbientFirstLocation)>MovementThreshold ||
        FVector::DistSquared(Second,AmbientSecondLocation)>MovementThreshold;
    AmbientFirstLocation=First;AmbientSecondLocation=Second;AmbientLastSample=Now;
    if(bPassing)AmbientStillSince=Now;
    const bool bCanTalk=!bPassing && Now-AmbientStillSince>=AmbientConversationDwell;
    if(!bCanTalk && (!bPassing || Now-AmbientPairSince<0.5))return;
    UsedEncounterPairs.AddUnique(Pair); // One decision per encounter, even for ignore or a cancellation.
    if(!bUseModelAmbientEncounterDecisions)
    {
        ApplyAmbientEncounter(Pair,bCanTalk?TEXT("talk"):TEXT("greet"),bCanTalk,Now);
        PendingAmbientPair={};
        return;
    }
    auto Describe=[&](const ULocalLLMCharacterComponent* Self,FName Other)
    {
        FString Description=LocalLLMGrounding::SceneQuote(Self->ResolveDisplayName().Left(80))+
            TEXT(" activity: ")+LocalLLMGrounding::SceneQuote(Self->GetScenePresentationState().ToString().Left(64))+
            TEXT("; public description: ")+LocalLLMGrounding::SceneQuote(Self->ScenePublicDescription.Left(256));
        if(Self->CharacterSheet)
            for(const auto& Link:Self->CharacterSheet->Character.Relationships)
                if(Link.CharacterId==Other)
                {
                    Description+=TEXT("; relationship toward the other NPC: ")+LocalLLMGrounding::SceneQuote(Link.Description.Left(400));
                    break;
                }
        return Description;
    };
    FString Context=Describe(A,Pair.Value)+TEXT("\n")+Describe(B,Pair.Key)+
        (bCanTalk?TEXT("\nThey have lingered together, both available."):TEXT("\nAt least one is still moving past."));
    if(const auto* Recent=RecentAmbientEncounters.FindByPredicate([&](const auto& Item){return Item.Pair==Pair;}))
        Context+=FString::Printf(TEXT("\nTheir last ambient outcome was %s, about %.0f seconds ago."),
            *Recent->Outcome,FMath::Max(0.0,Now-Recent->At));
    AmbientDecisionRevision=Subsystem->GetDialogueContextRevision();
    AmbientEncounterRequest=Subsystem->DecideAmbientEncounter(Context,bCanTalk);
    AmbientDecisionDeadline=Now+2.5;bAmbientDecisionAllowsTalk=bCanTalk;
    if(!AmbientEncounterRequest.IsValid())PendingAmbientPair={};
}

bool ULocalLLMConversationRouterComponent::CanActOnAmbientEncounter(const FEncounterPair& Pair) const
{
    if(!bAutoStartNearbyConversations || GroupConversation.bActive || bChangingGroup || bRoutedPushToTalkHeld ||
       bSceneInputPending || !bModelReady || !bAutoQueueGeneratedSpeech || !Subsystem.IsValid() ||
       !Subsystem->GetRegisteredTools().IsEmpty())return false;
    const auto* A=FindCharacterById(Pair.Key);const auto* B=FindCharacterById(Pair.Value);
    if(!CanEnterAmbientScene(A) || !CanEnterAmbientScene(B) ||
        !CanNoticeSceneNpc(A,B) || !CanNoticeSceneNpc(B,A))return false;
    if(FVector::DistSquared(A->GetOwner()->GetActorLocation(),B->GetOwner()->GetActorLocation())>
        FMath::Square(AmbientSocialDistance))return false;
    for(ULocalLLMCharacterComponent* Character:Participants)if(HasPendingReply(Character))return false;
    return true;
}

void ULocalLLMConversationRouterComponent::ApplyAmbientEncounter(const FEncounterPair& Pair,const FString& Outcome,
    bool bCanTalk,double Now)
{
    if(!CanActOnAmbientEncounter(Pair))return;
    auto* A=FindCharacterById(Pair.Key);const auto* B=FindCharacterById(Pair.Value);
    FString Result=TEXT("ignore");
    if(Outcome==TEXT("greet"))
    {
        // One local utterance; no group, navigation command, or speculative memory.
        if(A->SpeakDialogue(NSLOCTEXT("LocalMultimodalLLM","AmbientGreeting","Hello.").ToString()))
            Result=TEXT("greet");
    }
    else if(Outcome==TEXT("talk") && bCanTalk && !AppearsMoving(A->GetOwner()) && !AppearsMoving(B->GetOwner()) &&
        FVector::DistSquared(A->GetOwner()->GetActorLocation(),AmbientFirstLocation)<=FMath::Square(35.0) &&
        FVector::DistSquared(B->GetOwner()->GetActorLocation(),AmbientSecondLocation)<=FMath::Square(35.0))
    {
        // A safety budget, not a target: the model can choose End after the opener.
        constexpr int32 AmbientTurnBudget = 7;
        if(StartGroupConversationInternal({Pair.Key,Pair.Value},
            TEXT("Start a brief, natural conversation about something relevant to both of you here. Speak from your own knowledge."),AmbientTurnBudget,true))
            Result=TEXT("talk");
    }
    RecentAmbientEncounters.RemoveAll([&](const auto& Recent){return Recent.Pair==Pair || Now-Recent.At>300.0;});
    if(RecentAmbientEncounters.Num()>=128)RecentAmbientEncounters.RemoveAt(0);
    RecentAmbientEncounters.Add({Pair,Now,Result});
    UE_LOG(LogLocalLLMConversationRouter,Verbose,TEXT("Ambient encounter %s / %s: %s"),*Pair.Key.ToString(),*Pair.Value.ToString(),*Result);
}

void ULocalLLMConversationRouterComponent::CancelAmbientEncounter()
{
    const auto Id=AmbientEncounterRequest;AmbientEncounterRequest.Invalidate();PendingAmbientPair={};
    if(Id.IsValid() && Subsystem.IsValid())Subsystem->Cancel(Id);
}

bool ULocalLLMConversationRouterComponent::HandleAmbientEncounterEvent(const FLocalLLMEvent& Event)
{
    if(Event.Type==ELocalLLMEventType::AmbientEncounterDecided)
    {
        if(AmbientEncounterRequest.IsValid() && Event.RequestId==AmbientEncounterRequest)
        {
            const auto Pair=PendingAmbientPair;AmbientEncounterRequest.Invalidate();PendingAmbientPair={};
            const double Now=FPlatformTime::Seconds();
            if(bUseModelAmbientEncounterDecisions && Now<=AmbientDecisionDeadline && Subsystem.IsValid() &&
                AmbientDecisionRevision==Subsystem->GetDialogueContextRevision())
                ApplyAmbientEncounter(Pair,Event.Text,bAmbientDecisionAllowsTalk,Now);
        }
        return true;
    }
    if(Event.Type==ELocalLLMEventType::Error && AmbientEncounterRequest.IsValid() && Event.RequestId==AmbientEncounterRequest)
    {AmbientEncounterRequest.Invalidate();PendingAmbientPair={};return true;}
    return false;
}

bool ULocalLLMConversationRouterComponent::AdmitNearbySceneNpc()
{
    if(!bDirectedGroup || !GroupConversation.bActive || SceneDelivered.IsEmpty() ||
        GroupConversation.CharacterIds.Num()>=8)return false;
    TArray<const ULocalLLMCharacterComponent*> Members;
    for(const auto Id:GroupConversation.CharacterIds)
        if(const auto* C=FindCharacterById(Id))Members.Add(C);
    if(Members.Num()!=GroupConversation.CharacterIds.Num())return false;
    FVector PlayerLocation,Unused;
    const bool bPlayerCanBeHeard=bScenePlayerJoined && GetAttentionView(PlayerLocation,Unused);
    auto IsNamed=[&](const ULocalLLMCharacterComponent* C)
    {return MentionsName(ScenePlayerText,C->ResolveCharacterId().ToString()) || MentionsName(ScenePlayerText,C->ResolveDisplayName());};
    int32 NamedCount=0;
    if(!ScenePlayerText.IsEmpty())
        for(ULocalLLMCharacterComponent* C:Participants)if(IsValid(C) && IsNamed(C))++NamedCount;
    FName BestId;double BestDistance=MAX_dbl;bool bBestNamed=false;
    for(ULocalLLMCharacterComponent* C:Participants)
    {
        if(!CanEnterAmbientScene(C) || GroupConversation.CharacterIds.Contains(C->ResolveCharacterId()) ||
            Members.ContainsByPredicate([&](const auto* M){return !InMutualSceneHearing(M,C);}))continue;
        // An NPC must not be inserted mid-player-turn if it couldn't hear
        // that turn, even though it can hear all of the nearby NPCs.
        if(bScenePlayerJoined && (!bPlayerCanBeHeard ||
            FVector::DistSquared(PlayerLocation,C->GetOwner()->GetActorLocation())>FMath::Square(C->HearingRadiusCentimeters)))continue;
        const bool bNamed=bPlayerCanBeHeard && NamedCount==1 && IsNamed(C);
        double Distance=MAX_dbl;
        for(const auto* Member:Members)
            if(bNamed || CanNoticeSceneNpc(Member,C))
                Distance=FMath::Min(Distance,FVector::DistSquared(Member->GetOwner()->GetActorLocation(),C->GetOwner()->GetActorLocation()));
        const FName Id=C->ResolveCharacterId();
        if(Distance==MAX_dbl || (bBestNamed && !bNamed))continue;
        if(BestId.IsNone() || (bNamed && !bBestNamed) || Distance<BestDistance ||
            (Distance==BestDistance && Id.LexicalLess(BestId)))
        {BestId=Id;BestDistance=Distance;bBestNamed=bNamed;}
    }
    if(BestId.IsNone())return false;
    for(FName Member:GroupConversation.CharacterIds)
        if(UsedEncounterPairs.Num()<128)
            UsedEncounterPairs.AddUnique(Member.LexicalLess(BestId)?FEncounterPair(Member,BestId):FEncounterPair(BestId,Member));
    GroupConversation.CharacterIds.Add(BestId);
    ++SceneRevision;
    UE_LOG(LogLocalLLMConversationRouter,Display,TEXT("Group %s admitted %s (%s)"),
        *GroupConversation.ConversationId.ToString(),*BestId.ToString(),bBestNamed?TEXT("named by Player"):TEXT("noticed"));
    return true;
}
