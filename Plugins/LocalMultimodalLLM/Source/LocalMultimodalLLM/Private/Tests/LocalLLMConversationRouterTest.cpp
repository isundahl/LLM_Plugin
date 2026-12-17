// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "LocalLLMCharacterComponent.h"
#include "LocalLLMConversationRouterComponent.h"
#include "LocalLLMSettings.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FLocalLLMConversationRouterSurfaceTest,
    "LocalMultimodalLLM.Conversation.RouterBlueprintSurface",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMConversationRouterSurfaceTest::RunTest(const FString&)
{
    const UClass* RouterClass = ULocalLLMConversationRouterComponent::StaticClass();
    const UClass* CharacterClass = ULocalLLMCharacterComponent::StaticClass();

    TestNotNull(TEXT("Router exposes automatic push-to-talk start"),
        RouterClass->FindFunctionByName(TEXT("BeginRoutedPushToTalk")));
    TestNotNull(TEXT("Router exposes automatic push-to-talk finish"),
        RouterClass->FindFunctionByName(TEXT("EndRoutedPushToTalk")));
    TestNotNull(TEXT("Router can create an embodied participant and session"),
        RouterClass->FindFunctionByName(TEXT("CreateDialogueParticipant")));
    TestNotNull(TEXT("Router exposes optional recipient preview"),
        RouterClass->FindFunctionByName(TEXT("FindBestRecipientFromView")));
    TestNotNull(TEXT("Character exposes its automatic speech component"),
        CharacterClass->FindFunctionByName(TEXT("GetCharacterSpeechComponent")));

    const ULocalLLMConversationRouterComponent* RouterDefaults =
        GetDefault<ULocalLLMConversationRouterComponent>();
    const ULocalLLMCharacterComponent* CharacterDefaults =
        GetDefault<ULocalLLMCharacterComponent>();
    TestTrue(TEXT("Default router loads the configured model"),
        RouterDefaults->bLoadDefaultModelOnBeginPlay);
    TestTrue(TEXT("Default router discovers placed characters"),
        RouterDefaults->bAutoDiscoverCharacters);
    TestTrue(TEXT("Default router queues generated speech"),
        RouterDefaults->bAutoQueueGeneratedSpeech);
    TestTrue(TEXT("Placed characters auto-register"), CharacterDefaults->bAutoRegister);
    TestTrue(TEXT("Placed characters auto-speak validated dialogue"),
        CharacterDefaults->bAutoSpeakGeneratedDialogue);
    TestEqual(TEXT("Normal logging is the non-disruptive default"),
        GetDefault<ULocalLLMSettings>()->LogDetail, ELocalLLMLogDetail::Normal);

    const FMulticastDelegateProperty* TextDelegate =
        FindFProperty<FMulticastDelegateProperty>(RouterClass, TEXT("OnCharacterText"));
    TestTrue(TEXT("Subtitle event remains optional and focused"),
        TextDelegate && TextDelegate->SignatureFunction &&
        TextDelegate->SignatureFunction->NumParms == 4);
    TestNotNull(TEXT("Router exposes recipient selection event"),
        FindFProperty<FMulticastDelegateProperty>(RouterClass, TEXT("OnPrimaryRecipientSelected")));
    return !HasAnyErrors();
}

#endif
