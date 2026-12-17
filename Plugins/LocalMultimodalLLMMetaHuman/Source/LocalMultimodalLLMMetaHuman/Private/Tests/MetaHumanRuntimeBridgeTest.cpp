// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/WorldSettings.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "MetaHumanPocketAudioBridgeComponent.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FMetaHumanRuntimeBridgeTest, "LocalMultimodalLLM.MetaHuman.RuntimeBridge",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMetaHumanRuntimeBridgeTest::RunTest(const FString&)
{
    using FBridge = UMetaHumanPocketAudioBridgeComponent;
    TestTrue(TEXT("Bridge can be a Blueprint parent"), FBridge::StaticClass()->GetBoolMetaData(TEXT("IsBlueprintBase")));
    const auto* Defaults = GetDefault<FBridge>();
    TestTrue(TEXT("Existing demo idle default is unchanged"), Defaults->bConfigureBundledBodyIdle);
    TestTrue(TEXT("Existing demo TTS override default is unchanged"), Defaults->bApplyTextToSpeechConfig);

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Runtime bridge test world"), World)) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    World->InitializeActorsForPlay(FURL());
    World->GetWorldSettings()->NotifyBeginPlay();
    AActor* Owner = World->SpawnActor<AActor>();
    if (!TestNotNull(TEXT("Runtime owner"), Owner)) return false;
    TestTrue(TEXT("Runtime owner has already begun play"), Owner->HasActorBegunPlay());

    auto* Speech = NewObject<ULocalLLMTextToSpeechComponent>(Owner);
    Speech->Config.VoiceId = TEXT("project-authored-voice");
    Owner->AddInstanceComponent(Speech);
    Speech->RegisterComponent();
    const FName Subject = TEXT("LLM_RuntimeBridgeTest");
    const FName Character = TEXT("RuntimeCharacter");
    TestNull(TEXT("An empty subject is rejected"), FBridge::AddRuntimeMetaHumanBridge(Owner, NAME_None, Character));

    auto* Bridge = FBridge::AddRuntimeMetaHumanBridge(Owner, Subject, Character);
    if (!TestNotNull(TEXT("Bridge attaches to a runtime owner"), Bridge)) return false;
    TestTrue(TEXT("Bridge begins play during registration"), Bridge->HasBegunPlay());
    TestEqual(TEXT("Live Link subject was assigned"), Bridge->LiveLinkSubjectName, Subject);
    TestEqual(TEXT("Character ID was assigned"), Bridge->CharacterId, Character);
    TestTrue(TEXT("Runtime bridge initializes Live Link"), Bridge->IsBridgeReady());
    TestEqual(TEXT("Runtime bridge binds the existing TTS component"), Bridge->TextToSpeechComponent.Get(), Speech);
    TestEqual(TEXT("Runtime bridge leaves the existing voice alone"), Speech->Config.VoiceId, FString(TEXT("project-authored-voice")));
    TestFalse(TEXT("Runtime bridge leaves body animation alone"), Bridge->bConfigureBundledBodyIdle);
    TestNull(TEXT("A second bridge on the same actor is rejected"), FBridge::AddRuntimeMetaHumanBridge(Owner, Subject, Character));
    return !HasAnyErrors();
}

#endif
