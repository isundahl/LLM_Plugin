// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Speech/PocketNativeTextToSpeechBackend.h"
#include "Speech/SherpaOnnxSpeechToTextBackend.h"
#include "Speech/LocalLLMSpeechTextUtils.h"
#include "Speech/LocalLLMLeadingSilenceGate.h"
#include "LocalMultimodalLLMModule.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "Misc/ScopeExit.h"

#if PLATFORM_WINDOWS && LOCAL_MULTIMODAL_LLM_WITH_POCKET_NATIVE
#include "local_pocket.h"
#endif

namespace
{
FString PocketPath(const FString& Path)
{
    const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("LocalMultimodalLLM"));
    if (Path.StartsWith(TEXT("Plugin:/"), ESearchCase::IgnoreCase))
        return Plugin ? FPaths::ConvertRelativePathToFull(FPaths::Combine(Plugin->GetBaseDir(), Path.Mid(8))) : FString();
    if (!FPaths::IsRelative(Path)) return FPaths::ConvertRelativePathToFull(Path);
    const FString Project = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), Path));
    if (IFileManager::Get().DirectoryExists(*Project) || FPaths::FileExists(Project)) return Project;
    if (Plugin)
    {
        const FString Bundled = FPaths::ConvertRelativePathToFull(FPaths::Combine(Plugin->GetBaseDir(), Path));
        if (IFileManager::Get().DirectoryExists(*Bundled) || FPaths::FileExists(Bundled)) return Bundled;
    }
    return Project;
}

#if PLATFORM_WINDOWS && LOCAL_MULTIMODAL_LLM_WITH_POCKET_NATIVE
struct FPocketApi
{
    void* Dll = nullptr;
    decltype(&local_pocket_abi_version) Version = nullptr;
    decltype(&local_pocket_create) Create = nullptr;
    decltype(&local_pocket_destroy) Destroy = nullptr;
    decltype(&local_pocket_prewarm) Prewarm = nullptr;
    decltype(&local_pocket_synthesize) Synthesize = nullptr;
    bool Load(FString& Error)
    {
        static FCriticalSection Mutex;
        FScopeLock Lock(&Mutex);
        if (Synthesize) return true;
        const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("LocalMultimodalLLM"));
        if (!Plugin) { Error = TEXT("Cannot locate LocalMultimodalLLM plug-in"); return false; }
        const FString Path = FPaths::Combine(Plugin->GetBaseDir(),
            TEXT("Source/ThirdParty/PocketTts/Bin/Win64/local_pocket_tts.dll"));
        if (!Dll) Dll = FPlatformProcess::GetDllHandle(*Path);
        if (!Dll) { Error = FString::Printf(TEXT("Cannot load embedded Pocket runtime: %s"), *Path); return false; }
        Version = reinterpret_cast<decltype(Version)>(FPlatformProcess::GetDllExport(Dll, TEXT("local_pocket_abi_version")));
        Create = reinterpret_cast<decltype(Create)>(FPlatformProcess::GetDllExport(Dll, TEXT("local_pocket_create")));
        Destroy = reinterpret_cast<decltype(Destroy)>(FPlatformProcess::GetDllExport(Dll, TEXT("local_pocket_destroy")));
        Prewarm = reinterpret_cast<decltype(Prewarm)>(FPlatformProcess::GetDllExport(Dll, TEXT("local_pocket_prewarm")));
        const auto Generate = reinterpret_cast<decltype(Synthesize)>(FPlatformProcess::GetDllExport(Dll, TEXT("local_pocket_synthesize")));
        if (!Version || !Create || !Destroy || !Prewarm || !Generate || Version() != 1)
        { Error = TEXT("Embedded Pocket DLL ABI mismatch; install the matching native artifact"); return false; }
        Synthesize = Generate;
        // The Rust CPU pool owns process-lifetime worker threads. Pin this one DLL;
        // freeing it while those threads sleep would execute unmapped code.
        // Model weights/voice caches are still destroyed with the last runtime owner.
        return true;
    }
};
FPocketApi GPocketApi;
struct FPocketNativeRuntime
{
    void* Handle = nullptr;
    FCriticalSection Mutex;
    ~FPocketNativeRuntime() { if (Handle) GPocketApi.Destroy(Handle); }
};
FCriticalSection GNativeRegistryMutex;
TMap<FString, TWeakPtr<FPocketNativeRuntime, ESPMode::ThreadSafe>> GNativeRuntimes;

bool LockPocket(FPocketNativeRuntime& Runtime, const FLocalTextToSpeechCancelCheck& Cancel, FString& Error)
{
    while (!Runtime.Mutex.TryLock())
    {
        if (Cancel && Cancel()) { Error = TEXT("Speech synthesis was cancelled"); return false; }
        FPlatformProcess::SleepNoStats(0.001f);
    }
    if (Cancel && Cancel()) { Runtime.Mutex.Unlock(); Error = TEXT("Speech synthesis was cancelled"); return false; }
    return true;
}

struct FPocketPcm
{
    const FLocalTextToSpeechCancelCheck* Cancel = nullptr;
    const FLocalTextToSpeechChunkCallback* Callback = nullptr;
    TArray<float> Pending;
    TArray<float> Complete;
    FLocalLLMLeadingSilenceGate LeadingSilence;
    int32 ChunkSize = 480;
    int32 Sequence = 0;
    int32 OutputRate = 24000;
    bool Cancelled() const { return Cancel && *Cancel && (*Cancel)(); }
    void Flush(bool bFinal)
    {
        while (!Cancelled() && (bFinal ? !Pending.IsEmpty() : Pending.Num() >= ChunkSize * 2))
        {
            FLocalLLMAudioChunk Chunk;
            Chunk.SampleRate = OutputRate;
            Chunk.NumChannels = 1;
            Chunk.SequenceNumber = Sequence++;
            const int32 Count = FMath::Min(ChunkSize, Pending.Num());
            const bool bLast = bFinal && Count == Pending.Num();
            Chunk.Samples.Append(Pending.GetData(), Count);
            Pending.RemoveAt(0, Count, EAllowShrinking::No);
            const int32 Fade = FMath::Min(OutputRate * 8 / 1000, Count / 2);
            for (int32 I = 0; I < Fade; ++I)
            {
                const float Gain = static_cast<float>(I) / FMath::Max(1, Fade - 1);
                if (Chunk.SequenceNumber == 0) Chunk.Samples[I] *= Gain;
                if (bLast) Chunk.Samples[Count - 1 - I] *= Gain;
            }
            Complete.Append(Chunk.Samples);
            if (Callback && *Callback) (*Callback)(Chunk);
        }
    }
    static int32 Receive(void* User, const float* Samples, uint32 Count, uint32 Rate)
    {
        auto& Self = *static_cast<FPocketPcm*>(User);
        if (Self.Cancelled() || Rate != 24000 || Count > 24000 * 60) return 0;
        Self.LeadingSilence.Append(Samples, static_cast<int32>(Count), Self.Pending);
        Self.Flush(false);
        return Self.Cancelled() ? 0 : 1;
    }
};

class FPocketNativeBackend final : public ILocalTextToSpeechBackend
{
    FLocalLLMTextToSpeechConfig Config;
    TSharedPtr<FPocketNativeRuntime, ESPMode::ThreadSafe> Runtime;
    FString Reference(const FLocalLLMTextToSpeechRequest& Request) const
    { return PocketPath(Request.SpeakerReferencePath.IsEmpty() ? Config.SpeakerReferencePath : Request.SpeakerReferencePath); }
public:
    virtual bool Load(const FLocalLLMTextToSpeechConfig& In, FString& Error) override
    {
        Unload();
        if (!GPocketApi.Load(Error)) return false;
        const FString Directory = PocketPath(In.ModelPath);
        const int32 Threads = FMath::Clamp(In.Threads > 0 ? In.Threads : 2, 1, 16);
        const FString Key = FString::Printf(TEXT("%s|%d"), *Directory.ToLower(), Threads);
        FScopeLock RegistryLock(&GNativeRegistryMutex);
        if (auto* Existing = GNativeRuntimes.Find(Key)) Runtime = Existing->Pin();
        if (!Runtime)
        {
            auto New = MakeShared<FPocketNativeRuntime, ESPMode::ThreadSafe>();
            char Message[2048]{};
            if (GPocketApi.Create(TCHAR_TO_UTF8(*Directory), Threads, &New->Handle, Message, sizeof(Message)) != 0)
            { Error = UTF8_TO_TCHAR(Message); return false; }
            Runtime = New;
            GNativeRuntimes.Add(Key, Runtime);
            UE_LOG(LogLocalMultimodalLLM, Display, TEXT("Loaded shared Pocket 18.2M REFL INT8 CPU runtime (%d threads)"), Threads);
        }
        if (In.bUseGpu) UE_LOG(LogLocalMultimodalLLM, Warning, TEXT("Pocket 18.2M is CPU-only; ignoring Use GPU"));
        Config = In;
        return true;
    }
    virtual void Unload() override { Runtime.Reset(); }
    virtual bool PrewarmVoice(const FLocalLLMTextToSpeechRequest& Request, FString& Error,
        const FLocalTextToSpeechCancelCheck& Cancel) override
    {
        if (!Runtime) { Error = TEXT("Pocket TTS is not loaded"); return false; }
        if (!LockPocket(*Runtime, Cancel, Error)) return false;
        ON_SCOPE_EXIT { Runtime->Mutex.Unlock(); };
        char Message[2048]{};
        const bool bOk = GPocketApi.Prewarm(Runtime->Handle, TCHAR_TO_UTF8(*Reference(Request)),
            Config.MaxReferenceSeconds, Message, sizeof(Message)) == 0;
        if (!bOk) Error = UTF8_TO_TCHAR(Message);
        if (Cancel && Cancel()) { Error = TEXT("Speech synthesis was cancelled"); return false; }
        return bOk;
    }
    virtual bool Synthesize(const FLocalLLMTextToSpeechRequest& Request, FLocalTextToSpeechResult& Result,
        FString& Error, const FLocalTextToSpeechCancelCheck& Cancel, const FLocalTextToSpeechChunkCallback& Callback) override
    {
        Result = {};
        if (!Runtime) { Error = TEXT("Pocket TTS is not loaded"); return false; }
        const FString Language = Request.Language.IsEmpty() ? Config.Language : Request.Language;
        if (!Language.IsEmpty() && !Language.StartsWith(TEXT("en"), ESearchCase::IgnoreCase))
        { Error = TEXT("Pocket 18.2M currently supports English only"); return false; }
        const FString Text = LocalLLMSpeechTextUtils::PreparePocketSynthesisText(Request.Text);
        if (Text.IsEmpty()) { Error = TEXT("Text-to-speech input is empty"); return false; }
        if (!LockPocket(*Runtime, Cancel, Error)) return false;
        ON_SCOPE_EXIT { Runtime->Mutex.Unlock(); };
        // Default 24k/1x streams directly. Explicit sample-rate/rate overrides use
        // complete-buffer resampling; rate-based speed changes also alter pitch.
        const int32 Rate = Config.OutputSampleRate > 0 ? Config.OutputSampleRate : 24000;
        const float Speed = FMath::Clamp(Request.SpeakingRate, 0.25f, 4.0f);
        if (!FMath::IsFinite(Speed) || Rate < 8000 || Rate > 192000)
        { Error = TEXT("Pocket output rate must be 8000..192000 Hz and speaking rate must be finite"); return false; }
        const bool bResample = Rate != 24000 || !FMath::IsNearlyEqual(Speed, 1.0f);
        FPocketPcm Pcm;
        Pcm.Cancel = &Cancel;
        Pcm.Callback = bResample ? nullptr : &Callback;
        Pcm.ChunkSize = 24000 * FMath::Clamp(Config.ChunkMilliseconds, 20, 2000) / 1000;
        char Message[2048]{};
        if (GPocketApi.Synthesize(Runtime->Handle, TCHAR_TO_UTF8(*Text), TCHAR_TO_UTF8(*Reference(Request)),
            Config.MaxReferenceSeconds, Config.MaxGeneratedSeconds, Config.Seed,
            FPocketPcm::Receive, &Pcm, Message, sizeof(Message)) != 0)
        { Error = UTF8_TO_TCHAR(Message); return false; }
        Pcm.LeadingSilence.Finish(Pcm.Pending);
        Pcm.Flush(true);
        if (Pcm.Cancelled()) { Error = TEXT("Speech synthesis was cancelled"); return false; }
        UE_LOG(LogLocalMultimodalLLM, Verbose, TEXT("Pocket onset gate: trimmed=%.1f ms bounded_fallback=%s"),
            Pcm.LeadingSilence.GetTrimmedSamples()*1000.0/24000.0,
            Pcm.LeadingSilence.FellBack()?TEXT("yes"):TEXT("no"));
        if (bResample)
        {
            FPocketPcm Converted;
            Converted.Cancel = &Cancel;
            Converted.Callback = &Callback;
            Converted.OutputRate = Rate;
            Converted.ChunkSize = Rate * FMath::Clamp(Config.ChunkMilliseconds, 20, 2000) / 1000;
            const double Step = 24000.0 * Speed / Rate;
            const int32 Count = FMath::FloorToInt(Pcm.Complete.Num() / Step);
            if (Count > Rate * FMath::Clamp(Config.MaxGeneratedSeconds, 1.0f, 60.0f))
            { Error = TEXT("Pocket resampled speech exceeded its audio safety budget"); return false; }
            for (int32 I = 0; I < Count; ++I)
            {
                const double Source = I * Step;
                const int32 A = FMath::Min(FMath::FloorToInt(Source), Pcm.Complete.Num() - 1);
                const int32 B = FMath::Min(A + 1, Pcm.Complete.Num() - 1);
                Converted.Pending.Add(FMath::Lerp(Pcm.Complete[A], Pcm.Complete[B], static_cast<float>(Source - A)));
            }
            Converted.Flush(true);
            if (Converted.Cancelled()) { Error = TEXT("Speech synthesis was cancelled"); return false; }
            Result.Audio.Samples = MoveTemp(Converted.Complete);
        }
        else Result.Audio.Samples = MoveTemp(Pcm.Complete);
        Result.Audio.SampleRate = Rate;
        Result.Audio.NumChannels = 1;
        Result.VoiceId = Request.VoiceId.IsEmpty() ? Config.VoiceId : Request.VoiceId;
        if (!Result.Audio.IsValid()) { Error = TEXT("Pocket TTS did not produce a valid PCM buffer"); return false; }
        return true;
    }
};
#endif

class FPocketBackend final : public ILocalTextToSpeechBackend
{
    TUniquePtr<ILocalTextToSpeechBackend> Backend;
public:
    virtual bool Load(const FLocalLLMTextToSpeechConfig& Config, FString& Error) override
    {
        Unload();
        // Explicit January ONNX paths remain supported. Never mask a corrupt
        // 18.2M install by silently changing model, voice, or runtime mid-request.
        if (FPaths::FileExists(FPaths::Combine(PocketPath(Config.ModelPath), TEXT("lm_main.int8.onnx"))))
            Backend = CreateSherpaOnnxPocketTextToSpeechBackend();
        else
        {
#if PLATFORM_WINDOWS && LOCAL_MULTIMODAL_LLM_WITH_POCKET_NATIVE
            Backend = MakeUnique<FPocketNativeBackend>();
#else
            Error = TEXT("Embedded Pocket 18.2M runtime is missing; install the matching native DLL or explicitly select the legacy ONNX model");
            return false;
#endif
        }
        return Backend && Backend->Load(Config, Error);
    }
    virtual void Unload() override { if (Backend) Backend->Unload(); Backend.Reset(); }
    virtual bool PrewarmVoice(const FLocalLLMTextToSpeechRequest& R, FString& E, const FLocalTextToSpeechCancelCheck& C) override
    { if (!Backend) { E = TEXT("Pocket TTS is not loaded"); return false; } return Backend->PrewarmVoice(R, E, C); }
    virtual bool Synthesize(const FLocalLLMTextToSpeechRequest& R, FLocalTextToSpeechResult& O, FString& E,
        const FLocalTextToSpeechCancelCheck& C, const FLocalTextToSpeechChunkCallback& F) override
    { if (!Backend) { E = TEXT("Pocket TTS is not loaded"); return false; } return Backend->Synthesize(R, O, E, C, F); }
};
}
TUniquePtr<ILocalTextToSpeechBackend> CreatePocketTextToSpeechBackend() { return MakeUnique<FPocketBackend>(); }
