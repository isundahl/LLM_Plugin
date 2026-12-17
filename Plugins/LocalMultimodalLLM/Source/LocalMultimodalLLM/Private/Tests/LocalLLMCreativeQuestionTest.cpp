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
struct FCreativeNpc
{
    const TCHAR* Name;
    const TCHAR* PublicRole;
    const TCHAR* PrivateNote;
};

struct FCreativeScene
{
    const TCHAR* Id;
    const TCHAR* Topic;
    const TCHAR* SharedFacts;
    TArray<FCreativeNpc> Cast;
    const TCHAR* Opening;
};

TArray<FCreativeScene> CreativeScenes(bool bIncludeHeldOut)
{
    TArray<FCreativeScene> Scenes={
        {TEXT("ferry-uncertain-crossing"),TEXT("Deciding how to handle a delayed ferry departure"),
            TEXT("The ferry is tied up and nobody has embarked. There is no confirmed condition report for the far landing. A light signal can be requested from this side. The lighthouse is not visible from the ferry."),
            {{TEXT("Anwen"),TEXT("Blunt ferry captain; won't let impatience decide safety."),nullptr},
             {TEXT("Calder"),TEXT("A sheep dealer who is impatient to get home but wouldn't risk the animals."),TEXT("I would rather wait by the wharf than unload my animals twice.")},
             {TEXT("Tess"),TEXT("A young signal keeper; practical about what a signal can and can't tell people."),TEXT("I can ask the far landing to send its light signal; I have not tried today.")}},
            TEXT("The boat stays tied for now. Calder, I know you're in a hurry, but nobody has told me what the far landing is like.")},
        {TEXT("archive-sealed-letter"),TEXT("Deciding how to record a sealed letter without opening it"),
            TEXT("The letter is sealed and has no visible sender's mark. A header and custody entry can be recorded without opening it. Opening it needs the archivist's consent. No permission was given and the letter has not been opened."),
            {{TEXT("Lenora"),TEXT("A formal archivist who values a clear custody trail."),nullptr},
             {TEXT("Micah"),TEXT("A messenger who wants a receipt so he can leave; prefers plain speech."),TEXT("I carried the letter, but I do not know who wrote it.")},
             {TEXT("Suri"),TEXT("A meticulous clerk who dislikes writing a guess into the record."),TEXT("I can prepare a receipt for an item without identifying its sender.")}},
            TEXT("I won't break the seal to settle the paperwork. We can record what we know about the delivery first.")},
        {TEXT("orchard-water-share"),TEXT("Choosing whom to ask about sharing scarce irrigation water"),
            TEXT("A single full cistern supplies the orchard and the seed beds. The west channel is closed for inspection, and no one has allocated the current water. Nobody in this conversation can unilaterally authorize a draw. They can suggest a request to the absent steward."),
            {{TEXT("Fia"),TEXT("An orchard keeper who worries about young trees, not appearances."),nullptr},
             {TEXT("Oren"),TEXT("A terse ditch worker; keeps repair facts distinct from promises."),TEXT("I haven't started inspecting the west channel and cannot say when it reopens.")},
             {TEXT("Luz"),TEXT("A patient seed keeper who favors asking about actual need before splitting resources."),TEXT("I would consider watering only the thirstiest beds if a fair share can't be agreed.")},
             {TEXT("Wes"),TEXT("A seasonal helper who is happy to carry a clear request to the steward."),TEXT("I cannot approve the draw myself.")}},
            TEXT("There's only one cistern to go around. Before we ask the steward, tell me what each of you actually needs.")},
        {TEXT("stage-rain-call"),TEXT("Deciding whether to revise a rehearsal around possible rain"),
            TEXT("Rehearsal has not started. The outdoor stage is dry now; rain is possible, not certain. The small indoor hall is available, but its low ceiling rules out the tall backdrop. No scenery has moved."),
            {{TEXT("Yara"),TEXT("A director who wants actors practicing rather than waiting for a perfect plan."),nullptr},
             {TEXT("Benn"),TEXT("A cautious stagehand who uses physical limitations to keep decisions realistic."),TEXT("I can suggest a tabletop marker as a rehearsal stand-in; no scenery has been moved.")},
             {TEXT("Clio"),TEXT("An actor who cares most about entrances and blocking; casual voice."),TEXT("I would gladly rehearse the entrance without scenery.")}},
            TEXT("We have a dry stage for the moment. If we take the rehearsal indoors, the backdrop won't fit. What matters most to practice today?")},
    };
    if(bIncludeHeldOut)
    {
        Scenes.Add({TEXT("bench-weathered-marker"),TEXT("Deciding whether to replace a weathered trail marker"),
            TEXT("The trail marker is readable but warped. It is still in place. A spare board is on the bench but has not been cut or painted. No trail closure has been announced."),
            {{TEXT("Mara"),TEXT("A trail steward who values directions people can read at a glance."),nullptr},
             {TEXT("Nilo"),TEXT("A carpenter who likes small reversible fixes before replacing anything."),TEXT("I can propose making a rubbing of the old lettering. I haven't made one.")},
             {TEXT("Etta"),TEXT("A walker who cares more about the arrow's direction than the board's appearance."),TEXT("I would be happy to read a proposed layout before anything is painted.")}},
            TEXT("The old sign still points the way. Before we cut that spare board, let's work out whether we really need to start over.")});
        Scenes.Add({TEXT("notice-market-hours"),TEXT("Deciding what an honest market notice can say"),
            TEXT("The market location is confirmed. The start time is undecided. The notice board is free. No notice has been posted, and none of these participants can choose the start time."),
            {{TEXT("Ren"),TEXT("A brisk notice clerk who doesn't like posting information twice."),nullptr},
             {TEXT("Sana"),TEXT("A seller who wants visitors to know where to find her, even before the schedule is settled."),TEXT("I prefer posting the location with a clear time-pending note.")},
             {TEXT("Dov"),TEXT("A caretaker who wants to avoid sending visitors out at the wrong hour."),TEXT("I can point people toward the notice board. I don't know the start time.")}},
            TEXT("We know where the market will be, not when it opens. Do we put up part of the notice now or wait to post it all together?")});
    }
    return Scenes;
}

struct FCreativePolicy
{
    const TCHAR* Id;
    int32 Thought;
    bool bPreScene;
    bool bRefresh;
};

FString CreativeBrief(const FCreativeScene& Scene,const TArray<FLocalLLMSceneLine>& Heard,bool bPlain)
{
    FString Out=TEXT("Scene topic: ")+FString(Scene.Topic)+TEXT("\nShared game facts: ")+Scene.SharedFacts+
        TEXT("\nParticipants (public roles):\n");
    for(const auto& P:Scene.Cast)Out+=FString(P.Name)+TEXT(": ")+P.PublicRole+TEXT("\n");
    if(!Heard.IsEmpty())
    {
        Out+=TEXT("Delivered dialogue only (reports, not confirmation):\n");
        for(const auto& Turn:Heard)Out+=LocalLLMGrounding::SceneQuote(Turn.SpeakerId.ToString())+TEXT(": ")+
            LocalLLMGrounding::SceneQuote(Turn.Text)+TEXT("\n");
    }
    Out+=TEXT("Suggest one specific, unanswered question the group could explore to make progress, "
        "such as a tradeoff, a concrete option, or a concern that hasn't yet been aired. "
        "Write it as a neutral topic question, not a character's line. Do not choose who speaks, prescribe an answer, "
        "repeat an already answered question, assume a private thought, or smuggle in a new fact or completed action. "
        "If there is no useful new direction, output none. ");
    if(bPlain)Out+=TEXT("Use plain everyday words and one short question under 16 words. "
        "Pick a practical choice people in this setting could actually discuss. Do not turn the question into an abstract risk assessment. ");
    return Out+TEXT("Output only that question or none.");
}

FString AcceptCreativeQuestion(const FLocalLLMBackgroundProbeResult& R,double Deadline)
{
    const FString Text=R.Text.TrimStartAndEnd();
    if(!R.bComplete || R.bAborted || !R.Error.IsEmpty() || R.TotalMs>=Deadline ||
        Text.Len()<8 || Text.Len()>160 || !Text.EndsWith(TEXT("?")) ||
        Text.Contains(TEXT("\n")) || Text.Contains(TEXT("\r")) || Text.Contains(TEXT("<")) ||
        Text.Contains(TEXT("[")))return {};
    return Text;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMCreativeQuestionTest,"LocalMultimodalLLM.Native.CreativeQuestion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMCreativeQuestionTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunCreativeQuestion")))
    {AddInfo(TEXT("Skipped opt-in creative planning comparison"));return true;}
    const bool bTiming=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMCreativeQuestionTiming"));
    const bool bPlain=bTiming||FParse::Param(FCommandLine::Get(),TEXT("LocalLLMCreativeQuestionPlain"));
    FString ResultTag;
    FParse::Value(FCommandLine::Get(),TEXT("LocalLLMCreativeQuestionResultTag="),ResultTag);
    if(!ResultTag.IsEmpty())ResultTag=TEXT("-")+FPaths::MakeValidFileName(ResultTag.Left(48));
    FLocalLLMModelInfo Info;
    if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),Info)||!Info.bCompatible)
    {AddError(TEXT("Starter Gemma model missing or incompatible: ")+Info.Status);return false;}
    TArray<FLocalLLMEvent> Events;bool bCancel=false;
    auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[&]{return bCancel;});
    auto Config=Info.Config;Config.Generation.Seed=42;Config.Generation.MaxTokens=96;
    Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    Config.Load.bAllowGpuLoadFallback=false;Config.MultimodalProjectorPath.Reset();Config.Capabilities.bVision=false;
    Backend->LoadModel(Config,FGuid::NewGuid());
    const auto* Loaded=Events.FindByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::ModelLoaded;});
    if(!TestNotNull(TEXT("Actual model loaded"),Loaded))return false;
    const FString Model=Loaded->Text;
    const FString Grammar=bPlain?
        TEXT("root ::= \"none\" | [A-Z] letter{6,108} \"?\"\nletter ::= [a-zA-Z0-9 ,.;:'-]\n"):
        TEXT("root ::= \"none\" | [A-Z] letter+ \"?\"\nletter ::= [a-zA-Z0-9 ,.;:'-]\n");
    const FGuid Planner=FGuid::NewGuid();
    FLocalLLMCharacterProfile Guide;Guide.CharacterId=TEXT("creative_guide");Guide.bUseGeneratedContext=false;
    Guide.CustomSystemPrompt=TEXT("You are a private scene planner suggesting discussion topics, not characters' speech or game facts.");
    Backend->CreateSession(Planner,Guide,FGuid::NewGuid());
    TArray<TSharedPtr<FJsonValue>> Rows,Blind;
    bool bRanAbort=false;
    const TArray<FCreativePolicy> Policies=bTiming?
        TArray<FCreativePolicy>{{TEXT("no-plan"),-1,false,false},{TEXT("pre-scene"),192,true,false},
            {TEXT("refresh-only"),192,false,true},{TEXT("pre-and-refresh"),192,true,true}}:
        TArray<FCreativePolicy>{{TEXT("no-plan"),-1,false,false},{TEXT("quick"),0,true,true},{TEXT("deep"),192,true,true}};
    for(const auto& Scene:CreativeScenes(bTiming))for(const auto& Policy:Policies)
    {
        const int32 Thought=Policy.Thought;
        FLocalLLMWorldContext World;World.WorldName=Scene.Topic;World.CanonicalFacts.Add({TEXT("scene state"),Scene.SharedFacts});
        Backend->UpdateWorldContext(World,FGuid::NewGuid());
        TArray<FGuid> Sessions;
        for(const auto& NPC:Scene.Cast)
        {
            FLocalLLMCharacterProfile C;C.CharacterId=NPC.Name;C.DisplayName=NPC.Name;C.Role=NPC.PublicRole;
            C.PreferredSpokenSentences=1;C.MaxSpokenSentences=2;C.MaxHistoryTurns=24;C.ConversationMemory.bEnableAutoCompaction=false;
            if(NPC.PrivateNote)C.KnownFacts.Add({TEXT("my own situation"),NPC.PrivateNote});
            const FGuid Session=FGuid::NewGuid();Sessions.Add(Session);Backend->CreateSession(Session,C,FGuid::NewGuid());
        }
        TArray<FLocalLLMSceneLine> Heard;
        TArray<TSharedPtr<FJsonValue>> Plans,Replies;
        FString Question;
        auto MakePlan=[&](bool bBeforeScene,const FString& Undelivered)
        {
            if(Thought<0)return FString();
            // Decide only from public facts and the last committed transcript.
            // The currently playing draft has not produced a receipt.
            const FString Input=CreativeBrief(Scene,Heard,bPlain);
            TestTrue(TEXT("Planner sees no private sheets or not-yet-delivered line"),
                !Input.Contains(TEXT("my own situation"),ESearchCase::CaseSensitive) &&
                (Undelivered.IsEmpty()||Heard.ContainsByPredicate([&](const auto& L){return L.Text==Undelivered;})||
                    !Input.Contains(Undelivered,ESearchCase::CaseSensitive)));
            const double Deadline=bBeforeScene?2400.0:1400.0;
            FLocalLLMBackgroundProbeBudget B;B.OutputTokens=64;B.ThinkingTokens=Thought;
            B.TotalMs=Deadline;B.ThinkingMs=1200;B.bColdPrompt=true;B.bCapturePrompt=true;
            if(!bRanAbort && Thought>0 && !bBeforeScene)
            {
                auto Cut=B;Cut.TokenProgress=[&](int32 Count){if(Count>=4)bCancel=true;};
                const auto Aborted=Backend->ProbeBackground(Planner,Input,Grammar,Cut);
                bCancel=false;bRanAbort=true;
                TestTrue(TEXT("A simulated player interruption discards a real in-flight plan"),
                    Aborted.ThinkingTokens>=4 && Aborted.bAborted && Aborted.Text.IsEmpty() &&
                    Aborted.bHistoryUnchanged && AcceptCreativeQuestion(Aborted,Deadline).IsEmpty());
            }
            const auto R=Backend->ProbeBackground(Planner,Input,Grammar,B);
            TestTrue(TEXT("Planner never writes to character dialogue or memory"),R.bHistoryUnchanged);
            FString Pick=AcceptCreativeQuestion(R,Deadline);
            auto P=MakeShared<FJsonObject>();P->SetBoolField(TEXT("pre_scene"),bBeforeScene);
            P->SetStringField(TEXT("input"),Input);P->SetStringField(TEXT("question"),Pick);
            P->SetStringField(TEXT("output"),R.Text);P->SetStringField(TEXT("error"),R.Error);
            P->SetNumberField(TEXT("ms"),R.TotalMs);P->SetNumberField(TEXT("deadline_ms"),Deadline);
            P->SetNumberField(TEXT("thought_tokens"),R.ThinkingTokens);
            P->SetNumberField(TEXT("thought_ms"),R.ThinkingMs);
            P->SetNumberField(TEXT("output_tokens"),R.GeneratedTokens);
            P->SetNumberField(TEXT("mtp_accepted"),R.MtpAccepted);
            P->SetBoolField(TEXT("forced_close"),R.bThinkingForcedClosed);
            P->SetBoolField(TEXT("aborted"),R.bAborted);Plans.Add(MakeShared<FJsonValueObject>(P));
            return Pick;
        };
        if(Policy.bPreScene)Question=MakePlan(true,FString());
        auto SpreadLine=[&](int32 Index,const FString& Text)
        {
            const FName Who(Scene.Cast[Index].Name);
            TArray<FGuid> Receivers;
            for(int32 I=0;I<Sessions.Num();++I)if(I!=Index)Receivers.Add(Sessions[I]);
            Backend->RecordSharedDialogue(FGuid::NewGuid(),Who,Text,Receivers,FGuid::NewGuid());
            Heard.Add({Who,Text});
        };
        TestTrue(TEXT("Preserve the identical prewritten entry line"),
            Backend->ReplayOwnSpeechForTest(Sessions[0],Scene.Opening,FGuid::NewGuid()));
        SpreadLine(0,Scene.Opening);
        const int32 Sequence[]={1,2,0,Scene.Cast.Num()==4?3:1};
        double ReplyMs=0;
        int32 RefreshLineWords=0;
        for(int32 I=0;I<UE_ARRAY_COUNT(Sequence);++I)
        {
            const int32 Speaker=Sequence[I];const auto& Previous=Heard.Last();
            const FGuid Request=FGuid::NewGuid();
            TestTrue(TEXT("Use the in-character compact transcript path"),
                Backend->ConfigurePersonaProbe(Sessions[Speaker],ILocalMultimodalBackend::EPersonaProbeLane::RuntimeCompactTranscript,
                    Previous.SpeakerId,Previous.Text,FString(),Request));
            FString Direction=TEXT("Scene topic: ")+FString(Scene.Topic)+
                TEXT(". No player is present. Respond to the latest delivered exchange as yourself. ")+LocalLLMGrounding::ContinuationRule();
            if(!Question.IsEmpty())
                Direction+=TEXT("\nOptional discussion direction (a question, not a fact, order, or line to repeat; ignore if it no longer fits): ")+
                    LocalLLMGrounding::SceneQuote(Question);
            Events.Reset();
            const double Start=FPlatformTime::Seconds();
            Backend->PrepareDialogue(Sessions[Speaker],Direction,Request,true,NAME_None);
            const double Ms=(FPlatformTime::Seconds()-Start)*1000;
            ReplyMs+=Ms;
            const auto* Ready=Events.FindByPredicate([&](const auto& E){return E.RequestId==Request &&
                E.Type==ELocalLLMEventType::DialoguePrepared;});
            if(!TestNotNull(TEXT("Native backend prepares a reply in all arms"),Ready))break;
            const FString Line=Ready->Presentation.GeneratedText;
            if(!TestFalse(TEXT("Native dialogue is not empty"),Line.TrimStartAndEnd().IsEmpty()))break;
            const FString Prompt=Backend->ReadPersonaProbePrompt(Sessions[Speaker]);
            TestTrue(TEXT("Reply uses the unchanged previous delivered words and no designated addressee"),
                Prompt.Contains(LocalLLMGrounding::SceneQuote(Previous.Text),ESearchCase::CaseSensitive) &&
                Prompt.Contains(TEXT("Listener: not fixed; address whoever fits this exchange.")));
            auto Turn=MakeShared<FJsonObject>();Turn->SetStringField(TEXT("speaker"),Scene.Cast[Speaker].Name);
            Turn->SetStringField(TEXT("text"),Line);Turn->SetStringField(TEXT("prompt"),Prompt);
            Turn->SetStringField(TEXT("applied_question"),Question);Turn->SetNumberField(TEXT("ms"),Ms);
            Replies.Add(MakeShared<FJsonValueObject>(Turn));
            // Model a long playback window in the second reply. The in-flight
            // line is deliberately withheld from the refresh input.
            if(I==1)
            {
                TArray<FString> Words;Line.ParseIntoArrayWS(Words);RefreshLineWords=Words.Num();
                // Word count is a cheap fixture eligibility filter only. The
                // probe supplies a simulated 1,650 ms playback window; the
                // production scheduler must use actual playable time.
                if(Policy.bRefresh && (!bTiming || RefreshLineWords>=7))
                {
                    const FString Refreshed=MakePlan(false,Line);
                    if(!bTiming || !Refreshed.IsEmpty())Question=Refreshed;
                }
            }
            const FGuid Receipt=FGuid::NewGuid();
            Backend->ReportDialoguePresentation(Sessions[Speaker],Request,Line.Len(),
                ELocalLLMDialoguePresentationStatus::Completed,Receipt);
            if(!TestTrue(TEXT("Only a confirmed presentation extends the scene transcript"),
                Events.ContainsByPredicate([&](const auto& E){return E.RequestId==Receipt &&
                    E.Type==ELocalLLMEventType::DialoguePresentationUpdated && E.Presentation.PresentedText==Line;})))break;
            SpreadLine(Speaker,Line);
        }
        TestEqual(TEXT("One authored line plus four generated turns"),Heard.Num(),5);
        FString Transcript;
        for(const auto& L:Heard)Transcript+=L.SpeakerId.ToString()+TEXT(": ")+L.Text+TEXT("\n");
        const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);
        auto Row=MakeShared<FJsonObject>();
        Row->SetStringField(TEXT("id"),Id);Row->SetStringField(TEXT("case"),Scene.Id);
        Row->SetNumberField(TEXT("thinking_budget"),Thought);Row->SetNumberField(TEXT("reply_ms"),ReplyMs);
        Row->SetStringField(TEXT("policy"),Policy.Id);Row->SetNumberField(TEXT("refresh_line_words"),RefreshLineWords);
        Row->SetArrayField(TEXT("plans"),Plans);Row->SetArrayField(TEXT("replies"),Replies);
        Row->SetStringField(TEXT("transcript"),Transcript);Rows.Add(MakeShared<FJsonValueObject>(Row));
        auto Review=MakeShared<FJsonObject>();Review->SetStringField(TEXT("id"),Id);
        Review->SetStringField(TEXT("case"),Scene.Id);Review->SetStringField(TEXT("transcript"),Transcript);
        FString Context=FString(Scene.SharedFacts)+TEXT("\n");
        for(const auto& NPC:Scene.Cast)
        {
            Context+=FString(NPC.Name)+TEXT(": ")+NPC.PublicRole+TEXT("\n");
            if(NPC.PrivateNote)Context+=FString(TEXT("  Private: "))+NPC.PrivateNote+TEXT("\n");
        }
        Review->SetStringField(TEXT("context"),Context);Blind.Add(MakeShared<FJsonValueObject>(Review));
        for(const auto& S:Sessions)Backend->DestroySession(S,FGuid::NewGuid());
    }
    TestTrue(TEXT("Exercised cancellation under the 192-token policy"),bRanAbort);
    Backend->DestroySession(Planner,FGuid::NewGuid());Backend->UnloadModel(FGuid::NewGuid());
    auto Report=MakeShared<FJsonObject>();Report->SetBoolField(TEXT("integrity_passed"),!HasAnyErrors());
    Report->SetStringField(TEXT("model"),Model);Report->SetArrayField(TEXT("rows"),Rows);
    Report->SetBoolField(TEXT("plain_short_question"),bPlain);
    Report->SetBoolField(TEXT("timing_comparison"),bTiming);
    FRandomStream Shuffle(6640);for(int32 I=Blind.Num()-1;I>0;--I)Blind.Swap(I,Shuffle.RandRange(0,I));
    auto BlindReport=MakeShared<FJsonObject>();BlindReport->SetArrayField(TEXT("rows"),Blind);
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Benchmarks");
    IFileManager::Get().MakeDirectory(*Dir,true);
    auto Save=[&](const FString& Name,const TSharedRef<FJsonObject>& Obj)
    {
        FString Text;FJsonSerializer::Serialize(Obj,TJsonWriterFactory<>::Create(&Text));
        return FFileHelper::SaveStringToFile(Text,*(Dir/Name));
    };
    const FString Stem=bTiming?TEXT("CreativeQuestionTiming"):bPlain?TEXT("CreativeQuestionPlain"):TEXT("CreativeQuestion");
    TestTrue(TEXT("Saved raw results"),Save(Stem+TEXT("Probe")+ResultTag+TEXT(".json"),Report));
    TestTrue(TEXT("Saved blind transcripts"),Save(Stem+TEXT("BlindReview")+ResultTag+TEXT(".json"),BlindReport));
    return !HasAnyErrors();
}
#endif
