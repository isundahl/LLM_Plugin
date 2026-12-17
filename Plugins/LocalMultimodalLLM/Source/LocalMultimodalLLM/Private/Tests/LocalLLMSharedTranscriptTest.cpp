// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Backends/ILocalMultimodalBackend.h"
#include "Dialogue/LocalLLMSharedTranscript.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMSharedTranscriptTest,
    "LocalMultimodalLLM.GroupConversation.SharedTranscript",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMSharedTranscriptTest::RunTest(const FString&)
{
    FLocalLLMSharedTranscript Transcript;
    const FGuid Id = FGuid::NewGuid(), B = FGuid::NewGuid(), C = FGuid::NewGuid();
    FString Error;
    bool bNew = false;
    auto Entry = Transcript.Record(Id, TEXT("Ada"), TEXT("The ferry is here."), { B, C }, Error, &bNew);
    if (!TestTrue(TEXT("Delivered segment accepted"), Entry.IsValid())) return false;
    TestTrue(TEXT("First receipt is new"), bNew);
    TestTrue(TEXT("Only actual listeners are recorded"), Entry->ListenerSessions.Contains(B) && Entry->ListenerSessions.Contains(C));
    TestTrue(TEXT("Prompt attribution says NPC, not player"), Entry->FormatObservation().Contains(TEXT("NOT PLAYER SPEECH")));
    auto Replay = Transcript.Record(Id, TEXT("Ada"), Entry->Text, { C, B }, Error, &bNew);
    TestTrue(TEXT("Listener order does not duplicate the entry"), Replay == Entry);
    TestFalse(TEXT("Duplicate receipt is not new"), bNew);
    TestFalse(TEXT("An entry cannot acquire an unspoken suffix"), Transcript.Record(Id, TEXT("Ada"), Entry->Text + TEXT(" UNHEARD"), { B, C }, Error).IsValid());
    TestFalse(TEXT("An entry cannot acquire a new listener"), Transcript.Record(Id, TEXT("Ada"), Entry->Text, { B }, Error).IsValid());
    TestFalse(TEXT("Duplicate listener IDs rejected"), Transcript.Record(FGuid::NewGuid(), TEXT("Ada"), Entry->Text, { B, B }, Error).IsValid());
    TestFalse(TEXT("Missing receipt ID rejected"), Transcript.Record({}, TEXT("Ada"), Entry->Text, { B }, Error).IsValid());
    TestFalse(TEXT("Empty speech rejected"), Transcript.Record(FGuid::NewGuid(), TEXT("Ada"), TEXT("  "), { B }, Error).IsValid());
    TWeakPtr<const FLocalLLMSharedTranscriptEntry> Weak = Entry;
    auto Player=Transcript.Record(FGuid::NewGuid(),TEXT("Player"),TEXT("Hello"),{B},Error,nullptr,true);
    TestTrue(TEXT("Player provenance is explicit"),Player->FormatObservation().Contains(TEXT("HEARD PLAYER SPEECH")));
    auto NamedNpc=Transcript.Record(FGuid::NewGuid(),TEXT("Player"),TEXT("A named NPC"),{B},Error);
    TestTrue(TEXT("A legacy NPC name is not reclassified as a player"),NamedNpc->FormatObservation().Contains(TEXT("HEARD NPC SPEECH")));
    Replay.Reset(); Entry.Reset();
    TestFalse(TEXT("Global index does not keep expired conversation text alive"), Weak.IsValid());
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMSharedTranscriptBackendTest,
    "LocalMultimodalLLM.GroupConversation.SharedReceiptBatch",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLocalLLMSharedTranscriptBackendTest::RunTest(const FString&)
{
    TArray<FLocalLLMEvent> Events;
    auto Backend = CreateLocalLLMBackend(ELocalLLMBackend::Mock,
        [&](FLocalLLMEvent&& Event) { Events.Add(MoveTemp(Event)); }, [] { return false; });
    Backend->LoadModel({}, FGuid::NewGuid());
    const FGuid A = FGuid::NewGuid(), B = FGuid::NewGuid(), C = FGuid::NewGuid();
    FLocalLLMCharacterProfile Profile;
    Profile.CharacterId = TEXT("Ada"); Backend->CreateSession(A, Profile, FGuid::NewGuid());
    Profile.CharacterId = TEXT("Taro"); Backend->CreateSession(B, Profile, FGuid::NewGuid());
    Profile.CharacterId = TEXT("Mina"); Backend->CreateSession(C, Profile, FGuid::NewGuid());
    const FGuid EntryId = FGuid::NewGuid();
    Events.Reset();
    Backend->RecordSharedDialogue(EntryId, TEXT("Ada"), TEXT("Delivered sentence."), { B, C }, FGuid::NewGuid());
    TestEqual(TEXT("One batch acknowledges each listener without generating"), Events.Num(), 2);
    for (const auto& Event : Events) TestEqual(TEXT("Receipt event only"), Event.Type, ELocalLLMEventType::DialogueObservationRecorded);
    Backend->RecordSharedDialogue(EntryId, TEXT("Ada"), TEXT("Delivered sentence."), { C, B }, FGuid::NewGuid());
    auto CountHistory = [&](const FGuid& Session)
    {
        Backend->PrepareDialogue(Session, TEXT("Next turn."), FGuid::NewGuid(), true);
        const int32 Count = Events.Last().Presentation.StoredMessageCount;
        // Discard a silent draft without erasing listener history. This adds an interruption marker.
        Backend->ReportDialoguePresentation(Session, Events.Last().Presentation.GenerationRequestId,
            0, ELocalLLMDialoguePresentationStatus::Interrupted, FGuid::NewGuid());
        return Count;
    };
    TestEqual(TEXT("Taro references one observation after replay"), CountHistory(B), 1);
    TestEqual(TEXT("Mina references one observation after replay"), CountHistory(C), 1);
    TestEqual(TEXT("Speaker does not receive a second listener copy"), CountHistory(A), 0);
    const FGuid Pending = FGuid::NewGuid();
    Backend->PrepareDialogue(C, TEXT("Pending reply"), Pending, true);
    Backend->RecordSharedDialogue(FGuid::NewGuid(), TEXT("Ada"), TEXT("New receipt"), { B, C }, FGuid::NewGuid());
    TestEqual(TEXT("Busy listener rejects the whole batch"), Events.Last().Type, ELocalLLMEventType::Error);
    TestEqual(TEXT("Earlier listener has only its observation and previous interruption marker"), CountHistory(B), 2);
    Backend->RecordSharedDialogue(EntryId, TEXT("Ada"), TEXT("Conflicting delivered text"), { B }, FGuid::NewGuid());
    TestEqual(TEXT("Conflicting replay rejected"), Events.Last().Type, ELocalLLMEventType::Error);
    return !HasAnyErrors();
}
#endif
