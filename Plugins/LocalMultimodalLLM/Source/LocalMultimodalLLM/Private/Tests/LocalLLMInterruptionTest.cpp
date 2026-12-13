// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS
#include "Inference/LocalLLMRequestCancellation.h"
#include "Speech/LocalLLMPlaybackSoundWave.h"
#include "LocalLLMCharacterComponent.h"
#include "LocalLLMConversationRouterComponent.h"
#include "LocalLLMTextToSpeechComponent.h"
#include "Speech/LocalLLMSoftInterruption.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMScopedCancellationTest,
    "LocalMultimodalLLM.Interruption.ScopedCancellation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMScopedCancellationTest::RunTest(const FString&)
{
    FLocalLLMRequestCancellation Cancellation;
    const FGuid Ada = FGuid::NewGuid(), Taro = FGuid::NewGuid();
    Cancellation.Begin(Ada);
    Cancellation.Cancel(Taro);
    TestFalse(TEXT("Cancelling a queued request does not cancel active inference"), Cancellation.IsCancelled());
    Cancellation.Cancel(Ada);
    TestTrue(TEXT("Active request receives cancellation"), Cancellation.IsCancelled());
    Cancellation.End(Ada);
    Cancellation.Begin(Taro);
    TestTrue(TEXT("Queued target retains its cancellation"), Cancellation.IsCancelled());
    Cancellation.End(Taro);
    Cancellation.Begin(FGuid::NewGuid());
    TestFalse(TEXT("New dialogue is not cancelled by the previous turn"), Cancellation.IsCancelled());
    const auto Background=FGuid::NewGuid();Cancellation.Register(Background);Cancellation.Cancel(Background);
    Cancellation.Forget(Background); // Foreground Cancel executes before background start.
    Cancellation.Begin(Background);
    TestTrue(TEXT("Overtaking Cancel cannot resurrect queued background work"),Cancellation.IsCancelled());
    Cancellation.End(Background);Cancellation.Begin(Background);
    TestFalse(TEXT("Retired queued cancellation leaves no permanent tombstone"),Cancellation.IsCancelled());
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMPlaybackReceiptTest,
    "LocalMultimodalLLM.Interruption.RendererReceipts",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMPlaybackReceiptTest::RunTest(const FString&)
{
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!World) return false;
    AActor* Actor = World->SpawnActor<AActor>();
    ULocalLLMTextToSpeechComponent* Speech = NewObject<ULocalLLMTextToSpeechComponent>(Actor);
    Actor->AddInstanceComponent(Speech);
    Speech->RegisterComponent();
    const FGuid Request = FGuid::NewGuid(), Session = FGuid::NewGuid();
    FLocalLLMAudioChunk Chunk;
    Chunk.SampleRate = 24000;
    Chunk.NumChannels = 1;
    Chunk.SequenceNumber = 0;
    Chunk.Samples.Init(0.1f, 1024);
    Speech->BroadcastEvent(ELocalLLMEventType::TextToSpeechStarted, Request, Session, TEXT("Ada"), TEXT("Hello."));
    Speech->BroadcastEvent(ELocalLLMEventType::TextToSpeechChunk, Request, Session, TEXT("Ada"), {}, &Chunk);
    Speech->BroadcastEvent(ELocalLLMEventType::TextToSpeechCompleted, Request, Session, TEXT("Ada"), {}, &Chunk);
    ULocalLLMPlaybackSoundWave* Wave = Cast<ULocalLLMPlaybackSoundWave>(Speech->GetSpeechSoundWave());
    if (!TestNotNull(TEXT("Tracked wave exists"), Wave)) { World->DestroyWorld(false); return false; }
    TArray<uint8> Buffer;
    Buffer.SetNumZeroed(1024);
    Wave->GeneratePCMData(Buffer.GetData(), 512);
    Speech->RefreshSpeechPlaybackProgress();
    TestEqual(TEXT("Half-rendered speech is not a full-segment receipt"), Speech->PlaybackReceipts.Num(), 1);
    Wave->GeneratePCMData(Buffer.GetData(), 512);
    Speech->RefreshSpeechPlaybackProgress();
    TestEqual(TEXT("Full rendered segment retires its receipt"), Speech->PlaybackReceipts.Num(), 0);
    Wave->GeneratePCMData(Buffer.GetData(), 512);
    TestEqual(TEXT("Underrun silence is not counted as presented PCM"), Wave->GetConsumedSampleCount(), int64(1024));
    TArray<float> Reference;
    TestTrue(TEXT("Renderer supplies an echo reference"), Wave->GetRecentRenderedAudio(Reference));
    TestEqual(TEXT("Echo reference excludes underrun silence and future queued audio"), Reference.Num(), 1024);
    TestFalse(TEXT("Retired request cannot replay delayed companion chunks"), Speech->PlayAudioChunkForRequest(Chunk, Request));

    const FGuid Next = FGuid::NewGuid();
    Speech->BroadcastEvent(ELocalLLMEventType::TextToSpeechStarted, Next, Session, TEXT("Ada"), TEXT("Next."));
    Speech->BroadcastEvent(ELocalLLMEventType::TextToSpeechChunk, Next, Session, TEXT("Ada"), {}, &Chunk);
    Speech->CancelSpeechSynthesis();
    TestFalse(TEXT("Cancellation clears the previous waveform reference"),
        CastChecked<ULocalLLMPlaybackSoundWave>(Speech->GetSpeechSoundWave())->GetRecentRenderedAudio(Reference));
    TestEqual(TEXT("Cancellation clears pending render receipts"), Speech->PlaybackReceipts.Num(), 0);
    TestFalse(TEXT("Stopped stream cannot restart from a delayed chunk"), Speech->PlayAudioChunkForRequest(Chunk, Next));
    Speech->PlayAudioChunk(Chunk);
    TestTrue(TEXT("A new playback run gets a fresh wave"), Speech->GetSpeechSoundWave() != Wave);
    Speech->StopSpeechPlayback();
    const FGuid Held = FGuid::NewGuid();
    Speech->SetSceneSpeechHeld(true);
    Speech->BroadcastEvent(ELocalLLMEventType::TextToSpeechStarted,Held,Session,TEXT("Ada"),TEXT("Held."));
    Speech->BroadcastEvent(ELocalLLMEventType::TextToSpeechChunk,Held,Session,TEXT("Ada"),{},&Chunk);
    Speech->BroadcastEvent(ELocalLLMEventType::TextToSpeechCompleted,Held,Session,TEXT("Ada"),{},&Chunk);
    TestEqual(TEXT("Synthesis can finish under a cue without queuing playback"),Speech->PlaybackReceipts.Last().QueuedSamples,int64(0));
    TestEqual(TEXT("Chunk and completion wait before the face/audio events"),Speech->HeldSceneSpeech.Num(),2);
    Speech->SetSceneSpeechHeld(false);
    TestEqual(TEXT("Releasing the gate delivers buffered PCM exactly once"),Speech->PlaybackReceipts.Last().QueuedSamples,int64(1024));
    Speech->StopSpeechPlayback();
    Speech->SetSceneSpeechHeld(true);
    Speech->BroadcastEvent(ELocalLLMEventType::TextToSpeechStarted,Held,Session,TEXT("Ada"),TEXT("Cancelled."));
    Speech->BroadcastEvent(ELocalLLMEventType::TextToSpeechChunk,Held,Session,TEXT("Ada"),{},&Chunk);
    Speech->CancelSpeechSynthesis();
    Speech->SetSceneSpeechHeld(false);
    TestTrue(TEXT("An interruption discards held PCM without replay"),Speech->HeldSceneSpeech.IsEmpty() && Speech->PlaybackReceipts.IsEmpty());
    Speech->DestroyComponent();
    World->DestroyWorld(false);
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMRouterInterruptionTest,
    "LocalMultimodalLLM.Interruption.RouterSegmentBoundary",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMRouterInterruptionTest::RunTest(const FString&)
{
    ULocalLLMConversationRouterComponent* Router = NewObject<ULocalLLMConversationRouterComponent>();
    ULocalLLMCharacterComponent* Character = NewObject<ULocalLLMCharacterComponent>();
    const FGuid Session = FGuid::NewGuid(), Generation = FGuid::NewGuid(), Speech = FGuid::NewGuid();
    Character->AssignConversationSession(Session, true);
    Router->FocusedRecipient = Character;
    Router->ActiveDialogueRequests.Add(Session, Generation);
    ULocalLLMConversationRouterComponent::FPreparedSpeech Pending;
    Pending.GenerationRequestId = Generation;
    Pending.Text = TEXT("Hello. Hidden words.");
    Pending.Segments = {TEXT("Hello."), TEXT("Hidden words.")};
    Pending.SegmentEnds = {6, 20};
    Pending.SpeechRequestId = Speech;
    Pending.bReady = true;
    Router->PreparedSpeech.Add(Session, Pending);
    Router->bInterruptingDialogue = true;
    FLocalLLMEvent Event;
    Event.Type = ELocalLLMEventType::TextToSpeechPlaybackCompleted;
    Event.SessionId = Session;
    Event.RequestId = FGuid::NewGuid();
    Router->NotifyCharacterSpeechEvent(Character, Event);
    TestEqual(TEXT("Wrong request cannot advance a speech receipt"), Router->PreparedSpeech[Session].ConfirmedCharacters, 0);
    Event.RequestId = Speech;
    Router->NotifyCharacterSpeechEvent(Character, Event);
    TestEqual(TEXT("Receipt advances only the completed segment"), Router->PreparedSpeech[Session].ConfirmedCharacters, 6);
    TestEqual(TEXT("Interruption boundary does not start the next segment"), Router->PreparedSpeech[Session].NextSegment, 1);
    Router->bInterruptingDialogue = false;
    TestTrue(TEXT("Focused reply can be interrupted"), Router->InterruptCurrentDialogue());
    TestTrue(TEXT("Draft and pending audio text are removed"), Router->PreparedSpeech.IsEmpty());
    TestTrue(TEXT("Late output is marked for suppression"), Router->InterruptedRequests.Contains(Generation));
    TestTrue(TEXT("Focus remains stable for the next player utterance"), Router->FocusedRecipient == Character);
    TestTrue(TEXT("PTT interruption is the default"), Router->bInterruptOnPushToTalk);
    TestTrue(TEXT("Sustained-speech interruption is the default, not button-press cutoff"), Router->bUseSoftInterruption);
    TestFalse(TEXT("Experimental deferred history requires opt-in"), Router->bUsePresentationAwareDialogue);
    TestNotNull(TEXT("Blueprint can explicitly interrupt current dialogue"), Router->GetClass()->FindFunctionByName(TEXT("InterruptCurrentDialogue")));

    Router->Participants.Add(Character);
    Router->PreparedSpeech.Add(Session, Pending);
    Router->ActiveDialogueRequests.Add(Session, Generation);
    Event.Type = ELocalLLMEventType::DialoguePresentationUpdated;
    Event.Presentation.GenerationRequestId = Generation;
    Event.Presentation.Status = ELocalLLMDialoguePresentationStatus::Interrupted;
    Router->HandleSubsystemEvent(Event);
    TestTrue(TEXT("External ledger invalidation drops pending playback text"), Router->PreparedSpeech.IsEmpty());
    Router->PreparedSpeech.Add(Session, Pending);
    Router->ActiveDialogueRequests.Add(Session, Generation);
    Event.Type = ELocalLLMEventType::ConversationTurnUndone;
    Router->HandleSubsystemEvent(Event);
    TestTrue(TEXT("Undo discards the router draft without recommitting it"), Router->PreparedSpeech.IsEmpty());
    Router->PreparedSpeech.Add(Session, Pending);
    Event.Type = ELocalLLMEventType::Error;
    Event.SessionId.Invalidate(); // Provider initialization/prewarm errors have no session yet.
    Event.RequestId = FGuid::NewGuid();
    Router->NotifyCharacterSpeechEvent(Character, Event);
    TestTrue(TEXT("Provider initialization failure ends pending presentation"), Router->PreparedSpeech.IsEmpty());
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMSoftInterruptionGateTest,
    "LocalMultimodalLLM.Interruption.SoftActivityGate",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMSoftInterruptionGateTest::RunTest(const FString&)
{
    FLocalLLMSoftInterruptionDetector Gate;
    for (int32 Index = 0; Index < 100; ++Index)
        TestFalse(TEXT("Silence never interrupts"), Gate.Process(-75, 0.02f, false, 1, 0));
    TestFalse(TEXT("A loud click is not sustained speech"), Gate.Process(-10, 0.02f, false, 1, 0));
    for (int32 Index = 0; Index < 20; ++Index) Gate.Process(-75, 0.02f, false, 1, 0);
    TestFalse(TEXT("Separated clicks cannot accumulate indefinitely"), Gate.Process(-10, 0.02f, false, 1, 0));
    Gate.Reset();
    for (int32 Index = 0; Index < 60; ++Index)
        TestFalse(TEXT("Loud matched playback is rejected"), Gate.Process(-15, 0.02f, true, 1, 0));
    TestTrue(TEXT("Higher sensitivity lowers level requirement"), Gate.GetThresholdDb(1, 0.5f) < Gate.GetThresholdDb(0, 0.5f));
    TestTrue(TEXT("Motivated character needs more sustained activity"), Gate.GetRequiredSeconds(0.5f, 1) > Gate.GetRequiredSeconds(0.5f, 0));
    TestTrue(TEXT("Motivated character requires stronger voice"), Gate.GetThresholdDb(0.5f, 1) > Gate.GetThresholdDb(0.5f, 0));
    bool bTriggered = false;
    for (int32 Index = 0; Index < 50; ++Index) bTriggered |= Gate.Process(-30, 0.02f, false, 0, 1);
    TestTrue(TEXT("Even lowest sensitivity/highest motivation yields within one second"), bTriggered);
    TestFalse(TEXT("Gate fires once per capture"), Gate.Process(-30, 1, false, 1, 0));
    Gate.Reset();
    TestFalse(TEXT("One oversized audio block cannot interrupt alone"), Gate.Process(-10, 10, false, 0.5f, 0.5f));
    Gate.Reset();
    TestFalse(TEXT("Nonfinite levels are ignored"), Gate.Process(std::numeric_limits<float>::quiet_NaN(), 0.02f, false, 0.5f, 0.5f));

    TArray<float> Reference, Echo, Different;
    // Deterministic speech-like multitone, delayed/scaled echo, including the 44.1 kHz capture case.
    for (int32 Index = 0; Index < 12000; ++Index)
    {
        const double Time = Index / 24000.0;
        Reference.Add(0.2f * FMath::Sin(2 * PI * 313 * Time) + 0.1f * FMath::Sin(2 * PI * 727 * Time));
    }
    for (int32 Index = 0; Index < 1764; ++Index)
    {
        const double Time = 0.26 + Index / 44100.0;
        Echo.Add(-0.3f * (0.2f * FMath::Sin(2 * PI * 313 * Time) + 0.1f * FMath::Sin(2 * PI * 727 * Time)));
        Different.Add(0.2f * FMath::Sin(2 * PI * 139 * Time) + 0.1f * FMath::Sin(2 * PI * 991 * Time));
    }
    TestTrue(TEXT("Delayed quiet/inverted playback echo at 44.1 kHz is recognized"),
        Gate.IsPlaybackEcho(Echo, 44100, 1, Reference, 24000, 1));
    TestFalse(TEXT("Unrelated player waveform is not an echo"),
        Gate.IsPlaybackEcho(Different, 44100, 1, Reference, 24000, 1));
    TestFalse(TEXT("Invalid audio format fails safely"), Gate.IsPlaybackEcho(Echo, 0, 1, Reference, 24000, 1));
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMSoftInterruptionRouterTest,
    "LocalMultimodalLLM.Interruption.SoftRouterLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMSoftInterruptionRouterTest::RunTest(const FString&)
{
    ULocalLLMConversationRouterComponent* Router = NewObject<ULocalLLMConversationRouterComponent>();
    ULocalLLMCharacterComponent* OldSpeaker = NewObject<ULocalLLMCharacterComponent>();
    ULocalLLMCharacterComponent* NewRecipient = NewObject<ULocalLLMCharacterComponent>();
    const FGuid Session = FGuid::NewGuid(), Request = FGuid::NewGuid();
    OldSpeaker->AssignConversationSession(Session, true);
    Router->FocusedRecipient = NewRecipient;
    Router->FrozenRecipient = NewRecipient;
    Router->SoftInterruptionTarget = OldSpeaker;
    Router->ActiveDialogueRequests.Add(Session, Request);
    Router->bRoutedPushToTalkHeld = true;
    TArray<float> Samples;
    Samples.Init(0.0f, 960);
    for (int32 Index = 0; Index < 50; ++Index) Router->FilterPushToTalkAudio(Samples, 48000, 1);
    TestFalse(TEXT("Holding PTT silently does not cancel focused speech"), Router->InterruptedRequests.Contains(Request));
    Samples.Init(0.1f, 960);
    Router->FilterPushToTalkAudio(Samples, 48000, 1);
    TestFalse(TEXT("A click does not cancel inference"), Router->InterruptedRequests.Contains(Request));
    for (int32 Index = 0; Index < 50; ++Index) Router->FilterPushToTalkAudio(Samples, 48000, 1);
    TestTrue(TEXT("Sustained audio interrupts the previous speaker, not the new target"), Router->InterruptedRequests.Contains(Request));
    TestTrue(TEXT("Frozen recipient stays stable"), Router->FrozenRecipient == NewRecipient);
    TestNull(TEXT("Soft gate disarms after one interruption"), Router->SoftInterruptionTarget.Get());
    Router->EndRoutedPushToTalk();
    TestFalse(TEXT("Release disarms detection"), Router->bRoutedPushToTalkHeld);
    const FGuid Next = FGuid::NewGuid();
    Router->ActiveDialogueRequests.Add(Session, Next);
    Router->SoftInterruptionTarget = OldSpeaker;
    for (int32 Index = 0; Index < 50; ++Index) Router->FilterPushToTalkAudio(Samples, 48000, 1);
    TestFalse(TEXT("Audio outside held routed PTT cannot interrupt"), Router->InterruptedRequests.Contains(Next));
    Router->bRoutedPushToTalkHeld = true;
    Router->bInterruptOnPushToTalk = false;
    for (int32 Index = 0; Index < 50; ++Index) Router->FilterPushToTalkAudio(Samples, 48000, 1);
    TestFalse(TEXT("Disabled interruption remains disabled"), Router->InterruptedRequests.Contains(Next));

    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
    if (!TestNotNull(TEXT("Echo test world exists"), World)) return false;
    AActor* Actor = World->SpawnActor<AActor>();
    ULocalLLMTextToSpeechComponent* Speech = NewObject<ULocalLLMTextToSpeechComponent>(Actor);
    Actor->AddInstanceComponent(Speech);
    Speech->RegisterComponent();
    OldSpeaker->SpeechComponent = Speech;
    Router->Participants.Add(OldSpeaker);
    Router->bInterruptOnPushToTalk = true;
    FLocalLLMAudioChunk Chunk;
    Chunk.SampleRate = 24000;
    Chunk.NumChannels = 1;
    for (int32 Index = 0; Index < 1920; ++Index)
        Chunk.Samples.Add(0.2f * FMath::Sin(2 * PI * 313 * Index / 24000.0) +
            0.1f * FMath::Sin(2 * PI * 727 * Index / 24000.0));
    Speech->PlayAudioChunk(Chunk);
    ULocalLLMPlaybackSoundWave* Wave = CastChecked<ULocalLLMPlaybackSoundWave>(Speech->GetSpeechSoundWave());
    TestTrue(TEXT("Future queued output is not an echo reference"),
        Router->FilterPushToTalkAudio(Chunk.Samples, 24000, 1));
    Router->SoftInterruption->Reset();
    TArray<uint8> Rendered;
    Rendered.SetNumZeroed(3840);
    Wave->GeneratePCMData(Rendered.GetData(), 1920);
    TArray<float> Echo;
    Echo.Append(Chunk.Samples.GetData() + 480, 960);
    for (float& Sample : Echo) Sample *= 0.3f;
    for (int32 Index = 0; Index < 12; ++Index)
        TestFalse(TEXT("Rendered NPC speaker bleed is excluded from transcription"),
            Router->FilterPushToTalkAudio(Echo, 24000, 1));
    TestFalse(TEXT("NPC echo does not trigger interruption"), Router->InterruptedRequests.Contains(Next));
    Speech->DestroyComponent();
    OldSpeaker->SpeechComponent = nullptr;
    World->DestroyWorld(false);
    return !HasAnyErrors();
}
#endif
