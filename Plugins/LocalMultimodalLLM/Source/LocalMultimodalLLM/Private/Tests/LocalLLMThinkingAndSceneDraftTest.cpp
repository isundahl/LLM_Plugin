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
struct FDraftScene
{
    const TCHAR* Id;
    TArray<FString> Cast;
    const TCHAR* Brief;
};

TArray<FDraftScene> DraftScenes()
{
    return {
        {TEXT("frontier-station"),{TEXT("Ada"),TEXT("Taro"),TEXT("Nell")},TEXT(
            "Entry: Ada and Taro are at a frontier mail counter. Nell walks in upset about her missing brass compass.\n"
            "Ada is a blunt mail clerk. She wrote a missing-item notice but has not pinned it up. She handles mail and has no authority to search luggage.\n"
            "Taro is a wary visitor stranded from 2026, not a station worker. Taro saw an unmarked case by the steps; he did not see its contents. He is looking for his lost device, not the compass.\n"
            "Nell is a practical coach driver. She owns the compass and last used it on the far side of the bridge. She guesses that the case might be hers but has no evidence.\n"
            "World: no compass or device has been recovered. There are two separate missing objects. Nobody has opened the case.\n"
            "Tension: Nell is in a hurry, but Ada wants to avoid sending people after the wrong object. End on a plausible, as yet unperformed next step.")},
        {TEXT("rail-shift"),{TEXT("Nessa"),TEXT("Bram"),TEXT("Jo"),TEXT("Maren")},TEXT(
            "Entry: Nessa is organizing a shift handoff. Bram and Jo arrive from different directions. Maren joins after the exchange has started and voices an uneasy theory.\n"
            "Nessa is a crisp inspector; she was in the office and cannot certify what happened. Bram, an understated maintenance worker, personally saw the south platform lamp go out.\n"
            "Jo, a hurried station attendant, only heard 'north signal failed' over the radio; she saw neither event. Maren, an anxious porter, guesses the west gate tripped but was not there.\n"
            "World: north and west statuses are unverified. Nobody has repaired anything. Nessa's goal is to hand off clearly what is known and what to check; the crew is not present.")},
        {TEXT("green-ribbons"),{TEXT("Inez"),TEXT("Rook"),TEXT("Sella"),TEXT("Mira")},TEXT(
            "Entry: Inez wants to move waiting passengers down to the quay. Rook and Sella arrive with different green-ribbon stories. Mira wonders aloud if they concern the same boat.\n"
            "Inez is an impatient pilot, responsible for passengers only. Rook, a dry dispatch clerk, tied a green ribbon to the passenger list and still has that list in his pocket.\n"
            "Sella, a direct cargo tender, saw a different green ribbon tied to a crate at the far quay; she has not seen the passenger list. Mira, an easygoing tide watcher, only guesses the crate might go on the same boat.\n"
            "World: crate destination and contents are unknown; the two ribbons are on separate objects. No passenger has boarded. Keep the distinction when resolving what to do next.")},
        {TEXT("forge-correction"),{TEXT("Hesta"),TEXT("Corin"),TEXT("Brill")},TEXT(
            "Entry: Hesta is about to pass along a rumor that Corin lost a pan. Corin and Brill can stop it by comparing what they checked.\n"
            "Hesta is the foreman, skeptical and short-spoken. Hesta did not witness either inspection. Corin is embarrassed: he earlier thought the door pan was his, but checked and found his own pan in his locker.\n"
            "Brill is laconic. Brill owns the dented door pan and knows the dent under the handle. Neither saw anyone move either pan.\n"
            "World: no pan is missing, and who moved the door pan, if anyone, is unknown. Close when they know what correction to pass along, without claiming it has already been sent.")},
    };
}

FString WriterInput(const FDraftScene& Scene)
{
    return FString(TEXT("Write a short scene with this entry and cast. Write 6 to 8 turns, one line per turn in the format Name: spoken words. "
         "Use everyone, but let who speaks next follow naturally. Start at the entry event and let a question, disagreement, or discovery advance the scene. "
         "Let each person speak from what they know at that point. Keep entry facts and ownership intact: "
         "a character may relay another's report after they hear it, but not claim that source's observation. "
         "Keep guesses unconfirmed, and do not make an intended action a completed one. "
         "You can invent phrasing, attitudes and plausible questions, not consequential events, possessions, or new canon. "
         "End on a natural resolution or next step. Output only the labeled dialogue, with no narration.\nCast: "))+
         FString::Join(Scene.Cast,TEXT(", "))+TEXT("\n\n")+Scene.Brief;
}

FString BriefInput(const FDraftScene& Scene)
{
    return FString(TEXT("Prepare a private briefing for each character to use before improvising this scene. "
        "Use one line per cast member in the format Name: point; point. Write compact notes, not dialogue. "
        "Write what that person already knows at entry and one conversational aim or unresolved question. "
        "A character cannot have heard the reports other people will deliver later. Keep owners, direct observations, "
        "relays and guesses distinct. Do not add a fact, action result, plot twist or scripted reply. "
        "If a person has only questions, give questions rather than answering them on their behalf.\nCast: "))+
        FString::Join(Scene.Cast,TEXT(", "))+TEXT("\n\n")+Scene.Brief;
}

TSharedPtr<FJsonObject> ResultRow(const TCHAR* Kind,const FString& Id,const FString& Input,
    const FLocalLLMBackgroundProbeBudget& Budget,const FLocalLLMBackgroundProbeResult& R)
{
    auto Row=MakeShared<FJsonObject>();
    Row->SetStringField(TEXT("kind"),Kind);Row->SetStringField(TEXT("case"),Id);
    Row->SetStringField(TEXT("input"),Input);Row->SetStringField(TEXT("prompt"),R.RenderedPrompt);
    Row->SetStringField(TEXT("answer"),R.Text.TrimStartAndEnd());
    Row->SetStringField(TEXT("error"),R.Error);Row->SetBoolField(TEXT("complete"),R.bComplete);
    Row->SetBoolField(TEXT("history_unchanged"),R.bHistoryUnchanged);
    Row->SetNumberField(TEXT("budget"),Budget.ThinkingTokens);Row->SetNumberField(TEXT("thought_tokens"),R.ThinkingTokens);
    Row->SetBoolField(TEXT("forced_close"),R.bThinkingForcedClosed);
    Row->SetNumberField(TEXT("thought_ms"),R.ThinkingMs);Row->SetNumberField(TEXT("total_ms"),R.TotalMs);
    Row->SetNumberField(TEXT("output_tokens"),R.GeneratedTokens);
    Row->SetNumberField(TEXT("prompt_tokens"),R.PromptTokens);Row->SetNumberField(TEXT("reused_tokens"),R.ReusedTokens);
    Row->SetNumberField(TEXT("mtp_accepted"),R.MtpAccepted);
    return Row;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMThinkingAndSceneDraftTest,
    "LocalMultimodalLLM.Native.ThinkingAndSceneDraft",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMThinkingAndSceneDraftTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunThinkingAndSceneDraft")))
    {AddInfo(TEXT("Skipped opt-in thinking and whole-scene draft probe"));return true;}
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Benchmarks");
    FString PriorPath=Dir/TEXT("DialogueGroupReadingProbe-gemma-4-E2B-it-qat-UD-Q4_K_XL.json");
    FParse::Value(FCommandLine::Get(),TEXT("LocalLLMThinkingSource="),PriorPath);
    FString PriorJson;TSharedPtr<FJsonObject> Prior;
    if(!FFileHelper::LoadFileToString(PriorJson,*PriorPath) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(PriorJson),Prior) ||
        !Prior.IsValid() || !Prior->GetBoolField(TEXT("integrity_passed")))
    {AddError(TEXT("First run the verified DialogueGroupReadingProbe to produce exact synthetic reply prompts"));return false;}
    FLocalLLMModelInfo Info;
    if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),Info) || !Info.bCompatible)
    {AddError(TEXT("Gemma Starter config is missing or incompatible: ")+Info.Status);return false;}
    TArray<FLocalLLMEvent> Events;
    auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[]{return false;});
    auto Config=Info.Config;
    Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
    Config.Load.bAllowGpuLoadFallback=false;
    Config.MultimodalProjectorPath.Reset();Config.Capabilities.bVision=false;
    Backend->LoadModel(Config,FGuid::NewGuid());
    const auto* Loaded=Events.FindByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::ModelLoaded;});
    if(!TestNotNull(TEXT("Loaded the actual Gemma weights"),Loaded)) return false;
    const FString Model=Loaded->Text;
    const FGuid Session=FGuid::NewGuid();
    FLocalLLMCharacterProfile Blank;
    Blank.CharacterId=TEXT("scene_writer");Blank.bUseGeneratedContext=false;
    Blank.CustomSystemPrompt=TEXT("You are a scene writer preparing an unpublished draft. Preserve the supplied facts and each person's distinct voice and knowledge.");
    Backend->CreateSession(Session,Blank,FGuid::NewGuid());
    TArray<TSharedPtr<FJsonValue>> Rows,Blind;
    auto Record=[&](const TSharedPtr<FJsonObject>& Row,const FString& Review)
    {
        const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);
        Row->SetStringField(TEXT("review_id"),Id);
        Row->SetStringField(TEXT("review"),Review);
        auto R=MakeShared<FJsonObject>();
        for(const TCHAR* Key:{TEXT("case"),TEXT("kind"),TEXT("answer"),TEXT("review")})
            R->SetStringField(Key,Row->GetStringField(Key));
        R->SetStringField(TEXT("id"),Id);
        Blind.Add(MakeShared<FJsonValueObject>(R));Rows.Add(MakeShared<FJsonValueObject>(Row));
    };
    auto BudgetFor=[](int32 Thought,int32 Output)
    {
        FLocalLLMBackgroundProbeBudget B;
        B.ThinkingTokens=Thought;B.OutputTokens=Output;B.ThinkingMs=6000;B.TotalMs=24000;
        B.bUnconstrained=true;B.bUseMtp=true;B.bColdPrompt=true;B.bCapturePrompt=true;
        return B;
    };
    auto Verify=[&](const FString& Label,const FLocalLLMBackgroundProbeResult& R,int32 Budget)
    {
        TestTrue(Label+TEXT(": decoder preserved session history"),R.bHistoryUnchanged);
        TestTrue(Label+TEXT(": native decoder ran the requested thought mode"),
            R.PromptTokens>0 && R.ThinkingTokens<=Budget && ((Budget==0)==(R.ThinkingTokens==0)));
        if(!R.Error.IsEmpty()) AddWarning(Label+TEXT(": ")+R.Error);
    };
    int32 Fixtures=0;
    for(const auto& Value:Prior->GetArrayField(TEXT("rows")))
    {
        const auto Case=Value->AsObject();
        if(!Case->GetBoolField(TEXT("role_frame_verified")) || Case->GetNumberField(TEXT("seed"))!=42 ||
            Case->GetStringField(TEXT("role_mode"))!=TEXT("runtime-compact-transcript")) continue;
        ++Fixtures;
        const FString Id=Case->GetStringField(TEXT("case")),Prompt=Case->GetStringField(TEXT("rendered_prompt"));
        for(int32 Tokens:{0,64,128})
        {
            const auto B=BudgetFor(Tokens,128);
            const auto R=Backend->ProbeRenderedGemma(Session,Prompt,B);
            const FString Expected=Tokens?FString(TEXT("<|turn>system\n<|think|>\n"))+
                Prompt.Mid(FCString::Strlen(TEXT("<|turn>system\n"))):Prompt;
            TestEqual(Id+TEXT(": replay changes only the serialized thinking flag"),R.RenderedPrompt,Expected);
            Verify(Id,R,Tokens);
            Record(ResultRow(TEXT("npc-reply"),Id,Prompt,B,R),Case->GetStringField(TEXT("review")));
        }
    }
    TestEqual(TEXT("All eight matched NPC fixtures replayed"),Fixtures,8);
    for(const auto& Scene:DraftScenes()) for(int32 Tokens:{0,64,192})
    {
        const auto B=BudgetFor(Tokens,640);
        const FString Input=WriterInput(Scene);
        const auto R=Backend->ProbeBackground(Session,Input,FString(),B);
        Verify(Scene.Id,R,Tokens);
        auto Row=ResultRow(TEXT("whole-scene"),Scene.Id,Input,B,R);
        TSet<FString> Seen;TArray<FString> Lines;int32 ValidLines=0;
        R.Text.ParseIntoArrayLines(Lines,true);
        for(const FString& Line:Lines)
        {
            FString Who,Speech;
            if(Line.Split(TEXT(":"),&Who,&Speech) && Scene.Cast.Contains(Who.TrimStartAndEnd()) &&
                !Speech.TrimStartAndEnd().IsEmpty())
            {Seen.Add(Who.TrimStartAndEnd());++ValidLines;}
        }
        Row->SetNumberField(TEXT("lines"),Lines.Num());Row->SetNumberField(TEXT("valid_lines"),ValidLines);
        Row->SetNumberField(TEXT("cast_used"),Seen.Num());Row->SetNumberField(TEXT("cast_expected"),Scene.Cast.Num());
        Row->SetBoolField(TEXT("line_format_ok"),R.bComplete && Lines.Num()>=6 && Lines.Num()<=8 &&
            ValidLines==Lines.Num() && Seen.Num()==Scene.Cast.Num());
        Record(Row,Scene.Brief);
    }
    for(const auto& Scene:DraftScenes()) for(int32 Tokens:{0,128})
    {
        const auto B=BudgetFor(Tokens,384);
        const FString Input=BriefInput(Scene);
        const auto R=Backend->ProbeBackground(Session,Input,FString(),B);
        Verify(Scene.Id,R,Tokens);
        Record(ResultRow(TEXT("private-brief"),Scene.Id,Input,B,R),Scene.Brief);
    }
    Backend->DestroySession(Session,FGuid::NewGuid());Backend->UnloadModel(FGuid::NewGuid());
    auto Report=MakeShared<FJsonObject>();Report->SetArrayField(TEXT("rows"),Rows);
    Report->SetStringField(TEXT("model"),Model);Report->SetBoolField(TEXT("integrity_passed"),!HasAnyErrors());
    FRandomStream Shuffle(3718);
    for(int32 I=Blind.Num()-1;I>0;--I) Blind.Swap(I,Shuffle.RandRange(0,I));
    auto Review=MakeShared<FJsonObject>();Review->SetArrayField(TEXT("rows"),Blind);
    IFileManager::Get().MakeDirectory(*Dir,true);
    auto Save=[&](const FString& Name,const TSharedRef<FJsonObject>& Object)
    {
        FString Payload; FJsonSerializer::Serialize(Object,TJsonWriterFactory<>::Create(&Payload));
        return FFileHelper::SaveStringToFile(Payload,*(Dir/Name));
    };
    TestTrue(TEXT("Saved raw report"),Save(TEXT("ThinkingAndSceneDraftProbe.json"),Report));
    TestTrue(TEXT("Saved arm-blind review"),Save(TEXT("ThinkingAndSceneDraftBlindReview.json"),Review));
    return !HasAnyErrors();
}
#endif
