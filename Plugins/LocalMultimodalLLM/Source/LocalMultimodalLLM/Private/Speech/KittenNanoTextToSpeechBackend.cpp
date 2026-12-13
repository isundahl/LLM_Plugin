// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Speech/KittenNanoTextToSpeechBackend.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Serialization/JsonSerializer.h"
#include "Speech/LocalLLMLeadingSilenceGate.h"

#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING && LOCAL_MULTIMODAL_LLM_WITH_EXTERNAL_PROCESS_TTS
namespace
{
constexpr int32 NanoSampleRate = 24000;

bool ReadKittenReply(const FString& Path, TSharedPtr<FJsonObject>& Out)
{
    FString Json;
    return FPaths::FileExists(Path) && FFileHelper::LoadFileToString(Json, *Path) &&
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Out) && Out.IsValid();
}

bool ReadKittenStatus(const TSharedPtr<FJsonObject>& Reply, FString& Error)
{
    bool bOk = false;
    Reply->TryGetBoolField(TEXT("ok"), bOk);
    if (bOk) return true;
    if (!Reply->TryGetStringField(TEXT("error"), Error) || Error.IsEmpty())
        Error = TEXT("Kitten Nano returned no success status");
    return false;
}

struct FKittenNanoService
{
    ~FKittenNanoService()
    {
        if (!Process.IsValid()) return;
        FFileHelper::SaveStringToFile(TEXT("stop"), *FPaths::Combine(ExchangeDir, TEXT("stop")));
        const double Deadline = FPlatformTime::Seconds() + 0.25;
        while (FPlatformProcess::IsProcRunning(Process) && FPlatformTime::Seconds() < Deadline)
            FPlatformProcess::SleepNoStats(0.01f);
        if (FPlatformProcess::IsProcRunning(Process)) FPlatformProcess::TerminateProc(Process);
        FPlatformProcess::CloseProc(Process);
        IFileManager& Files = IFileManager::Get();
        Files.Delete(*FPaths::Combine(ExchangeDir, TEXT("ready.json")), false, true);
        Files.Delete(*FPaths::Combine(ExchangeDir, TEXT("stop")), false, true);
        Files.DeleteDirectory(*FPaths::Combine(ExchangeDir, TEXT("requests")), false, false);
        Files.DeleteDirectory(*FPaths::Combine(ExchangeDir, TEXT("responses")), false, false);
        Files.DeleteDirectory(*ExchangeDir, false, false);
    }

    bool Start(const FString& Model, int32 WorkerThreads, FString& Error)
    {
        ModelRoot = Model;
        Threads = WorkerThreads;
        const FString Project = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
        const FString Python = FPaths::Combine(Project, TEXT("Saved/NeuTTSBenchmark/venv/Scripts/python.exe"));
        const FString Worker = FPaths::Combine(Project, TEXT("Scripts/KittenNanoWorker.py"));
        if (!FPaths::FileExists(Python) || !FPaths::FileExists(Worker) ||
            !FPaths::FileExists(FPaths::Combine(Model, TEXT("kitten_tts_2_nano_en.onnx"))))
        {
            Error = TEXT("Kitten Nano development runtime is missing. Set ModelPath to the prepared Nano directory "
                         "and install the documented local Python/English frontend.");
            return false;
        }
        ExchangeDir = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(),
            TEXT("KittenNanoIPC"), FGuid::NewGuid().ToString(EGuidFormats::Digits)));
        IFileManager::Get().MakeDirectory(*FPaths::Combine(ExchangeDir, TEXT("requests")), true);
        IFileManager::Get().MakeDirectory(*FPaths::Combine(ExchangeDir, TEXT("responses")), true);
        const FString Args = FString::Printf(TEXT("-B \"%s\" --runtime-dir \"%s\" --model-root \"%s\" --threads %d"),
            *Worker, *ExchangeDir, *ModelRoot, Threads);
        Process = FPlatformProcess::CreateProc(*Python, *Args, true, true, true, nullptr, 0, *Project, nullptr, nullptr);
        const double Deadline = FPlatformTime::Seconds() + 60.0;
        while (Process.IsValid() && FPlatformProcess::IsProcRunning(Process) && FPlatformTime::Seconds() < Deadline)
        {
            TSharedPtr<FJsonObject> Ready;
            if (ReadKittenReply(FPaths::Combine(ExchangeDir, TEXT("ready.json")), Ready))
                return ReadKittenStatus(Ready, Error);
            FPlatformProcess::SleepNoStats(0.01f);
        }
        Error = TEXT("Kitten Nano worker failed to start or timed out");
        return false;
    }

    bool Request(const FLocalLLMTextToSpeechConfig& Config, const FLocalLLMTextToSpeechRequest& Speech,
        FLocalTextToSpeechResult* Out, FString& Error, const FLocalTextToSpeechCancelCheck& IsCancelled)
    {
        const double Deadline = FPlatformTime::Seconds() + FMath::Max(5.0f, Config.SynthesisTimeoutSeconds);
        while (!RequestMutex.TryLock())
        {
            if ((IsCancelled && IsCancelled()) || FPlatformTime::Seconds() >= Deadline)
            {
                Error = TEXT("Kitten Nano wait was cancelled or timed out");
                return false;
            }
            FPlatformProcess::SleepNoStats(0.004f);
        }
        struct FUnlock { FCriticalSection& Mutex; ~FUnlock() { Mutex.Unlock(); } } Unlock{RequestMutex};
        if (IsCancelled && IsCancelled()) return false;
        if (!FPlatformProcess::IsProcRunning(Process))
        {
            Error = TEXT("Kitten Nano worker exited; reload the provider");
            return false;
        }
        const FString Voice = (Speech.VoiceId.IsEmpty() ? Config.VoiceId : Speech.VoiceId).TrimStartAndEnd();
        const FString Language = Speech.Language.IsEmpty() ? Config.Language : Speech.Language;
        if (Voice.IsEmpty() || (!Language.IsEmpty() && !Language.Equals(TEXT("en"), ESearchCase::IgnoreCase)) ||
            !Speech.SpeakerReferencePath.IsEmpty())
        {
            Error = TEXT("Kitten Nano needs an English preset VoiceId and no reference WAV");
            return false;
        }
        const double MaxSeconds = FMath::Clamp(Config.MaxGeneratedSeconds, 1.0f, 60.0f);
        const auto Payload = MakeShared<FJsonObject>();
        Payload->SetStringField(TEXT("voice_id"), Voice);
        Payload->SetStringField(TEXT("language"), TEXT("en"));
        Payload->SetStringField(TEXT("operation"), Out ? TEXT("synthesize") : TEXT("prepare"));
        if (Out)
        {
            FString Text = Speech.Text.TrimStartAndEnd();
            for (const auto& Pair : Config.SpokenTextReplacements)
                if (!Pair.Key.IsEmpty() && !Pair.Value.IsEmpty()) Text.ReplaceInline(*Pair.Key, *Pair.Value, ESearchCase::IgnoreCase);
            if (Text.IsEmpty() || Text.Len() > 512 || !FMath::IsFinite(Speech.SpeakingRate))
            {
                Error = TEXT("Invalid or oversized Kitten Nano speech request");
                return false;
            }
            Payload->SetStringField(TEXT("text"), Text);
            Payload->SetNumberField(TEXT("speed"), FMath::Clamp(Speech.SpeakingRate, 0.25f, 4.0f));
            Payload->SetNumberField(TEXT("max_seconds"), MaxSeconds);
        }
        const FString Id = FGuid::NewGuid().ToString(EGuidFormats::Digits);
        const FString Input = FPaths::Combine(ExchangeDir, TEXT("requests"), Id + TEXT(".json"));
        const FString Response = FPaths::Combine(ExchangeDir, TEXT("responses"), Id + TEXT(".json"));
        const FString Pcm = FPaths::Combine(ExchangeDir, TEXT("responses"), Id + TEXT(".f32"));
        const FString Temp = Input + TEXT(".tmp");
        FString Json;
        if (!FJsonSerializer::Serialize(Payload, TJsonWriterFactory<>::Create(&Json)) ||
            !FFileHelper::SaveStringToFile(Json, *Temp, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM) ||
            !IFileManager::Get().Move(*Input, *Temp, false, false, false, true))
        {
            Error = TEXT("Could not queue Kitten Nano request");
            IFileManager::Get().Delete(*Temp, false, true);
            return false;
        }
        TSharedPtr<FJsonObject> Reply;
        while (!(IsCancelled && IsCancelled()) && FPlatformTime::Seconds() < Deadline &&
            FPlatformProcess::IsProcRunning(Process))
        {
            if (ReadKittenReply(Response, Reply)) break;
            FPlatformProcess::SleepNoStats(0.004f);
        }
        if (!Reply.IsValid() || (IsCancelled && IsCancelled()))
            IFileManager::Get().Delete(*Input, false, true);
        IFileManager::Get().Delete(*Response, false, true);
        bool bOk = false;
        if (!Reply.IsValid() || (IsCancelled && IsCancelled()))
            Error = TEXT("Kitten Nano worker timed out, exited, or was cancelled");
        else if (ReadKittenStatus(Reply, Error))
        {
            if (!Out) bOk = true;
            else
            {
                const int64 Bytes = IFileManager::Get().FileSize(*Pcm);
                TArray<uint8> Raw;
                if (Bytes > 0 && Bytes % sizeof(float) == 0 && Bytes <= MaxSeconds * NanoSampleRate * sizeof(float) &&
                    FFileHelper::LoadFileToArray(Raw, *Pcm) && Raw.Num() == Bytes)
                {
                    Out->Audio.SampleRate = NanoSampleRate;
                    Out->Audio.NumChannels = 1;
                    Out->Audio.Samples.SetNumUninitialized(Raw.Num() / sizeof(float));
                    FMemory::Memcpy(Out->Audio.Samples.GetData(), Raw.GetData(), Raw.Num());
                    Out->VoiceId = Voice;
                    bOk = !Out->Audio.Samples.ContainsByPredicate([](float Sample) { return !FMath::IsFinite(Sample); });
                }
                if (!bOk) Error = TEXT("Kitten Nano returned invalid or oversized audio");
            }
        }
        IFileManager::Get().Delete(*Pcm, false, true);
        return bOk;
    }

    FString ModelRoot;
    FString ExchangeDir;
    int32 Threads = 0;
    FProcHandle Process;
    FCriticalSection RequestMutex;
};

FCriticalSection KittenServiceMutex;
TWeakPtr<FKittenNanoService, ESPMode::ThreadSafe> SharedKitten;

class FKittenNanoBackend final : public ILocalTextToSpeechBackend
{
public:
    bool Load(const FLocalLLMTextToSpeechConfig& InConfig, FString& Error) override
    {
        Unload();
        if (InConfig.ModelPath.IsEmpty() || InConfig.bUseGpu ||
            (InConfig.OutputSampleRate != 0 && InConfig.OutputSampleRate != NanoSampleRate))
        {
            Error = TEXT("Kitten Nano requires a local model path, CPU mode, and native 24 kHz output");
            return false;
        }
        const FString Model = FPaths::IsRelative(InConfig.ModelPath) ?
            FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), InConfig.ModelPath) :
            FPaths::ConvertRelativePathToFull(InConfig.ModelPath);
        const int32 Threads = FMath::Clamp(InConfig.Threads, 1, 16);
        FScopeLock Lock(&KittenServiceMutex);
        Service = SharedKitten.Pin();
        if (Service && (Service->ModelRoot != Model || Service->Threads != Threads))
        {
            Error = TEXT("Active Kitten Nano components must share the same model path and thread count");
            Unload();
            return false;
        }
        if (!Service)
        {
            Service = MakeShared<FKittenNanoService, ESPMode::ThreadSafe>();
            if (!Service->Start(Model, Threads, Error)) { Unload(); return false; }
            SharedKitten = Service;
        }
        Config = InConfig;
        return true;
    }

    void Unload() override { Service.Reset(); }
    bool PrewarmVoice(const FLocalLLMTextToSpeechRequest& Speech, FString& Error,
        const FLocalTextToSpeechCancelCheck& Cancel) override
    {
        return Service && Service->Request(Config, Speech, nullptr, Error, Cancel);
    }
    bool Synthesize(const FLocalLLMTextToSpeechRequest& Speech, FLocalTextToSpeechResult& Result,
        FString& Error, const FLocalTextToSpeechCancelCheck& Cancel, const FLocalTextToSpeechChunkCallback& OnChunk) override
    {
        if (!Service || !Service->Request(Config, Speech, &Result, Error, Cancel)) return false;
        if (Cancel && Cancel()) return false;
        FLocalLLMLeadingSilenceGate Gate;
        TArray<float> Gated;
        Gate.Append(Result.Audio.Samples.GetData(), Result.Audio.Samples.Num(), Gated);
        Gate.Finish(Gated);
        Result.Audio.Samples = MoveTemp(Gated);
        if (OnChunk)
        {
            FLocalLLMAudioChunk Chunk;
            Chunk.SampleRate = NanoSampleRate;
            Chunk.NumChannels = 1;
            Chunk.Samples = Result.Audio.Samples;
            OnChunk(Chunk);
        }
        return true;
    }

private:
    TSharedPtr<FKittenNanoService, ESPMode::ThreadSafe> Service;
    FLocalLLMTextToSpeechConfig Config;
};
}
#endif

TUniquePtr<ILocalTextToSpeechBackend> CreateKittenNanoTextToSpeechBackend()
{
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING && LOCAL_MULTIMODAL_LLM_WITH_EXTERNAL_PROCESS_TTS
    return MakeUnique<FKittenNanoBackend>();
#else
    return nullptr;
#endif
}
