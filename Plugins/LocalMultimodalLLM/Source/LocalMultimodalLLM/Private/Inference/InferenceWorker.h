// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "Inference/LocalLLMRequestCancellation.h"

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "HAL/Runnable.h"
#include "LocalLLMTypes.h"

class FRunnableThread;
class ILocalMultimodalBackend;
class ILocalSpeechToTextBackend;
class ILocalSpeakerEmbeddingBackend;

enum class ELocalLLMCommandType : uint8
{
    LoadModel,
    UnloadModel,
    CreateSession,
    UpdateSession,
    DestroySession,
    UpdateWorldContext,
    UpdateTools,
    SubmitToolResult,
    SubmitText,
    SubmitImage,
    SubmitAudio,
    TranscribeAudio,
    PreloadSpeechToText,
    CreateSpeakerProfile,
    VerifySpeaker,
    EvaluateRelationship,
    SetRelationshipRating,
    CompactConversation,
    UndoConversationTurn,
    Cancel,
    ResetConversation,
    PrepareDialogue,
    ReportDialoguePresentation,
    RecordDialogueObservation,
    RecordSharedDialogue,
    CoordinateScene,
    PrepareLookahead,
    ConfirmDialogueParent,
    RehearseScene,
    AdoptRehearsedTurn,
    DecideAmbientEncounter
};

struct FLocalLLMCommand
{
    ELocalLLMCommandType Type = ELocalLLMCommandType::SubmitText;
    ELocalLLMBackend Backend = ELocalLLMBackend::Mock;
    FGuid RequestId;
    FGuid SessionId;
    FString Text;
    FLocalLLMModelConfig ModelConfig;
    FLocalLLMImageInput Image;
    FLocalLLMAudioInput Audio;
    ELocalLLMAudioInputStrategy AudioInputStrategy = ELocalLLMAudioInputStrategy::Auto;
    FLocalLLMSpeechToTextConfig SpeechToText;
    TArray<FLocalLLMSpeechVocabularyEntry> SpeechVocabulary;
    int32 AuthoredVocabularyCount=0;
    TArray<FName> ActiveSpeechVocabularyTags;
    FLocalLLMSpeakerVerificationConfig SpeakerVerification;
    FLocalLLMSpeakerProfile SpeakerProfile;
    FLocalLLMCharacterProfile Character;
    FLocalLLMWorldContext World;
    TArray<FLocalLLMToolDefinition> Tools;
    FGuid ToolCallId;
    FName CriterionName;
    int32 RelationshipRating = 5;
    bool bApplyRelationshipChanges = true;
    bool bToolSuccess = true;
    FGuid GenerationRequestId;
    int32 PresentedCharacters = 0;
    ELocalLLMDialoguePresentationStatus PresentationStatus = ELocalLLMDialoguePresentationStatus::Presenting;
    bool bSceneDirection = false;
    bool bNpcPairOpening = false;
    FName ReplyAddressee; // Current outbound target; not an attribution on historic speech.
    FName GroupInputSpeaker; // Actual speaker of the last delivered group turn.
    FName ObservationSpeakerId;
    FGuid TranscriptEntryId;
    TArray<FGuid> ListenerSessions;
    FLocalLLMSceneRequest Scene;
    bool bPlayerSpeech = false;
    bool bBackground = false;
    bool bCanTalkInAmbientEncounter = false;
    FLocalLLMExpectedDialogueParent ExpectedParent;
    FGuid SceneBufferId;
    int32 SceneBufferTurns = 0, SceneBufferIndex = INDEX_NONE;
};

class FLocalLLMInferenceWorker final : public FRunnable
{
public:
    FLocalLLMInferenceWorker();
    virtual ~FLocalLLMInferenceWorker() override;
    void Enqueue(FLocalLLMCommand&& Command);
    bool DequeueEvent(FLocalLLMEvent& OutEvent);
    virtual uint32 Run() override;
    virtual void Stop() override;

private:
    void ProcessCommand(FLocalLLMCommand&& Command);
    void ProcessAudio(FLocalLLMCommand&& Command);
    void ProcessSpeechToTextPreload(FLocalLLMCommand&& Command);
    void ProcessTranscription(FLocalLLMCommand&& Command, bool bSubmitText);
    bool EnsureSpeechToTextLoaded(const FLocalLLMSpeechToTextConfig& Config, FString& OutError);
    void ProcessSpeakerEmbedding(FLocalLLMCommand&& Command, bool bCreateProfile);
    void PushEvent(FLocalLLMEvent&& Event);
    bool ProcessMaintenance();

    TQueue<FLocalLLMCommand, EQueueMode::Mpsc> Commands;
    TQueue<FLocalLLMCommand, EQueueMode::Mpsc> BackgroundCommands;
    TQueue<FLocalLLMEvent, EQueueMode::Spsc> Events;
    TUniquePtr<ILocalMultimodalBackend> Backend;
    TUniquePtr<ILocalSpeechToTextBackend> SpeechToTextBackend;
    TUniquePtr<ILocalSpeakerEmbeddingBackend> SpeakerEmbeddingBackend;
    ELocalLLMBackend ActiveBackend = ELocalLLMBackend::Mock;
    FName ActiveSpeechToTextProvider;
    FString ActiveSpeechToTextModelPath;
    FLocalLLMSpeechToTextConfig ActiveSpeechToTextConfig;
    FName ActiveSpeakerEmbeddingProvider;
    FString ActiveSpeakerEmbeddingModelPath;
    FRunnableThread* Thread = nullptr;
    FEvent* WakeEvent = nullptr;
    TAtomic<bool> bStopRequested = false;
    FLocalLLMRequestCancellation Cancellation;
    TAtomic<int32> CriticalQueued = 0;
    bool bBackgroundEnrichment=false;
    bool bConservativeMemoryRetention=true;
    struct FEnrichmentJob { bool bDirty=false; double LastAttempt=-10; };
    TMap<FGuid,FEnrichmentJob> EnrichmentJobs;
    TMap<FGuid, FLocalLLMCharacterProfile> SessionDefinitions;
    FLocalLLMWorldContext SharedWorld;
    bool bHasSharedWorld = false;
    TArray<FLocalLLMToolDefinition> RegisteredTools;
};
