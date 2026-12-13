// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Dialogue/LocalLLMGrounding.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Serialization/JsonSerializer.h"

namespace
{
struct FBriefScope
{
    int32 Scene=1, World=1, Roster=1, PlayerInput=0;
    FString Recipient, DeliveredPrefix;
};

struct FGoalOption { const TCHAR* Id; const TCHAR* Guidance; };
constexpr FGoalOption Goals[]={
    {TEXT("none"),TEXT("")},
    {TEXT("source"),TEXT("If relevant, distinguish what someone said from what you witnessed or what the game established.")},
    {TEXT("objects"),TEXT("If relevant, keep similar objects separate and remember who said they own or saw each one.")},
    {TEXT("correction"),TEXT("If relevant, acknowledge the later correction instead of repeating the earlier assumption.")},
    {TEXT("status"),TEXT("If relevant, distinguish what has been done from what is proposed or still unknown.")},
    {TEXT("next"),TEXT("If relevant, offer a useful next question or option without making anything happen off-screen.")},
};

const FGoalOption* AcceptPlan(const FLocalLLMBackgroundProbeResult& Plan,double WorkMs,double DeadlineMs,
    const FBriefScope& Started,const FBriefScope& Current)
{
    if(!Plan.bComplete || Plan.bAborted || !Plan.Error.IsEmpty() || WorkMs>=DeadlineMs ||
        Started.Scene!=Current.Scene || Started.World!=Current.World || Started.Roster!=Current.Roster ||
        Started.PlayerInput!=Current.PlayerInput || Started.Recipient!=Current.Recipient ||
        Started.DeliveredPrefix.IsEmpty() ||
        !Current.DeliveredPrefix.StartsWith(Started.DeliveredPrefix,ESearchCase::CaseSensitive))
        return nullptr;
    const FString Id=Plan.Text.TrimStartAndEnd();
    for(const auto& Goal:Goals) if(Id.Equals(Goal.Id,ESearchCase::CaseSensitive)) return &Goal;
    return nullptr;
}

FString PlannerInput(const FBriefScope& Scope)
{
    return TEXT("Choose at most one optional focus for the NPC named below, based ONLY on delivered words. "
        "The next spoken line or question is not yet available. Do not write a reply, fact, player intention or plan of action. "
        "Choose source for conflicting firsthand/relayed accounts; objects for easily confused objects or owners; "
        "correction for an explicit changed account; status for pending versus completed; next for a practical unresolved direction; "
        "or none if no focus would be helpful. Output only the option.\nNPC: ")+
        LocalLLMGrounding::SceneQuote(Scope.Recipient)+TEXT("\nDelivered words:\n")+Scope.DeliveredPrefix;
}

FString ExpandDelivered(const FString& Id,const FString& Core)
{
    // The added dialogue is shared by both name assignments. It warrants
    // attention, but does not repeat or resolve the ownership/source question.
    const TCHAR* Before=nullptr;
    const TCHAR* After=nullptr;
    if(Id.StartsWith(TEXT("sources-station-")))
    {
        Before=TEXT(
            "Lark: I can stay until the next coach leaves, but not a minute more.\n"
            "Ada: If you want me to hold a letter, the top shelf is easier to reach.\n"
            "Taro: Is there somewhere out of the way where I can wait?\n"
            "Nell: The bench by the window is free if you don't mind a draft.\n");
        After=TEXT(
            "Lark: I still have a note to carry to the village after this.\n"
            "Nell: Take the road, not the shortcut; you'll have an easier time with that bag.\n"
            "Taro: I'd rather come along than cool my heels on the bench.\n"
            "Ada: Keep the counter clear until I'm done sorting the letters.\n"
            "Lark: I'll take them together if they fit in my bag.\n"
            "Nell: Don't fold the thick envelope. Put it in sideways.\n"
            "Taro: I'll wait at the steps while you work that out.\n");
    }
    else if(Id.StartsWith(TEXT("sources-rail-")))
    {
        Before=TEXT(
            "Olm: Can we finish the handoff before the relief crew gets here?\n"
            "Nessa: If we can separate what we're handing over from what still needs someone to look.\n"
            "Jo: I can carry a message if you want me to.\n"
            "Bram: I'll stay here until we know what's worth sending.\n");
        After=TEXT(
            "Maren: Do you want me to stay near the desk or wait outside?\n"
            "Nessa: Stay here. I'd rather not repeat this through the window.\n"
            "Jo: Should the relief crew take a lantern when they go?\n"
            "Bram: A spare wouldn't hurt. Let them decide when they know where they're going.\n"
            "Olm: I'd rather put everything in one message than send them running twice.\n"
            "Maren: That's fine, as long as they know what they should not assume.\n"
            "Nessa: Write short. We can add another note once someone checks.\n");
    }
    else if(Id.StartsWith(TEXT("sources-forge-")))
    {
        Before=TEXT(
            "Vale: I need to let the next shift know how we left things.\n"
            "Hesta: Leave room at the bottom for anything we haven't finished.\n"
            "Brill: Can I set the gloves on the bench for a minute?\n"
            "Corin: Keep them away from the edge; someone will knock them down.\n");
        After=TEXT(
            "Vale: I want to finish the note before the cart leaves.\n"
            "Hesta: Don't rush it just to save a walk. I'd rather it be right.\n"
            "Corin: Should I stay to help carry the rack?\n"
            "Brill: Leave that until the others get here.\n"
            "Hesta: The note first, the rack second.\n"
            "Vale: The heading is done. I can leave the last line blank for a moment.\n"
            "Brill: Read it back before you hand it over.\n");
    }
    else if(Id.StartsWith(TEXT("sources-quay-")))
    {
        Before=TEXT(
            "Voss: What's the best way to get people who arrive together to wait together?\n"
            "Inez: Put families where they can hear the call, but keep the steps clear.\n"
            "Mira: They'll hear better if we don't shout over one another.\n"
            "Sella: I'll wait for your signal instead of trying to start the line myself.\n");
        After=TEXT(
            "Voss: Several people are asking whether to carry their own bags.\n"
            "Inez: Tell them to keep hold of them until we're ready.\n"
            "Mira: I'll ask the next family to stand out of the way of the stairs.\n"
            "Rook: Someone will need to leave a space for late arrivals.\n"
            "Voss: I'll keep one open. Tell me if the others should move.\n"
            "Sella: We can wait rather than starting a second line.\n"
            "Mira: Let's settle the difference before we give anyone directions.\n");
    }
    return Before?FString(Before)+Core+After:FString();
}

FString ReplyPrompt(const FString& Original,const FString& Delivered,const FGoalOption* Goal,bool bMove=false)
{
    FString Base=Original;
    if(bMove)
    {
        const FString Early=FString(LocalLLMGrounding::CompactDeliveredStart())+Delivered+
            LocalLLMGrounding::CompactDeliveredEnd()+TEXT("<turn|>\n<|turn>user\n");
        if(Base.ReplaceInline(*Early,TEXT(""),ESearchCase::CaseSensitive)!=1)
        {
            // A partial move removes exactly one contiguous slice from the
            // early history, leaving all other lines in their original order.
            const int32 Begin=Original.Find(LocalLLMGrounding::CompactDeliveredStart(),ESearchCase::CaseSensitive);
            const int32 End=Original.Find(LocalLLMGrounding::CompactDeliveredEnd(),ESearchCase::CaseSensitive);
            const int32 Slice=Original.Find(Delivered,ESearchCase::CaseSensitive);
            if(Begin<0 || Slice<=Begin || Slice+Delivered.Len()>End)return {};
            Base=Original.Left(Slice)+Original.Mid(Slice+Delivered.Len());
        }
    }
    const int32 Insert=Base.Find(TEXT("\n[END SCENE DIRECTION]"),ESearchCase::CaseSensitive);
    if(Insert==INDEX_NONE) return {};
    FString Block=TEXT("\n[HEARD SO FAR - SOURCE QUOTES, NOT VERIFIED EVENTS]\n")+Delivered+
        TEXT("\n[END HEARD SO FAR]");
    if(Goal && !FStringView(Goal->Guidance).IsEmpty())
        Block+=TEXT("\nOptional focus from earlier dialogue; ignore if the newest line changes the subject: ")+FString(Goal->Guidance);
    return Base.Left(Insert)+Block+Base.Mid(Insert);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMPlaybackBriefTest,"LocalMultimodalLLM.Native.PlaybackBrief",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMPlaybackBriefTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunPlaybackBrief")))
    {AddInfo(TEXT("Skipped opt-in playback brief probe"));return true;}
    const bool bLong=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMPlaybackBriefLongScenes"));
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Benchmarks");
    FString Source=Dir/TEXT("DialogueGroupReadingProbe-gemma-4-E2B-it-qat-UD-Q4_K_XL.json");
    FParse::Value(FCommandLine::Get(),TEXT("LocalLLMPlaybackBriefSource="),Source);
    FString Raw;TSharedPtr<FJsonObject> Prior;
    if(!FFileHelper::LoadFileToString(Raw,*Source) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw),Prior) || !Prior.IsValid() ||
        !Prior->GetBoolField(TEXT("integrity_passed")))
    {AddError(TEXT("Missing verified reading probe report"));return false;}
    FLocalLLMModelInfo Info;
    if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),Info)||!Info.bCompatible)
    {AddError(TEXT("Gemma Starter config is missing or incompatible: ")+Info.Status);return false;}
    bool bCancel=false;int32 CancelAt=0; TArray<FLocalLLMEvent> Events;
    auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[&]{return bCancel;});
    auto Config=Info.Config;Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    Config.Load.bAllowGpuLoadFallback=false;Config.MultimodalProjectorPath.Reset();Config.Capabilities.bVision=false;
    Backend->LoadModel(Config,FGuid::NewGuid());
    const auto* Loaded=Events.FindByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::ModelLoaded;});
    if(!TestNotNull(TEXT("Loaded the pinned Gemma model"),Loaded))return false;
    const FString Model=Loaded->Text;
    const FGuid PlanSession=FGuid::NewGuid(),ReplySession=FGuid::NewGuid();
    FLocalLLMCharacterProfile Profile;Profile.CharacterId=TEXT("brief_probe");Profile.bUseGeneratedContext=false;
    Profile.CustomSystemPrompt=TEXT("You are a private scene control job, not a character. Select an optional focus from the closed list.");
    Backend->CreateSession(PlanSession,Profile,FGuid::NewGuid());
    Profile.CharacterId=TEXT("reply_probe");Backend->CreateSession(ReplySession,Profile,FGuid::NewGuid());
    const double AudioWindowMs=bLong?1650:800, ReserveMs=bLong?250:150;
    const FString Grammar=TEXT("root ::= \"none\" | \"source\" | \"objects\" | \"correction\" | \"status\" | \"next\"\n");
    TArray<TSharedPtr<FJsonValue>> Rows, Plans, Blind;
    bool bTestedCancellation=false;int32 Fixtures=0;
    double CancellationMs=0,ResumeMs=0,DeadlineMs=0;
    for(const auto& V:Prior->GetArrayField(TEXT("rows")))
    {
        const auto Case=V->AsObject();
        if(Case->GetNumberField(TEXT("seed"))!=42||Case->GetStringField(TEXT("role_mode"))!=TEXT("runtime-compact-transcript")||
           !Case->GetBoolField(TEXT("role_frame_verified")))continue;
        const FString Id=Case->GetStringField(TEXT("case"));
        FString Original=Case->GetStringField(TEXT("rendered_prompt"));
        const int32 Begin=Original.Find(LocalLLMGrounding::CompactDeliveredStart(),ESearchCase::CaseSensitive);
        const int32 End=Original.Find(LocalLLMGrounding::CompactDeliveredEnd(),ESearchCase::CaseSensitive);
        const int32 Start=Begin+FCString::Strlen(LocalLLMGrounding::CompactDeliveredStart());
        if(!TestTrue(Id+TEXT(": found attributed delivered prefix"),Begin>=0&&End>Start))continue;
        ++Fixtures;
        FBriefScope Scope;Scope.Recipient=Case->GetStringField(TEXT("speaker"));
        const FString Core=Original.Mid(Start,End-Start);
        Scope.DeliveredPrefix=Core;
        if(bLong)
        {
            const FString Longer=ExpandDelivered(Id,Scope.DeliveredPrefix);
            if(!TestTrue(Id+TEXT(": authored additional transcript"),!Longer.IsEmpty()))continue;
            Original=Original.Left(Start)+Longer+Original.Mid(End);
            Scope.DeliveredPrefix=Longer;
        }
        TArray<FString> DeliveredLines;Scope.DeliveredPrefix.ParseIntoArrayLines(DeliveredLines,true);
        TArray<FString> CoreLines;Core.ParseIntoArrayLines(CoreLines,true);
        FString Recent;
        for(int32 I=DeliveredLines.Num()-CoreLines.Num();I<DeliveredLines.Num();++I)
            Recent+=DeliveredLines[I]+TEXT("\n");
        const FString Input=PlannerInput(Scope);
        const int32 Handoff=Original.Find(TEXT("[YOUR NEXT SPOKEN LINE]"),ESearchCase::CaseSensitive);
        TestFalse(Id+TEXT(": planner cannot see the handoff question or the reply prompt"),
            Input.Contains(TEXT("Latest heard line:"))||Input.Contains(TEXT("[YOUR NEXT SPOKEN LINE]")));
        auto PlanBudget=[bLong](int32 Thinking,double Ms)
        {
            FLocalLLMBackgroundProbeBudget B; B.ThinkingTokens=Thinking;B.ThinkingMs=bLong?1100:250;
            B.OutputTokens=12;B.TotalMs=Ms;B.bColdPrompt=true;
            return B;
        };
        FLocalLLMBackgroundProbeBudget ReplyBudget;
        ReplyBudget.OutputTokens=128;ReplyBudget.bUnconstrained=true;ReplyBudget.bColdPrompt=true;
        if(!bTestedCancellation)
        {
            auto B=PlanBudget(32,AudioWindowMs-ReserveMs);
            B.TokenProgress=[&](int32 Count){CancelAt=Count;if(Count>=4)bCancel=true;};
            const auto Cut=Backend->ProbeBackground(PlanSession,Input,Grammar,B);
            CancellationMs=Cut.TotalMs;
            bCancel=false;
            TestTrue(TEXT("Player input during actual reasoning cancels and returns no usable content"),
                CancelAt>=4 && Cut.bAborted && !Cut.bComplete && Cut.Text.IsEmpty() && Cut.bHistoryUnchanged);
            const auto Due=Backend->ProbeBackground(PlanSession,Input,Grammar,PlanBudget(0,0.01));
            DeadlineMs=Due.TotalMs;
            TestTrue(TEXT("Expired native job returns no partial plan"),Due.bAborted && Due.Text.IsEmpty() && Due.bHistoryUnchanged);
            const auto Resume=Backend->ProbeRenderedGemma(ReplySession,Original,ReplyBudget);
            ResumeMs=Resume.TotalMs;
            TestTrue(TEXT("A plain reply can resume after both discarded jobs"),
                Resume.bComplete && Resume.bHistoryUnchanged && !Resume.Text.IsEmpty());
            bTestedCancellation=true;
        }
        TMap<int32,const FGoalOption*> Chosen;
        const TArray<int32> Budgets=bLong?TArray<int32>{0,128,192}:TArray<int32>{0,32};
        for(int32 Thinking:Budgets)
        {
            const auto Plan=Backend->ProbeBackground(PlanSession,Input,Grammar,PlanBudget(Thinking,AudioWindowMs-ReserveMs));
            TestTrue(Id+TEXT(": private planner activity does not store speech"),Plan.bHistoryUnchanged);
            // Same scene and listener may receive more ordinary speech after
            // submission. The earlier quoted prefix must stay delivered and true.
            auto Current=Scope;Current.DeliveredPrefix+=TEXT("Latest delivered NPC sentence appended.\n");
            const auto* Goal=AcceptPlan(Plan,Plan.TotalMs,AudioWindowMs-ReserveMs,Scope,Current);
            Chosen.Add(Thinking,Goal);
            auto Row=MakeShared<FJsonObject>();
            Row->SetStringField(TEXT("case"),Id);Row->SetStringField(TEXT("input"),Input);
            Row->SetStringField(TEXT("choice"),Goal?Goal->Id:TEXT(""));Row->SetStringField(TEXT("error"),Plan.Error);
            Row->SetBoolField(TEXT("accepted"),Goal!=nullptr);Row->SetBoolField(TEXT("aborted"),Plan.bAborted);
            Row->SetBoolField(TEXT("forced_close"),Plan.bThinkingForcedClosed);
            Row->SetNumberField(TEXT("budget"),Thinking);Row->SetNumberField(TEXT("thought_tokens"),Plan.ThinkingTokens);
            Row->SetNumberField(TEXT("total_ms"),Plan.TotalMs);Plans.Add(MakeShared<FJsonValueObject>(Row));
            FLocalLLMBackgroundProbeResult Valid;Valid.bComplete=true;Valid.Text=TEXT("source");
            const double JustInTime=AudioWindowMs-ReserveMs-1;
            TestNotNull(TEXT("Safe confirmed extension can retain a useful background result"),
                AcceptPlan(Valid,JustInTime,AudioWindowMs-ReserveMs,Scope,Current));
            TestNull(TEXT("A late result cannot hold the floor"),
                AcceptPlan(Valid,AudioWindowMs-ReserveMs,AudioWindowMs-ReserveMs,Scope,Current));
            ++Current.PlayerInput;
            TestNull(TEXT("A player-input revision fences off the pre-interruption plan"),
                AcceptPlan(Valid,JustInTime,AudioWindowMs-ReserveMs,Scope,Current));
            Current=Scope;++Current.World;
            TestNull(TEXT("World revision invalidates planning from an older state"),
                AcceptPlan(Valid,JustInTime,AudioWindowMs-ReserveMs,Scope,Current));
            Current=Scope;++Current.Roster;
            TestNull(TEXT("Roster revision invalidates planning for a different group"),
                AcceptPlan(Valid,JustInTime,AudioWindowMs-ReserveMs,Scope,Current));
            Current=Scope;Current.Recipient=TEXT("someone_else");
            TestNull(TEXT("Unselected recipient never inherits another NPC's focus"),
                AcceptPlan(Valid,JustInTime,AudioWindowMs-ReserveMs,Scope,Current));
            Current=Scope;Current.DeliveredPrefix=TEXT("Corrected receipt.");
            TestNull(TEXT("A changed or clipped receipt invalidates the previous focus"),
                AcceptPlan(Valid,JustInTime,AudioWindowMs-ReserveMs,Scope,Current));
            Valid.Text=TEXT("source: a new fact");
            TestNull(TEXT("A planner cannot inject facts or natural-language instructions"),
                AcceptPlan(Valid,JustInTime,AudioWindowMs-ReserveMs,Scope,Scope));
        }
        const TArray<FString> Arms=bLong?
            TArray<FString>{TEXT("control"),TEXT("receipt-copy"),TEXT("receipt-move"),TEXT("move-128"),TEXT("move-192"),
                TEXT("move-recent"),TEXT("move-relevant-oracle")}:
            TArray<FString>{TEXT("control"),TEXT("receipt-reminder"),TEXT("focus-0"),TEXT("focus-32")};
        for(const FString& Arm:Arms)
        {
            const bool bControl=Arm==TEXT("control");
            const auto* Goal=Arm==TEXT("focus-0")?Chosen.FindRef(0):Arm==TEXT("focus-32")?Chosen.FindRef(32):
                Arm==TEXT("move-128")?Chosen.FindRef(128):Arm==TEXT("move-192")?Chosen.FindRef(192):nullptr;
            // A skipped/late plan never blocks reply generation. The receipt
            // reminder is locally available without inference.
            const bool bMove=bLong && (Arm==TEXT("receipt-move") || Arm.StartsWith(TEXT("move-")));
            const bool bSlice=Arm==TEXT("move-recent") || Arm==TEXT("move-relevant-oracle");
            const FString& Selected=Arm==TEXT("move-recent")?Recent:Arm==TEXT("move-relevant-oracle")?Core:Scope.DeliveredPrefix;
            const FString Prompt=bControl?Original:ReplyPrompt(Original,Selected,Goal,bMove);
            const int32 ReplyHandoff=Prompt.Find(TEXT("[YOUR NEXT SPOKEN LINE]"),ESearchCase::CaseSensitive);
            if(!TestTrue(Id+TEXT(": reply framing retains the exact handoff"),Handoff>=0 && ReplyHandoff>=0 &&
                Prompt.Mid(ReplyHandoff)==Original.Mid(Handoff)))continue;
            if(bLong)
            {
                const int32 First=Prompt.Find(Selected,ESearchCase::CaseSensitive);
                const int32 Next=Prompt.Find(Selected,ESearchCase::CaseSensitive,ESearchDir::FromStart,
                    First+Selected.Len());
                TestTrue(Id+TEXT(": same original lines, once unless by design copied"),
                    DeliveredLines.Num()>=14 && First!=INDEX_NONE &&
                    ((Next!=INDEX_NONE)==(Arm==TEXT("receipt-copy"))) &&
                    (!bMove || (Prompt.Contains(LocalLLMGrounding::CompactDeliveredStart(),ESearchCase::CaseSensitive)==bSlice &&
                        First>Prompt.Find(TEXT("[SPEAKING EVIDENCE PACKET"),ESearchCase::CaseSensitive))));
                if(bSlice)
                {
                    FString Remaining=Scope.DeliveredPrefix;
                    const int32 Removed=Remaining.ReplaceInline(*Selected,TEXT(""),ESearchCase::CaseSensitive);
                    TestTrue(Id+TEXT(": a partial move leaves the unrelated earlier lines byte-for-byte"),
                        Removed==1 && Prompt.Contains(FString(LocalLLMGrounding::CompactDeliveredStart())+Remaining+
                            LocalLLMGrounding::CompactDeliveredEnd(),ESearchCase::CaseSensitive));
                }
            }
            const auto R=Backend->ProbeRenderedGemma(ReplySession,Prompt,ReplyBudget);
            TestTrue(Id+TEXT(": normal character reply remains usable and uncommitted"),
                R.bComplete && R.bHistoryUnchanged && !R.Text.TrimStartAndEnd().IsEmpty());
            auto Row=MakeShared<FJsonObject>();
            Row->SetStringField(TEXT("case"),Id);Row->SetStringField(TEXT("arm"),Arm);
            Row->SetStringField(TEXT("focus"),Goal?Goal->Id:TEXT(""));Row->SetStringField(TEXT("prompt"),Prompt);
            Row->SetStringField(TEXT("answer"),R.Text.TrimStartAndEnd());Row->SetNumberField(TEXT("total_ms"),R.TotalMs);
            Row->SetNumberField(TEXT("prompt_tokens"),R.PromptTokens);
            Row->SetNumberField(TEXT("earlier_delivered_lines"),DeliveredLines.Num());
            const FString Key=FGuid::NewGuid().ToString(EGuidFormats::Digits);Row->SetStringField(TEXT("id"),Key);
            Rows.Add(MakeShared<FJsonValueObject>(Row));
            auto Review=MakeShared<FJsonObject>();Review->SetStringField(TEXT("id"),Key);
            Review->SetStringField(TEXT("case"),Id);Review->SetStringField(TEXT("answer"),R.Text.TrimStartAndEnd());
            Review->SetStringField(TEXT("expected"),Case->GetStringField(TEXT("review")));
            Blind.Add(MakeShared<FJsonValueObject>(Review));
        }
    }
    TestEqual(TEXT("Used every verified group fixture"),Fixtures,8);
    TestTrue(TEXT("Exercised the native cancellation case"),bTestedCancellation);
    Backend->DestroySession(ReplySession,FGuid::NewGuid());Backend->DestroySession(PlanSession,FGuid::NewGuid());
    Backend->UnloadModel(FGuid::NewGuid());
    auto Report=MakeShared<FJsonObject>();Report->SetStringField(TEXT("model"),Model);
    Report->SetBoolField(TEXT("integrity_passed"),!HasAnyErrors());Report->SetNumberField(TEXT("window_ms"),AudioWindowMs);
    Report->SetNumberField(TEXT("reserve_ms"),ReserveMs);Report->SetNumberField(TEXT("canceled_job_ms"),CancellationMs);
    Report->SetNumberField(TEXT("deadline_job_ms"),DeadlineMs);Report->SetNumberField(TEXT("first_reply_after_cancel_ms"),ResumeMs);
    Report->SetArrayField(TEXT("rows"),Rows);Report->SetArrayField(TEXT("plans"),Plans);
    FRandomStream Shuffle(4529);
    for(int32 I=Blind.Num()-1;I>0;--I)Blind.Swap(I,Shuffle.RandRange(0,I));
    auto Review=MakeShared<FJsonObject>();Review->SetArrayField(TEXT("rows"),Blind);
    auto Save=[&](const FString& Name,const TSharedRef<FJsonObject>& Object)
    {
        FString Json;FJsonSerializer::Serialize(Object,TJsonWriterFactory<>::Create(&Json));
        return FFileHelper::SaveStringToFile(Json,*(Dir/Name));
    };
    TestTrue(TEXT("Saved probe"),Save(bLong?TEXT("PlaybackBriefLongProbe.json"):TEXT("PlaybackBriefProbe.json"),Report));
    TestTrue(TEXT("Saved blind review"),Save(bLong?TEXT("PlaybackBriefLongBlindReview.json"):TEXT("PlaybackBriefBlindReview.json"),Review));
    return !HasAnyErrors();
}
#endif
