// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "LocalLLMCharacterDraft.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMCharacterDraftContract,"LocalMultimodalLLM.Editor.CharacterDraft.Contract",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMCharacterDraftContract::RunTest(const FString&)
{
    const FString Json=TEXT("{\"display_name\":\"Mara\",\"role\":\"Hired hand\",\"age\":\"Early 30s\",\"pronouns\":\"she/her\",\"backstory\":\"Rides to pay a debt.\",")
        TEXT("\"personality\":[\"Guarded\"],\"goals\":[\"Pay the debt\"],\"example_dialogue\":[\"I ride for my own reasons.\"]}");
    FLocalLLMCharacterDraft Draft,Invalid;
    if(!TestTrue(TEXT("Valid bounded JSON parses"),FLocalLLMCharacterDraftJob::Parse(Json,Draft)))return false;
    TestFalse(TEXT("Non-text field is not coerced"),FLocalLLMCharacterDraftJob::Parse(Json.Replace(TEXT("\"Mara\""),TEXT("5")),Invalid));
    TestFalse(TEXT("Model cannot return a voice or identity field"),FLocalLLMCharacterDraftJob::Parse(
        Json.LeftChop(1)+TEXT(",\"voice_id\":\"bad\"}"),Invalid));
    TestFalse(TEXT("Prompt markup does not land in an asset"),FLocalLLMCharacterDraftJob::Parse(
        Json.Replace(TEXT("Guarded"),TEXT("<|system|>")),Invalid));
    FLocalLLMCharacterProfile Target;
    Target.DisplayName=TEXT("Ellen");Target.Backstory=TEXT("Rides until the debt is paid.");
    Target.Pronouns=TEXT("they/them");
    Target.CharacterId=TEXT("StableActorId");Target.VoiceProfileId=TEXT("pocket-caro-davy");Target.MaxHistoryTurns=27;
    Target.KnownFacts.Add({TEXT("Debts"),TEXT("Owes exactly 7 dollars.")});
    Target.PersonalityTraits={TEXT("Forthright")};
    const FString Original=Target.Backstory;
    TestTrue(TEXT("Blank role and examples filled"),FLocalLLMCharacterDraftJob::Merge(Target,Draft,false,Original));
    TestEqual(TEXT("Existing display name preserved"),Target.DisplayName,FString(TEXT("Ellen")));
    TestEqual(TEXT("Existing bio preserved by default"),Target.Backstory,Original);
    TestEqual(TEXT("Blank age gets a proposal"),Target.Age,FString(TEXT("Early 30s")));
    TestEqual(TEXT("Authored pronouns preserved"),Target.Pronouns,FString(TEXT("they/them")));
    TestEqual(TEXT("Existing list preserved"),Target.PersonalityTraits[0],FString(TEXT("Forthright")));
    TestEqual(TEXT("Existing ID preserved"),Target.CharacterId,FName(TEXT("StableActorId")));
    TestEqual(TEXT("Voice preserved"),Target.VoiceProfileId,FString(TEXT("pocket-caro-davy")));
    TestEqual(TEXT("Gameplay settings preserved"),Target.MaxHistoryTurns,27);
    TestEqual(TEXT("Facts preserved"),Target.KnownFacts[0].Value,FString(TEXT("Owes exactly 7 dollars.")));
    TestEqual(TEXT("Example line landed"),Target.ExampleDialogue.Num(),1);
    FLocalLLMCharacterProfile Empty;
    TestTrue(TEXT("Fresh sheet receives a complete draft"),FLocalLLMCharacterDraftJob::Merge(Empty,Draft,false,TEXT("")));
    TestEqual(TEXT("Blank pronouns get a proposal"),Empty.Pronouns,FString(TEXT("she/her")));
    TestEqual(TEXT("Blank bio gets a proposal"),Empty.Backstory,Draft.Backstory);
    TestTrue(TEXT("Explicit polish can replace the same original bio"),FLocalLLMCharacterDraftJob::Merge(Target,Draft,true,Original));
    Target.Backstory.Reset();
    TestFalse(TEXT("Polish does not overwrite an independently cleared bio"),FLocalLLMCharacterDraftJob::Merge(Target,Draft,true,Original));
    return !HasAnyErrors();
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FWaitForLocalLLMCharacterDraft,FAutomationTestBase*,Test,
    TSharedPtr<FLocalLLMCharacterDraftJob>,Job);
bool FWaitForLocalLLMCharacterDraft::Update()
{
    if(!Job->IsReady())return false;
    const auto Draft=Job->Take();
    Test->AddInfo(FString::Printf(TEXT("Draft: %s | %s | %s | %s\n%s\n%s"),*Draft.DisplayName,*Draft.Role,*Draft.Age,*Draft.Pronouns,*Draft.Backstory,
        *FString::Join(Draft.ExampleDialogue,TEXT("\n"))));
    if(!Draft.Error.IsEmpty())Test->AddError(Draft.Error);
    else
    {
        Test->TestFalse(TEXT("Local draft has a bio"),Draft.Backstory.IsEmpty());
        Test->TestFalse(TEXT("Local draft proposes an age"),Draft.Age.IsEmpty());
        Test->TestFalse(TEXT("Local draft proposes pronouns"),Draft.Pronouns.IsEmpty());
        Test->TestTrue(TEXT("Local draft has at least two example lines"),Draft.ExampleDialogue.Num()>=2);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMCharacterDraftNative,"LocalMultimodalLLM.Editor.CharacterDraft.Native",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMCharacterDraftNative::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunCharacterDraft")))return true;
    FLocalLLMCharacterProfile Character;
    Character.Role=TEXT("Ranch hand");
    FLocalLLMWorldContext World;
    World.TimeDescription=TEXT("1854");
    World.SettingDescription=TEXT("A small ranch in the American West, before the railroad reached the area.");
    World.CanonicalFacts.Add({TEXT("Transport"),TEXT("People travel on horseback; there is no railway here.")});
    FString Error;
    auto Job=FLocalLLMCharacterDraftJob::Start(Character,TEXT("A dry-witted hired hand who hates owing favors. Short plain speech."),
        &World,false,Error);
    if(!Job){AddError(Error);return false;}
    TSharedPtr<FLocalLLMCharacterDraftJob> Shared(Job.Release());
    ADD_LATENT_AUTOMATION_COMMAND(FWaitForLocalLLMCharacterDraft(this,Shared));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMWorldDraftContract,"LocalMultimodalLLM.Editor.WorldDraft.Contract",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMWorldDraftContract::RunTest(const FString&)
{
    FLocalLLMWorldDraft Draft;
    const FString Json=TEXT("{\"name\":\"Cloudbreak\",\"setting\":\"An isolated mountain railway town.\",\"rules\":[\"Only steam power.\"]}");
    if(!TestTrue(TEXT("A bounded world draft parses"),FLocalLLMCharacterDraftJob::ParseWorld(Json,Draft)))return false;
    auto Invalid=Draft;
    TestFalse(TEXT("Additional fields cannot write canon or runtime state"),
        FLocalLLMCharacterDraftJob::ParseWorld(Json.LeftChop(1)+TEXT(",\"current_location\":\"Elsewhere\"}"),Invalid));
    FLocalLLMWorldContext World;
    World.WorldName=TEXT("Authored name");
    World.CurrentLocation=TEXT("Engine yard");World.CurrentSituation=TEXT("Night shift");
    World.TimeDescription=TEXT("05:00");World.Revision=21;
    World.CanonicalFacts.Add({TEXT("Authority"),TEXT("Two trains only.")});
    World.DynamicLore.AddDefaulted();
    TestTrue(TEXT("Draft fills empty setting and rules"),FLocalLLMCharacterDraftJob::MergeWorld(World,Draft));
    TestFalse(TEXT("Existing fields cannot be overwritten"),FLocalLLMCharacterDraftJob::MergeWorld(World,Draft));
    TestEqual(TEXT("Authored name preserved"),World.WorldName,FString(TEXT("Authored name")));
    TestEqual(TEXT("Canonical fact preserved"),World.CanonicalFacts[0].Value,FString(TEXT("Two trains only.")));
    TestEqual(TEXT("Live location preserved"),World.CurrentLocation,FString(TEXT("Engine yard")));
    TestEqual(TEXT("Live situation preserved"),World.CurrentSituation,FString(TEXT("Night shift")));
    TestEqual(TEXT("Live clock preserved"),World.TimeDescription,FString(TEXT("05:00")));
    TestEqual(TEXT("Dynamic lore preserved"),World.DynamicLore.Num(),1);
    TestEqual(TEXT("World revision preserved"),int32(World.Revision),21);
    return !HasAnyErrors();
}

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FWaitForLocalLLMWorldDraft,FAutomationTestBase*,Test,
    TSharedPtr<FLocalLLMCharacterDraftJob>,Job);
bool FWaitForLocalLLMWorldDraft::Update()
{
    if(!Job->IsReady())return false;
    const auto Draft=Job->TakeWorld();
    Test->AddInfo(FString::Printf(TEXT("World draft: %s\n%s\n%s"),*Draft.Name,*Draft.Setting,*FString::Join(Draft.Rules,TEXT("\n"))));
    if(!Draft.Error.IsEmpty()) Test->AddError(Draft.Error);
    else
    {
        Test->TestFalse(TEXT("Local model suggests a world name"),Draft.Name.IsEmpty());
        Test->TestFalse(TEXT("Local model suggests a setting"),Draft.Setting.IsEmpty());
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMWorldDraftNative,"LocalMultimodalLLM.Editor.WorldDraft.Native",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMWorldDraftNative::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunCharacterDraft")))return true;
    FLocalLLMWorldContext World;
    World.CanonicalFacts.Add({TEXT("Power"),TEXT("Steam is the town's only mechanical power.")});
    FString Error;
    auto Job=FLocalLLMCharacterDraftJob::StartWorld(World,
        TEXT("An isolated mountain railway town with steam engines, no wireless communications and a hard winter."),Error);
    if(!Job){AddError(Error);return false;}
    TSharedPtr<FLocalLLMCharacterDraftJob> Shared(Job.Release());
    ADD_LATENT_AUTOMATION_COMMAND(FWaitForLocalLLMWorldDraft(this,Shared));
    return true;
}
#endif
