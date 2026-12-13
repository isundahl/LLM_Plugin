// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Inference/InferenceWorker.h"

#include "Backends/ILocalMultimodalBackend.h"
#include "ILocalSpeechToTextBackend.h"
#include "ILocalSpeakerEmbeddingBackend.h"
#include "LocalLLMSpeechVocabulary.h"
#include "LocalLLMSettings.h"
#include "Speech/LocalLLMAutomaticVocabulary.h"
#include "LocalMultimodalLLMModule.h"
#include "HAL/Event.h"
#include "HAL/PlatformProcess.h"
#include "HAL/RunnableThread.h"

FLocalLLMInferenceWorker::FLocalLLMInferenceWorker()
{
    bBackgroundEnrichment=GetDefault<ULocalLLMSettings>()->bBackgroundCharacterEnrichment;
    bConservativeMemoryRetention=GetDefault<ULocalLLMSettings>()->bConservativeMemoryRetention;
    WakeEvent = FPlatformProcess::GetSynchEventFromPool(false);
    Backend = CreateLocalLLMBackend(
        ActiveBackend,
        [this](FLocalLLMEvent&& Event) { PushEvent(MoveTemp(Event)); },
        [this]() { return Cancellation.IsCancelled() || bStopRequested.Load(); });
    Thread = FRunnableThread::Create(this, TEXT("LocalLLMInference"), 0, TPri_BelowNormal);
    check(Thread);
}

FLocalLLMInferenceWorker::~FLocalLLMInferenceWorker()
{
    Stop();
    if (Thread)
    {
        Thread->WaitForCompletion();
        delete Thread;
        Thread = nullptr;
    }
    Backend.Reset();
    if (SpeechToTextBackend) SpeechToTextBackend->Unload();
    SpeechToTextBackend.Reset();
    if (SpeakerEmbeddingBackend) SpeakerEmbeddingBackend->Unload();
    SpeakerEmbeddingBackend.Reset();
    if (WakeEvent)
    {
        FPlatformProcess::ReturnSynchEventToPool(WakeEvent);
        WakeEvent = nullptr;
    }
}

void FLocalLLMInferenceWorker::Enqueue(FLocalLLMCommand&& Command)
{
    ++CriticalQueued;
    Cancellation.PreemptMaintenance();
    if (Command.Type == ELocalLLMCommandType::Cancel) Cancellation.Cancel(Command.RequestId);
    else Cancellation.Register(Command.RequestId);
    if(Command.bBackground) BackgroundCommands.Enqueue(MoveTemp(Command));
    else Commands.Enqueue(MoveTemp(Command));
    WakeEvent->Trigger();
}

bool FLocalLLMInferenceWorker::DequeueEvent(FLocalLLMEvent& OutEvent) { return Events.Dequeue(OutEvent); }

uint32 FLocalLLMInferenceWorker::Run()
{
    while (!bStopRequested.Load())
    {
        FLocalLLMCommand Command;
        while (Commands.Dequeue(Command) || BackgroundCommands.Dequeue(Command))
        {
            const FGuid RequestId = Command.RequestId;
            const bool bCancelCommand = Command.Type == ELocalLLMCommandType::Cancel;
            const bool bAmbient=Command.Type==ELocalLLMCommandType::DecideAmbientEncounter;
            if (!bCancelCommand) Cancellation.Begin(RequestId,bAmbient);
            if(bAmbient && !Commands.IsEmpty())Cancellation.Cancel(RequestId);
            ProcessCommand(MoveTemp(Command));
            --CriticalQueued;
            if (!bCancelCommand) Cancellation.End(RequestId);
            if (bStopRequested.Load()) break;
        }
        if (!bStopRequested.Load() && ProcessMaintenance()) continue;
        if (!bStopRequested.Load()) WakeEvent->Wait(250);
    }
    return 0;
}

bool FLocalLLMInferenceWorker::ProcessMaintenance()
{
    if((!bBackgroundEnrichment&&!bConservativeMemoryRetention)||CriticalQueued.Load()>0||bStopRequested.Load())return false;
    const double Now=FPlatformTime::Seconds();
    for(auto& Pair:EnrichmentJobs)
    {
        if(!Pair.Value.bDirty||Now-Pair.Value.LastAttempt<5.0||!SessionDefinitions.Contains(Pair.Key))continue;
        Pair.Value.LastAttempt=Now;
        const FGuid Request=FGuid::NewGuid();Cancellation.Register(Request);Cancellation.Begin(Request,true);
        // Close the race between observing an empty queue and acquiring the active
        // maintenance slot. New work preempts only maintenance, never dialogue.
        if(CriticalQueued.Load()>0)Cancellation.Cancel(Request);
        const bool Complete=Backend->EnrichCharacter(Pair.Key,Request,bConservativeMemoryRetention,bBackgroundEnrichment);
        const bool Aborted=Cancellation.IsCancelled();Cancellation.End(Request);
        if(Complete&&!Aborted)Pair.Value.bDirty=false;
        return true;
    }
    return false;
}

void FLocalLLMInferenceWorker::Stop()
{
    bStopRequested.Store(true);
    if (WakeEvent) WakeEvent->Trigger();
}

void FLocalLLMInferenceWorker::ProcessCommand(FLocalLLMCommand&& Command)
{
    if (Command.Type == ELocalLLMCommandType::LoadModel && Command.Backend != ActiveBackend)
    {
        Backend.Reset();
        ActiveBackend = Command.Backend;
        Backend = CreateLocalLLMBackend(
            ActiveBackend,
            [this](FLocalLLMEvent&& Event) { PushEvent(MoveTemp(Event)); },
            [this]() { return Cancellation.IsCancelled() || bStopRequested.Load(); });
        if (bHasSharedWorld) Backend->UpdateWorldContext(SharedWorld, FGuid::NewGuid());
        if (!RegisteredTools.IsEmpty()) Backend->UpdateTools(RegisteredTools, FGuid::NewGuid());
        for (const TPair<FGuid, FLocalLLMCharacterProfile>& Pair : SessionDefinitions)
            Backend->CreateSession(Pair.Key, Pair.Value, FGuid::NewGuid());
    }

    if (Command.Type == ELocalLLMCommandType::CreateSession || Command.Type == ELocalLLMCommandType::UpdateSession)
        SessionDefinitions.Add(Command.SessionId, Command.Character);
    else if (Command.Type == ELocalLLMCommandType::DestroySession)
        SessionDefinitions.Remove(Command.SessionId);
    else if (Command.Type == ELocalLLMCommandType::UpdateWorldContext)
    {
        SharedWorld = Command.World;
        bHasSharedWorld = true;
    }
    else if (Command.Type == ELocalLLMCommandType::UpdateTools)
        RegisteredTools = Command.Tools;

    if(Command.Type==ELocalLLMCommandType::DestroySession)EnrichmentJobs.Remove(Command.SessionId);
    else if(Command.Type==ELocalLLMCommandType::UnloadModel)EnrichmentJobs.Reset();
    else if(Command.Type==ELocalLLMCommandType::UpdateWorldContext)
        for(const auto& P:SessionDefinitions)EnrichmentJobs.FindOrAdd(P.Key).bDirty=true;
    else if(Command.Type==ELocalLLMCommandType::UpdateSession ||
        (Command.Type==ELocalLLMCommandType::ReportDialoguePresentation &&
         Command.PresentationStatus!=ELocalLLMDialoguePresentationStatus::Presenting &&
         Command.PresentationStatus!=ELocalLLMDialoguePresentationStatus::Discarded))
        EnrichmentJobs.FindOrAdd(Command.SessionId).bDirty=true;
    else if(Command.Type==ELocalLLMCommandType::ResetConversation||Command.Type==ELocalLLMCommandType::UndoConversationTurn)
        EnrichmentJobs.Remove(Command.SessionId);

    switch (Command.Type)
    {
    case ELocalLLMCommandType::LoadModel: Backend->LoadModel(Command.ModelConfig, Command.RequestId); break;
    case ELocalLLMCommandType::UnloadModel: Backend->UnloadModel(Command.RequestId); break;
    case ELocalLLMCommandType::CreateSession: Backend->CreateSession(Command.SessionId, Command.Character, Command.RequestId); break;
    case ELocalLLMCommandType::UpdateSession: Backend->UpdateSession(Command.SessionId, Command.Character, Command.RequestId); break;
    case ELocalLLMCommandType::DestroySession: Backend->DestroySession(Command.SessionId, Command.RequestId); break;
    case ELocalLLMCommandType::UpdateWorldContext: Backend->UpdateWorldContext(Command.World, Command.RequestId); break;
    case ELocalLLMCommandType::UpdateTools: Backend->UpdateTools(Command.Tools, Command.RequestId); break;
    case ELocalLLMCommandType::SubmitToolResult: Backend->SubmitToolResult(Command.SessionId, Command.ToolCallId, Command.Text, Command.bToolSuccess, Command.RequestId); break;
    case ELocalLLMCommandType::SubmitText: Backend->SubmitText(Command.SessionId, Command.Text, Command.RequestId); break;
    case ELocalLLMCommandType::PrepareDialogue: Backend->PrepareDialogue(Command.SessionId, Command.Text, Command.RequestId,
        Command.bSceneDirection,Command.ReplyAddressee,Command.bNpcPairOpening,Command.GroupInputSpeaker); break;
    case ELocalLLMCommandType::RecordDialogueObservation:
        Backend->RecordDialogueObservation(Command.SessionId, Command.ObservationSpeakerId, Command.Text, Command.RequestId); break;
    case ELocalLLMCommandType::RecordSharedDialogue:
        Backend->RecordSharedDialogue(Command.TranscriptEntryId, Command.ObservationSpeakerId,
            Command.Text, Command.ListenerSessions, Command.RequestId, Command.bPlayerSpeech); break;
    case ELocalLLMCommandType::ReportDialoguePresentation:
        Backend->ReportDialoguePresentation(Command.SessionId, Command.GenerationRequestId,
            Command.PresentedCharacters, Command.PresentationStatus, Command.RequestId); break;
    case ELocalLLMCommandType::SubmitImage: Backend->SubmitImage(Command.SessionId, Command.Image, Command.Text, Command.RequestId); break;
    case ELocalLLMCommandType::SubmitAudio: ProcessAudio(MoveTemp(Command)); break;
    case ELocalLLMCommandType::TranscribeAudio: ProcessTranscription(MoveTemp(Command), false); break;
    case ELocalLLMCommandType::PreloadSpeechToText: ProcessSpeechToTextPreload(MoveTemp(Command)); break;
    case ELocalLLMCommandType::CreateSpeakerProfile: ProcessSpeakerEmbedding(MoveTemp(Command), true); break;
    case ELocalLLMCommandType::VerifySpeaker: ProcessSpeakerEmbedding(MoveTemp(Command), false); break;
    case ELocalLLMCommandType::EvaluateRelationship: Backend->EvaluateRelationship(Command.SessionId, Command.bApplyRelationshipChanges, Command.RequestId); break;
    case ELocalLLMCommandType::SetRelationshipRating: Backend->SetRelationshipRating(Command.SessionId, Command.CriterionName, Command.RelationshipRating, Command.RequestId); break;
    case ELocalLLMCommandType::CompactConversation: Backend->CompactConversation(Command.SessionId, Command.RequestId); break;
    case ELocalLLMCommandType::UndoConversationTurn: Backend->UndoLastConversationTurn(Command.SessionId, Command.RequestId); break;
    case ELocalLLMCommandType::Cancel: Backend->Cancel(Command.RequestId); Cancellation.Forget(Command.RequestId); break;
    case ELocalLLMCommandType::ResetConversation: Backend->ResetConversation(Command.SessionId, Command.RequestId); break;
    case ELocalLLMCommandType::CoordinateScene: Backend->CoordinateScene(Command.Scene,Command.RequestId); break;
    case ELocalLLMCommandType::DecideAmbientEncounter:
        Backend->DecideAmbientEncounter(Command.Text,Command.bCanTalkInAmbientEncounter,Command.RequestId);break;
    case ELocalLLMCommandType::PrepareLookahead: Backend->PrepareLookahead(Command.SessionId,Command.Text,Command.ExpectedParent,Command.RequestId,Command.ReplyAddressee); break;
    case ELocalLLMCommandType::ConfirmDialogueParent: Backend->ConfirmDialogueParent(Command.ExpectedParent,Command.SessionId,Command.GenerationRequestId,Command.ListenerSessions,Command.RequestId); break;
    case ELocalLLMCommandType::RehearseScene:
        if(Backend->SupportsSceneRehearsal())Backend->RehearseScene(Command.Scene,Command.SceneBufferId,Command.SceneBufferTurns,Command.RequestId);
        else {FLocalLLMEvent E;E.Type=ELocalLLMEventType::Error;E.RequestId=Command.RequestId;E.Text=TEXT("Backend does not support scene rehearsal; use ordinary lookahead");PushEvent(MoveTemp(E));}
        break;
    case ELocalLLMCommandType::AdoptRehearsedTurn: Backend->AdoptRehearsedTurn(Command.SceneBufferId,Command.SceneBufferIndex,Command.ExpectedParent,Command.SessionId,Command.RequestId); break;
    default: checkNoEntry(); break;
    }
}

void FLocalLLMInferenceWorker::ProcessAudio(FLocalLLMCommand&& Command)
{
    const bool bCanUseNative = Backend && Backend->SupportsNativeAudio();
    if (Command.AudioInputStrategy != ELocalLLMAudioInputStrategy::TranscriptionOnly && bCanUseNative)
    {
        Backend->SubmitAudio(Command.SessionId, Command.Audio, Command.Text, Command.RequestId);
        return;
    }

    if (Command.AudioInputStrategy == ELocalLLMAudioInputStrategy::NativeModelOnly)
    {
        FLocalLLMEvent Event;
        Event.Type = ELocalLLMEventType::Error;
        Event.RequestId = Command.RequestId;
        Event.SessionId = Command.SessionId;
        Event.Text = TEXT("The loaded model has no native audio input support and transcription fallback is disabled by the audio strategy");
        PushEvent(MoveTemp(Event));
        return;
    }

    if (!Command.SpeechToText.IsEnabled())
    {
        FLocalLLMEvent Event;
        Event.Type = ELocalLLMEventType::Error;
        Event.RequestId = Command.RequestId;
        Event.SessionId = Command.SessionId;
        Event.Text = TEXT("The loaded model has no native audio input support and no speech-to-text provider is configured");
        PushEvent(MoveTemp(Event));
        return;
    }

    ProcessTranscription(MoveTemp(Command), true);
}

void FLocalLLMInferenceWorker::ProcessTranscription(FLocalLLMCommand&& Command, const bool bSubmitText)
{
    if (!Command.SpeechToText.IsEnabled())
    {
        FLocalLLMEvent Event;
        Event.Type = ELocalLLMEventType::Error;
        Event.RequestId = Command.RequestId;
        Event.SessionId = Command.SessionId;
        Event.Text = TEXT("No speech-to-text provider is configured");
        PushEvent(MoveTemp(Event));
        return;
    }

    FString LoadError;
    if (!EnsureSpeechToTextLoaded(Command.SpeechToText, LoadError))
    {
        FLocalLLMEvent Event;
        Event.Type = ELocalLLMEventType::Error;
        Event.RequestId = Command.RequestId;
        Event.SessionId = Command.SessionId;
        Event.SpeechToTextProvider = Command.SpeechToText.Provider;
        Event.Text = TEXT("Could not load speech-to-text provider: ") + LoadError;
        PushEvent(MoveTemp(Event));
        return;
    }

    FLocalLLMEvent Started;
    Started.Type = ELocalLLMEventType::TranscriptionStarted;
    Started.RequestId = Command.RequestId;
    Started.SessionId = Command.SessionId;
    Started.SpeechToTextProvider = Command.SpeechToText.Provider;
    PushEvent(MoveTemp(Started));

    FLocalSpeechToTextResult Result;
    FString Error;
    const auto Hints=LocalLLMAutomaticVocabulary::Hints(Command.SpeechVocabulary,Command.ActiveSpeechVocabularyTags,Command.AuthoredVocabularyCount);
    if (!SpeechToTextBackend->TranscribeWithHints(Command.Audio, Hints, Result, Error,
        [this]() { return Cancellation.IsCancelled() || bStopRequested.Load(); }))
    {
        FLocalLLMEvent Event;
        Event.Type = ELocalLLMEventType::Error;
        Event.RequestId = Command.RequestId;
        Event.SessionId = Command.SessionId;
        Event.SpeechToTextProvider = Command.SpeechToText.Provider;
        Event.Text = Error.IsEmpty() ? TEXT("Speech transcription failed") : MoveTemp(Error);
        PushEvent(MoveTemp(Event));
        return;
    }
    Result.Text.TrimStartAndEndInline();
    UE_LOG(LogLocalMultimodalLLM,Verbose,TEXT("STT vocabulary: candidates=%d applied=%d; %s"),Hints.Num(),Result.VocabularyHintsApplied,*Result.VocabularyHintStatus);
    if (Result.Text.IsEmpty())
    {
        FLocalLLMEvent Event;
        Event.Type = ELocalLLMEventType::Error;
        Event.RequestId = Command.RequestId;
        Event.SessionId = Command.SessionId;
        Event.SpeechToTextProvider = Command.SpeechToText.Provider;
        Event.Text = TEXT("Speech transcription returned no text");
        PushEvent(MoveTemp(Event));
        return;
    }

    const FLocalLLMTranscriptNormalizationResult Normalized =
        ULocalLLMSpeechVocabularyLibrary::NormalizeTranscript(
            Result.Text, Command.SpeechVocabulary, Command.ActiveSpeechVocabularyTags);
    if (Normalized.bNeedsConfirmation)
    {
        FLocalLLMEvent Ambiguous;
        Ambiguous.Type = ELocalLLMEventType::TranscriptAmbiguous;
        Ambiguous.RequestId = Command.RequestId;
        Ambiguous.SessionId = Command.SessionId;
        Ambiguous.SpeechToTextProvider = Command.SpeechToText.Provider;
        Ambiguous.Text = Result.Text;
        Ambiguous.TranscriptNormalization = Normalized;
        PushEvent(MoveTemp(Ambiguous));
        return;
    }
    if (!Normalized.Corrections.IsEmpty())
    {
        FLocalLLMEvent NormalizedEvent;
        NormalizedEvent.Type = ELocalLLMEventType::TranscriptNormalized;
        NormalizedEvent.RequestId = Command.RequestId;
        NormalizedEvent.SessionId = Command.SessionId;
        NormalizedEvent.SpeechToTextProvider = Command.SpeechToText.Provider;
        NormalizedEvent.Text = Normalized.CanonicalTranscript;
        NormalizedEvent.TranscriptNormalization = Normalized;
        PushEvent(MoveTemp(NormalizedEvent));
    }

    Result.Text = Normalized.CanonicalTranscript;
    FLocalLLMEvent Completed;
    Completed.Type = bSubmitText ? ELocalLLMEventType::TranscriptionCompleted : ELocalLLMEventType::TranscriptionPartial;
    Completed.RequestId = Command.RequestId;
    Completed.SessionId = Command.SessionId;
    Completed.SpeechToTextProvider = Command.SpeechToText.Provider;
    Completed.Text = Result.Text;
    Completed.TranscriptNormalization = Normalized;
    PushEvent(MoveTemp(Completed));

    if (!bSubmitText) return;

    const FString PlayerText = Command.Text.IsEmpty()
        ? Result.Text
        : FString::Printf(TEXT("%s\n\n[Player speech transcript]\n%s"), *Command.Text, *Result.Text);
    Backend->SubmitText(Command.SessionId, PlayerText, Command.RequestId);
}

bool FLocalLLMInferenceWorker::EnsureSpeechToTextLoaded(
    const FLocalLLMSpeechToTextConfig& Config, FString& OutError)
{
    const bool bProviderChanged = !ActiveSpeechToTextConfig.SameRuntime(Config);
    if (SpeechToTextBackend && !bProviderChanged) return true;

    if (SpeechToTextBackend) SpeechToTextBackend->Unload();
    SpeechToTextBackend = FLocalSpeechToTextBackendRegistry::Create(Config.Provider);
    ActiveSpeechToTextProvider = Config.Provider;
    ActiveSpeechToTextModelPath = Config.ModelPath;
    if (!SpeechToTextBackend)
    {
        OutError = FString::Printf(TEXT("Speech-to-text provider '%s' is not installed"),
            *Config.Provider.ToString());
        return false;
    }
    if (!SpeechToTextBackend->Load(Config, OutError))
    {
        SpeechToTextBackend.Reset();
        return false;
    }
    ActiveSpeechToTextConfig=Config;
    return true;
}

void FLocalLLMInferenceWorker::ProcessSpeechToTextPreload(FLocalLLMCommand&& Command)
{
    FLocalLLMEvent Event;
    Event.RequestId = Command.RequestId;
    Event.SpeechToTextProvider = Command.SpeechToText.Provider;
    FString Error;
    if (Command.SpeechToText.IsEnabled() && EnsureSpeechToTextLoaded(Command.SpeechToText, Error))
    {
        Event.Type = ELocalLLMEventType::SpeechToTextReady;
        Event.Text = FString::Printf(TEXT("Speech-to-text provider '%s' ready"),
            *Command.SpeechToText.Provider.ToString());
    }
    else
    {
        Event.Type = ELocalLLMEventType::Error;
        Event.Text = Error.IsEmpty() ? TEXT("No speech-to-text provider is configured")
            : TEXT("Could not preload speech-to-text provider: ") + Error;
    }
    PushEvent(MoveTemp(Event));
}

void FLocalLLMInferenceWorker::PushEvent(FLocalLLMEvent&& Event) { Events.Enqueue(MoveTemp(Event)); }

void FLocalLLMInferenceWorker::ProcessSpeakerEmbedding(FLocalLLMCommand&& Command, const bool bCreateProfile)
{
    const bool bProviderChanged = ActiveSpeakerEmbeddingProvider != Command.SpeakerVerification.Provider ||
        ActiveSpeakerEmbeddingModelPath != Command.SpeakerVerification.ModelPath;
    if (!SpeakerEmbeddingBackend || bProviderChanged)
    {
        if (SpeakerEmbeddingBackend) SpeakerEmbeddingBackend->Unload();
        SpeakerEmbeddingBackend = FLocalSpeakerEmbeddingBackendRegistry::Create(Command.SpeakerVerification.Provider);
        ActiveSpeakerEmbeddingProvider = Command.SpeakerVerification.Provider;
        ActiveSpeakerEmbeddingModelPath = Command.SpeakerVerification.ModelPath;
        if (!SpeakerEmbeddingBackend)
        {
            FLocalLLMEvent Error;
            Error.Type = ELocalLLMEventType::Error;
            Error.RequestId = Command.RequestId;
            Error.SessionId = Command.SessionId;
            Error.Text = FString::Printf(TEXT("Speaker embedding provider '%s' is not installed"), *Command.SpeakerVerification.Provider.ToString());
            PushEvent(MoveTemp(Error));
            return;
        }
        FString LoadError;
        if (!SpeakerEmbeddingBackend->Load(Command.SpeakerVerification, LoadError))
        {
            SpeakerEmbeddingBackend.Reset();
            FLocalLLMEvent Error;
            Error.Type = ELocalLLMEventType::Error;
            Error.RequestId = Command.RequestId;
            Error.SessionId = Command.SessionId;
            Error.Text = TEXT("Could not load speaker embedding provider: ") + LoadError;
            PushEvent(MoveTemp(Error));
            return;
        }
    }

    TArray<float> Embedding;
    FString ExtractionError;
    if (!SpeakerEmbeddingBackend->ExtractEmbedding(Command.Audio, Embedding, ExtractionError,
        [this]() { return Cancellation.IsCancelled() || bStopRequested.Load(); }))
    {
        FLocalLLMEvent Error;
        Error.Type = ELocalLLMEventType::Error;
        Error.RequestId = Command.RequestId;
        Error.SessionId = Command.SessionId;
        Error.Text = ExtractionError.IsEmpty() ? TEXT("Speaker embedding extraction failed") : MoveTemp(ExtractionError);
        PushEvent(MoveTemp(Error));
        return;
    }

    FLocalLLMEvent Event;
    Event.RequestId = Command.RequestId;
    Event.SessionId = Command.SessionId;
    if (bCreateProfile)
    {
        Event.Type = ELocalLLMEventType::SpeakerProfileCreated;
        Event.SpeakerProfile = Command.SpeakerProfile;
        Event.SpeakerProfile.Provider = Command.SpeakerVerification.Provider;
        Event.SpeakerProfile.ModelId = SpeakerEmbeddingBackend->GetModelId();
        Event.SpeakerProfile.Embedding = MoveTemp(Embedding);
        Event.bSpeakerAccepted = true;
        Event.Text = TEXT("Player speaker profile created");
    }
    else
    {
        Event.Type = ELocalLLMEventType::SpeakerVerificationCompleted;
        if (Command.SpeakerProfile.Provider != Command.SpeakerVerification.Provider ||
            Command.SpeakerProfile.ModelId != SpeakerEmbeddingBackend->GetModelId() ||
            Command.SpeakerProfile.Embedding.Num() != Embedding.Num())
        {
            Event.SpeakerSimilarity = -1.0f;
            Event.bSpeakerAccepted = false;
            Event.Text = TEXT("Speaker profile was created with a different embedding model");
        }
        else
        {
            double Similarity = 0.0;
            for (int32 Index = 0; Index < Embedding.Num(); ++Index)
                Similarity += static_cast<double>(Embedding[Index]) * Command.SpeakerProfile.Embedding[Index];
            Event.SpeakerSimilarity = static_cast<float>(Similarity);
            Event.bSpeakerAccepted = Event.SpeakerSimilarity >= Command.SpeakerVerification.SimilarityThreshold;
            Event.Text = FString::Printf(TEXT("Speaker similarity %.3f (threshold %.3f)"),
                Event.SpeakerSimilarity, Command.SpeakerVerification.SimilarityThreshold);
        }
    }
    PushEvent(MoveTemp(Event));
}
