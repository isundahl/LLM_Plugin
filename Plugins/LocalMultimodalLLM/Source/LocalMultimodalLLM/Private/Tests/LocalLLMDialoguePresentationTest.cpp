// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Backends/ILocalMultimodalBackend.h"
#include "Dialogue/LocalLLMPresentationLedger.h"
#include "HAL/PlatformProcess.h"
#include "Inference/InferenceWorker.h"
#include "Models/LocalLLMModelRegistry.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMPresentationReceiptTest,
    "LocalMultimodalLLM.Presentation.ReceiptIntegrity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMPresentationReceiptTest::RunTest(const FString&)
{
    FLocalLLMPresentationLedger Ledger;
    FLocalLLMDialoguePresentationState State;
    State.GenerationRequestId = FGuid::NewGuid();
    State.SessionId = FGuid::NewGuid();
    State.PlayerText = TEXT("What is beyond the gate?");
    State.GeneratedText = TEXT("A garden. The password is HIDDEN_NONCE.");
    Ledger.Begin(State);
    FString Error;
    TestTrue(TEXT("Draft awaits presentation"), Ledger.IsPending());
    TestTrue(TEXT("A draft is not history"), Ledger.GetAssistantHistoryText().IsEmpty());
    TestFalse(TEXT("Wrong request cannot acknowledge output"), Ledger.ApplyReceipt(FGuid::NewGuid(), 9,
        ELocalLLMDialoguePresentationStatus::Presenting, Error));
    TestTrue(TEXT("Confirm visible first sentence"), Ledger.ApplyReceipt(State.GenerationRequestId, 9,
        ELocalLLMDialoguePresentationStatus::Presenting, Error));
    TestFalse(TEXT("A receipt cannot retract delivered content"), Ledger.ApplyReceipt(State.GenerationRequestId, 0,
        ELocalLLMDialoguePresentationStatus::Presenting, Error));
    TestFalse(TEXT("Completion cannot silently drop the suffix"), Ledger.ApplyReceipt(State.GenerationRequestId, 9,
        ELocalLLMDialoguePresentationStatus::Completed, Error));
    TestFalse(TEXT("Oversized prefix is rejected"), Ledger.ApplyReceipt(State.GenerationRequestId, 999,
        ELocalLLMDialoguePresentationStatus::Interrupted, Error));
    TestTrue(TEXT("Cut off after first sentence"), Ledger.ApplyReceipt(State.GenerationRequestId, 9,
        ELocalLLMDialoguePresentationStatus::Interrupted, Error));
    const FString History = Ledger.GetAssistantHistoryText();
    TestTrue(TEXT("Delivered sentence survives"), History.StartsWith(TEXT("A garden.")));
    TestFalse(TEXT("Unspoken password never enters history"), History.Contains(TEXT("HIDDEN_NONCE")));
    TestTrue(TEXT("Interruption is explicit"), History.Contains(TEXT("interrupted")));
    TestEqual(TEXT("Player input survives interruption"), Ledger.GetState().PlayerText, State.PlayerText);
    TestFalse(TEXT("Late completion cannot resurrect discarded words"), Ledger.ApplyReceipt(State.GenerationRequestId,
        State.GeneratedText.Len(), ELocalLLMDialoguePresentationStatus::Completed, Error));
    TestEqual(TEXT("Late receipt did not change history"), Ledger.GetAssistantHistoryText(), History);

    Ledger.Begin(State);
    TestTrue(TEXT("Interruption before presentation is valid"), Ledger.ApplyReceipt(State.GenerationRequestId, 0,
        ELocalLLMDialoguePresentationStatus::Interrupted, Error));
    TestFalse(TEXT("Zero delivered words cannot preserve any generated sentence"),
        Ledger.GetAssistantHistoryText().Contains(TEXT("garden")));
    State.bSceneDirection=true;State.PlayerText.Reset();Ledger.Begin(State);
    TestTrue(TEXT("Unplayed scene draft has an explicit discard lifecycle"),Ledger.ApplyReceipt(State.GenerationRequestId,0,
        ELocalLLMDialoguePresentationStatus::Discarded,Error));
    TestTrue(TEXT("Discard adds neither text nor interruption marker"),Ledger.GetAssistantHistoryText().IsEmpty());
    TestFalse(TEXT("Discarded candidate cannot later complete"),Ledger.ApplyReceipt(State.GenerationRequestId,State.GeneratedText.Len(),
        ELocalLLMDialoguePresentationStatus::Completed,Error));
    Ledger.Begin(State);
    TestTrue(TEXT("Start a visible scene segment"),Ledger.ApplyReceipt(State.GenerationRequestId,9,
        ELocalLLMDialoguePresentationStatus::Presenting,Error));
    TestFalse(TEXT("Discard cannot erase actually presented speech"),Ledger.ApplyReceipt(State.GenerationRequestId,0,
        ELocalLLMDialoguePresentationStatus::Discarded,Error));
    State.bSceneDirection=false;State.PlayerText=TEXT("Real player input");Ledger.Begin(State);
    TestFalse(TEXT("Discard cannot erase actual player input"),Ledger.ApplyReceipt(State.GenerationRequestId,0,
        ELocalLLMDialoguePresentationStatus::Discarded,Error));
    Ledger.Begin(State);
    TestTrue(TEXT("Full presentation is committed verbatim"), Ledger.ApplyReceipt(State.GenerationRequestId,
        State.GeneratedText.Len(), ELocalLLMDialoguePresentationStatus::Completed, Error));
    TestEqual(TEXT("Complete history equals delivered text"), Ledger.GetAssistantHistoryText(), State.GeneratedText);
    Ledger.Reset();
    TestFalse(TEXT("Reset invalidates old receipts"), Ledger.ApplyReceipt(State.GenerationRequestId, 9,
        ELocalLLMDialoguePresentationStatus::Interrupted, Error));
    State.GeneratedText.Reset();
    State.GeneratedText.AppendChar(static_cast<TCHAR>(0xD83D));
    State.GeneratedText.AppendChar(static_cast<TCHAR>(0xDE0A));
    Ledger.Begin(State);
    TestFalse(TEXT("A receipt cannot split a Unicode surrogate pair"), Ledger.ApplyReceipt(State.GenerationRequestId, 1,
        ELocalLLMDialoguePresentationStatus::Presenting, Error));
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMPresentationWorkerTest,
    "LocalMultimodalLLM.Presentation.WorkerIsolation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMPresentationWorkerTest::RunTest(const FString&)
{
    FLocalLLMInferenceWorker Worker;
    FGuid PreparedId;
    auto Send = [&](const ELocalLLMCommandType Type, const FGuid& SessionId = FGuid(),
        const FString& Text = FString(), const FGuid& GenerationRequestId = FGuid(),
        const int32 Characters = 0, const ELocalLLMDialoguePresentationStatus Status = ELocalLLMDialoguePresentationStatus::Presenting)
    {
        FLocalLLMCommand Command;
        Command.Type = Type;
        Command.RequestId = FGuid::NewGuid();
        Command.SessionId = SessionId;
        Command.Text = Text;
        Command.GenerationRequestId = GenerationRequestId;
        Command.PresentedCharacters = Characters;
        Command.PresentationStatus = Status;
        Command.Character.CharacterId = TEXT("presentation_test");
        const FGuid RequestId = Command.RequestId;
        Worker.Enqueue(MoveTemp(Command));
        return RequestId;
    };
    auto Wait = [&](const FGuid& RequestId, const ELocalLLMEventType Expected)
    {
        FLocalLLMEvent Result;
        const double Deadline = FPlatformTime::Seconds() + 5.0;
        while (FPlatformTime::Seconds() < Deadline)
        {
            FLocalLLMEvent Event;
            while (Worker.DequeueEvent(Event))
            {
                if (Event.RequestId == RequestId && Event.Type == Expected) return Event;
                if (Event.Type == ELocalLLMEventType::TextDelta && Event.RequestId == PreparedId)
                    AddError(TEXT("Prepared output leaked into the normal auto-speech stream"));
                if (Event.Type == ELocalLLMEventType::TurnCompleted && Event.RequestId == PreparedId &&
                    !Event.Presentation.GenerationRequestId.IsValid())
                    AddError(TEXT("Prepared dialogue was committed at generation completion"));
            }
            FPlatformProcess::Sleep(0.005f);
        }
        AddError(TEXT("Timed out waiting for presentation lifecycle event"));
        return Result;
    };
    Wait(Send(ELocalLLMCommandType::LoadModel), ELocalLLMEventType::ModelLoaded);
    const FGuid Ada = FGuid::NewGuid();
    const FGuid Taro = FGuid::NewGuid();
    Wait(Send(ELocalLLMCommandType::CreateSession, Ada), ELocalLLMEventType::SessionCreated);
    Wait(Send(ELocalLLMCommandType::CreateSession, Taro), ELocalLLMEventType::SessionCreated);
    PreparedId = Send(ELocalLLMCommandType::PrepareDialogue, Ada, TEXT("A garden. HIDDEN_NONCE."));
    const FLocalLLMEvent Prepared = Wait(PreparedId, ELocalLLMEventType::DialoguePrepared);
    TestEqual(TEXT("Prepared reply has no committed messages"), Prepared.Presentation.StoredMessageCount, 0);
    const int32 PrefixLength = FString(TEXT("Mock response: A garden.")).Len();
    const FLocalLLMEvent Progress = Wait(Send(ELocalLLMCommandType::ReportDialoguePresentation, Ada, {}, PreparedId,
        PrefixLength), ELocalLLMEventType::DialoguePresentationUpdated);
    TestEqual(TEXT("Partial receipt remains provisional until finalized"), Progress.Presentation.StoredMessageCount, 0);
    Wait(Send(ELocalLLMCommandType::SubmitText, Ada, TEXT("Do not lose the pending reply")), ELocalLLMEventType::Error);
    Wait(Send(ELocalLLMCommandType::SubmitText, Taro, TEXT("Another conversation remains available")), ELocalLLMEventType::TurnCompleted);
    Wait(Send(ELocalLLMCommandType::ReportDialoguePresentation, Taro, {}, PreparedId, PrefixLength), ELocalLLMEventType::Error);
    const FLocalLLMEvent Interrupted = Wait(Send(ELocalLLMCommandType::ReportDialoguePresentation, Ada, {}, PreparedId,
        PrefixLength, ELocalLLMDialoguePresentationStatus::Interrupted), ELocalLLMEventType::DialoguePresentationUpdated);
    TestEqual(TEXT("Final receipt commits one player/assistant exchange"), Interrupted.Presentation.StoredMessageCount, 2);
    TestFalse(TEXT("Confirmed text excludes unspoken suffix"), Interrupted.Presentation.PresentedText.Contains(TEXT("HIDDEN_NONCE")));
    Wait(Send(ELocalLLMCommandType::ReportDialoguePresentation, Ada, {}, PreparedId,
        Prepared.Presentation.GeneratedText.Len(), ELocalLLMDialoguePresentationStatus::Completed), ELocalLLMEventType::Error);
    PreparedId = Send(ELocalLLMCommandType::PrepareDialogue, Ada, TEXT("Next reply"));
    const FLocalLLMEvent Next = Wait(PreparedId, ELocalLLMEventType::DialoguePrepared);
    TestEqual(TEXT("Duplicate receipt did not append history"), Next.Presentation.StoredMessageCount, 2);
    Wait(Send(ELocalLLMCommandType::ResetConversation, Ada), ELocalLLMEventType::TurnCompleted);
    Wait(Send(ELocalLLMCommandType::ReportDialoguePresentation, Ada, {}, PreparedId, 0,
        ELocalLLMDialoguePresentationStatus::Interrupted), ELocalLLMEventType::Error);
    return !HasAnyErrors();
}

#if LOCAL_MULTIMODAL_LLM_WITH_LLAMA
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMNativePresentationTest,
    "LocalMultimodalLLM.Presentation.NativeDeferredHistory",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMNativePresentationTest::RunTest(const FString&)
{
    FLocalLLMModelInfo Model;
    if (!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"), Model) || !Model.bCompatible)
    {
        AddError(TEXT("The native presentation test requires the compatible Starter Gemma model"));
        return false;
    }
    Model.Config.Generation.MaxTokens = 48;
    Model.Config.Load.bWarmupModel = false;
    TArray<FLocalLLMEvent> Events;
    bool bCancelGeneration = false;
    TUniquePtr<ILocalMultimodalBackend> Backend = CreateLocalLLMBackend(ELocalLLMBackend::LlamaCpp,
        [&](FLocalLLMEvent&& Event) { Events.Add(MoveTemp(Event)); }, [&]() { return bCancelGeneration; });
    Backend->LoadModel(Model.Config, FGuid::NewGuid());
    if (!Events.ContainsByPredicate([](const FLocalLLMEvent& Event) { return Event.Type == ELocalLLMEventType::ModelLoaded; }))
    {
        for (const FLocalLLMEvent& Event : Events) if (Event.Type == ELocalLLMEventType::Error) AddError(Event.Text);
        return false;
    }
    const FGuid SessionId = FGuid::NewGuid();
    FLocalLLMCharacterProfile Character;
    Character.CharacterId = TEXT("presentation_test");
    Character.DisplayName = TEXT("Ada");
    Character.ImmersionGuard.Mode = ELocalLLMImmersionGuardMode::DetectOnly;
    Backend->CreateSession(SessionId, Character, FGuid::NewGuid());
    Events.Reset();
    const FGuid GenerationRequestId = FGuid::NewGuid();
    Backend->PrepareDialogue(SessionId, TEXT("Greet the traveler in two short sentences."), GenerationRequestId);
    const FLocalLLMEvent* PreparedEvent = Events.FindByPredicate([](const FLocalLLMEvent& Event) { return Event.Type == ELocalLLMEventType::DialoguePrepared; });
    if (!PreparedEvent)
    {
        for (const FLocalLLMEvent& Event : Events) if (Event.Type == ELocalLLMEventType::Error) AddError(Event.Text);
        AddError(TEXT("Native generation did not produce a prepared reply"));
        return false;
    }
    const FLocalLLMDialoguePresentationState Prepared = PreparedEvent->Presentation;
    TestEqual(TEXT("Native generation does not commit draft history"), Prepared.StoredMessageCount, 0);
    TestFalse(TEXT("Native reply is nonempty"), Prepared.GeneratedText.IsEmpty());
    TestFalse(TEXT("Native draft does not auto-speak or complete a turn"), Events.ContainsByPredicate([](const FLocalLLMEvent& Event)
        { return Event.Type == ELocalLLMEventType::TextDelta || Event.Type == ELocalLLMEventType::TurnCompleted; }));
    Events.Reset();
    Backend->ReportDialoguePresentation(SessionId, GenerationRequestId, 0,
        ELocalLLMDialoguePresentationStatus::Interrupted, FGuid::NewGuid());
    const FLocalLLMEvent* Final = Events.FindByPredicate([](const FLocalLLMEvent& Event) { return Event.Type == ELocalLLMEventType::DialoguePresentationUpdated; });
    TestNotNull(TEXT("Native interruption produces a receipt"), Final);
    if (Final)
    {
        TestTrue(TEXT("No speech was presented"), Final->Presentation.PresentedText.IsEmpty());
        TestEqual(TEXT("Native interruption preserves player input and an interruption record"), Final->Presentation.StoredMessageCount, 2);
    }
    Events.Reset();
    Backend->PrepareDialogue(SessionId, TEXT("Give a short greeting."), FGuid::NewGuid());
    const FLocalLLMEvent* Next = Events.FindByPredicate([](const FLocalLLMEvent& Event) { return Event.Type == ELocalLLMEventType::DialoguePrepared; });
    TestNotNull(TEXT("Native session can continue after interruption"), Next);
    if (Next) TestEqual(TEXT("Actual backend history contains only the committed exchange"), Next->Presentation.StoredMessageCount, 2);
    Backend->ResetConversation(SessionId, FGuid::NewGuid());
    Events.Reset();
    bCancelGeneration = true;
    Backend->PrepareDialogue(SessionId, TEXT("Give a short greeting."), FGuid::NewGuid());
    const FLocalLLMEvent* Cancelled = Events.FindByPredicate([](const FLocalLLMEvent& Event)
        { return Event.Type == ELocalLLMEventType::TurnCompleted && Event.Presentation.Status == ELocalLLMDialoguePresentationStatus::Interrupted; });
    TestNotNull(TEXT("Cancelled native preparation completes without a draft"), Cancelled);
    if (Cancelled)
    {
        TestTrue(TEXT("Cancelled preparation carries authoritative history count"), Cancelled->Presentation.GenerationRequestId.IsValid());
        TestEqual(TEXT("Cancelled preparation preserves the player input and interruption marker"), Cancelled->Presentation.StoredMessageCount, 2);
        TestTrue(TEXT("Cancelled preparation has no unspoken output in memory"), Cancelled->Presentation.PresentedText.IsEmpty());
    }
    bCancelGeneration = false;
    Backend->ResetConversation(SessionId, FGuid::NewGuid());
    Events.Reset();
    const FGuid GroupRequest = FGuid::NewGuid();
    Backend->PrepareDialogue(SessionId, TEXT("Greet the nearby clerk in one short sentence."), GroupRequest, true);
    const FLocalLLMEvent* GroupDraft = Events.FindByPredicate([](const FLocalLLMEvent& Event)
        { return Event.Type == ELocalLLMEventType::DialoguePrepared; });
    if (!TestNotNull(TEXT("Native group scene direction prepares a draft"), GroupDraft)) return false;
    const FString GroupText = GroupDraft->Presentation.GeneratedText;
    TestTrue(TEXT("Native group direction never masquerades as player input"), GroupDraft->Presentation.PlayerText.IsEmpty());
    TestTrue(TEXT("Native group source flag survives generation"), GroupDraft->Presentation.bSceneDirection);
    Events.Reset();
    Backend->ReportDialoguePresentation(SessionId, GroupRequest, GroupText.Len(),
        ELocalLLMDialoguePresentationStatus::Completed, FGuid::NewGuid());
    const FLocalLLMEvent* GroupFinal = Events.FindByPredicate([](const FLocalLLMEvent& Event)
        { return Event.Type == ELocalLLMEventType::DialoguePresentationUpdated; });
    if (TestNotNull(TEXT("Native group final receipt exists"), GroupFinal))
        TestEqual(TEXT("Group commits assistant speech, no fake player message"), GroupFinal->Presentation.StoredMessageCount, 1);
    Events.Reset();const FGuid BackupRequest=FGuid::NewGuid();
    Backend->PrepareDialogue(SessionId,TEXT("Offer a short optional clarification, without inventing a player answer."),BackupRequest,true);
    if(!TestTrue(TEXT("Native backup prepares privately"),Events.ContainsByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::DialoguePrepared;}))) return false;
    Events.Reset();Backend->Cancel(BackupRequest);
    const auto* Discard=Events.FindByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::DialoguePresentationUpdated;});
    if(TestNotNull(TEXT("Native cancel finalizes an unplayed scene candidate"),Discard))
    {
        TestEqual(TEXT("Unplayed candidate is discarded, not interrupted"),Discard->Presentation.Status,ELocalLLMDialoguePresentationStatus::Discarded);
        TestEqual(TEXT("Discard does not add a fake conversation turn"),Discard->Presentation.StoredMessageCount,1);
    }
    Events.Reset();Backend->UndoLastConversationTurn(SessionId,FGuid::NewGuid());
    const auto* Undo=Events.FindByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::ConversationTurnUndone;});
    if(TestNotNull(TEXT("Discard preserves the last real rollback checkpoint"),Undo))
        TestEqual(TEXT("Undo still removes the actual spoken turn"),Undo->Rollback.RemovedMessageCount,1);
    const FGuid ListenerSession = FGuid::NewGuid();
    Character.CharacterId = TEXT("group_listener");
    Character.DisplayName = TEXT("Taro");
    Backend->CreateSession(ListenerSession, Character, FGuid::NewGuid());
    Events.Reset();
    Backend->RecordDialogueObservation(ListenerSession, TEXT("presentation_test"), GroupText, FGuid::NewGuid());
    TestTrue(TEXT("Native observation records without generating speech"), Events.Num() == 1 &&
        Events[0].Type == ELocalLLMEventType::DialogueObservationRecorded);
    Events.Reset();
    Backend->PrepareDialogue(ListenerSession, TEXT("Reply to the greeting you just heard in one short sentence."), FGuid::NewGuid(), true);
    const FLocalLLMEvent* ListenerDraft = Events.FindByPredicate([](const FLocalLLMEvent& Event)
        { return Event.Type == ELocalLLMEventType::DialoguePrepared; });
    if (TestNotNull(TEXT("Native listener can prepare from an observation"), ListenerDraft))
        TestEqual(TEXT("Listener contains exactly one heard observation"), ListenerDraft->Presentation.StoredMessageCount, 1);
    Backend->UnloadModel(FGuid::NewGuid());
    return !HasAnyErrors();
}
#endif
#endif
