// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Speech/SherpaOnnxSpeechToTextBackend.h"
#include "ILocalTextToSpeechBackend.h"
#include "Speech/LocalLLMSpeechTextUtils.h"
#include "LocalMultimodalLLMModule.h"

#if LOCAL_MULTIMODAL_LLM_WITH_SHERPA

#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/CriticalSection.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"
#include "Misc/ScopeLock.h"
#include "sherpa-onnx/c-api/c-api.h"

#include <string>

namespace
{
FString ResolveConfiguredPath(const FString& ConfiguredPath)
{
    static const FString PluginPrefix = TEXT("Plugin:/");
    if (ConfiguredPath.StartsWith(PluginPrefix, ESearchCase::IgnoreCase))
    {
        const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("LocalMultimodalLLM"));
        if (!Plugin.IsValid()) return {};
        return FPaths::ConvertRelativePathToFull(
            FPaths::Combine(Plugin->GetBaseDir(), ConfiguredPath.RightChop(PluginPrefix.Len())));
    }

    if (!FPaths::IsRelative(ConfiguredPath)) return FPaths::ConvertRelativePathToFull(ConfiguredPath);
    const FString ProjectRoot = FPaths::ConvertRelativePathToFull(
        FPlatformProcess::BaseDir(), FPaths::ProjectDir());
    const FString ProjectCandidate = FPaths::ConvertRelativePathToFull(FPaths::Combine(ProjectRoot, ConfiguredPath));
    if (IFileManager::Get().DirectoryExists(*ProjectCandidate) || FPaths::FileExists(ProjectCandidate))
    {
        return ProjectCandidate;
    }
    if (const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("LocalMultimodalLLM")); Plugin.IsValid())
    {
        const FString PluginCandidate = FPaths::ConvertRelativePathToFull(
            FPaths::Combine(Plugin->GetBaseDir(), ConfiguredPath));
        if (IFileManager::Get().DirectoryExists(*PluginCandidate) || FPaths::FileExists(PluginCandidate))
        {
            return PluginCandidate;
        }
    }
    return ProjectCandidate;
}

bool ResolveRequiredFile(const FString& Directory, const TCHAR* Name, FString& OutPath)
{
    OutPath = FPaths::ConvertRelativePathToFull(FPaths::Combine(Directory, Name));
    return FPaths::FileExists(OutPath);
}

TArray<float> ResampleMono(const float* Samples, const int32 NumSamples, const int32 InputRate, const int32 OutputRate)
{
    if (!Samples || NumSamples <= 0 || InputRate <= 0 || OutputRate <= 0) return {};
    if (InputRate == OutputRate)
    {
        TArray<float> Copy;
        Copy.Append(Samples, NumSamples);
        return Copy;
    }

    const int32 OutputSamples = FMath::Max(1,
        FMath::RoundToInt(static_cast<double>(NumSamples) * OutputRate / InputRate));
    TArray<float> Result;
    Result.SetNumUninitialized(OutputSamples);
    const double Scale = static_cast<double>(InputRate) / OutputRate;
    for (int32 Index = 0; Index < OutputSamples; ++Index)
    {
        const double Source = Index * Scale;
        const int32 A = FMath::Clamp(FMath::FloorToInt(Source), 0, NumSamples - 1);
        const int32 B = FMath::Min(A + 1, NumSamples - 1);
        Result[Index] = FMath::Lerp(Samples[A], Samples[B], static_cast<float>(Source - A));
    }
    return Result;
}

void ApplyEdgeFade(TArray<float>& Samples, const int32 SampleRate, const int32 FadeMilliseconds,
    const bool bFadeIn, const bool bFadeOut)
{
    if (Samples.IsEmpty() || SampleRate <= 0 || FadeMilliseconds <= 0) return;
    const int32 FadeSamples = FMath::Min(
        FMath::Max(1, SampleRate * FadeMilliseconds / 1000), Samples.Num() / 2);
    for (int32 Index = 0; Index < FadeSamples; ++Index)
    {
        const float Gain = static_cast<float>(Index) / FMath::Max(1, FadeSamples);
        if (bFadeIn) Samples[Index] *= Gain;
        if (bFadeOut) Samples[Samples.Num() - 1 - Index] *= Gain;
    }
}

struct FPocketStreamingContext
{
    const FLocalTextToSpeechCancelCheck* IsCancelled = nullptr;
    const FLocalTextToSpeechChunkCallback* OnChunk = nullptr;
    TArray<float> PendingSamples;
    int32 SampleRate = 0;
    int32 ChunkSamples = 0;
    int32 SequenceNumber = 0;
    int32 ReceivedSamples = 0;
    int32 MaximumSamples = MAX_int32;
    bool bDurationLimitReached = false;
    int32 EdgeFadeMilliseconds = 8;
    bool bEmitNativeChunks = true;

    bool IsCancellationRequested() const
    {
        return IsCancelled && *IsCancelled && (*IsCancelled)();
    }

    void EmitAvailable(const bool bFlush)
    {
        if (!OnChunk || !*OnChunk || !bEmitNativeChunks || ChunkSamples <= 0) return;
        // Retain one chunk during generation so the true final chunk can receive a fade-out
        // before playback. This costs one chunk of latency (20 ms in the demo) and prevents
        // Pocket boundary transients from becoming audible clicks or short "tsch" artifacts.
        while (!IsCancellationRequested() && ((!bFlush && PendingSamples.Num() >= ChunkSamples * 2) ||
            (bFlush && !PendingSamples.IsEmpty())))
        {
            const int32 Count = bFlush ? FMath::Min(ChunkSamples, PendingSamples.Num()) : ChunkSamples;
            const bool bFirstChunk = SequenceNumber == 0;
            const bool bLastChunk = bFlush && PendingSamples.Num() == Count;
            FLocalLLMAudioChunk Chunk;
            Chunk.SampleRate = SampleRate;
            Chunk.NumChannels = 1;
            Chunk.SequenceNumber = SequenceNumber++;
            Chunk.Samples.Append(PendingSamples.GetData(), Count);
            PendingSamples.RemoveAt(0, Count, EAllowShrinking::No);
            ApplyEdgeFade(Chunk.Samples, SampleRate, EdgeFadeMilliseconds,
                bFirstChunk, bLastChunk);
            (*OnChunk)(Chunk);
        }
    }
};

int32 PocketProgressCallback(const float* Samples, const int32 NumSamples, float, void* UserData)
{
    FPocketStreamingContext* Context = static_cast<FPocketStreamingContext*>(UserData);
    if (!Context || Context->IsCancellationRequested()) return 0;
    if (Samples && NumSamples > 0)
    {
        if(NumSamples>Context->MaximumSamples-Context->ReceivedSamples)
        {
            Context->bDurationLimitReached=true;
            return 0;
        }
        Context->ReceivedSamples += NumSamples;
        if (Context->bEmitNativeChunks)
        {
            Context->PendingSamples.Append(Samples, NumSamples);
            Context->EmitAvailable(false);
        }
    }
    return Context->IsCancellationRequested() ? 0 : 1;
}

void EmitCompleteChunks(const TArray<float>& Samples, const int32 SampleRate, const int32 ChunkMilliseconds,
    const FLocalTextToSpeechChunkCallback& OnChunk)
{
    if (!OnChunk || Samples.IsEmpty() || SampleRate <= 0) return;
    const int32 ChunkSamples = FMath::Max(1, SampleRate * FMath::Max(20, ChunkMilliseconds) / 1000);
    int32 Sequence = 0;
    for (int32 Offset = 0; Offset < Samples.Num(); Offset += ChunkSamples)
    {
        FLocalLLMAudioChunk Chunk;
        Chunk.SampleRate = SampleRate;
        Chunk.NumChannels = 1;
        Chunk.SequenceNumber = Sequence++;
        Chunk.Samples.Append(Samples.GetData() + Offset, FMath::Min(ChunkSamples, Samples.Num() - Offset));
        OnChunk(Chunk);
    }
}

struct FPocketReferenceVoice
{
    TArray<float> Samples;
    int32 SampleRate = 0;
};

/** One heavyweight Pocket model shared by every component using the same model/thread configuration. */
struct FPocketSharedRuntime
{
    ~FPocketSharedRuntime()
    {
        if (Tts) SherpaOnnxDestroyOfflineTts(Tts);
    }

    const SherpaOnnxOfflineTts* Tts = nullptr;
    int32 NativeSampleRate = 0;
    FCriticalSection SynthesisMutex;
    TMap<FString, FPocketReferenceVoice> ReferenceVoices;
    std::string LmFlowUtf8;
    std::string LmMainUtf8;
    std::string EncoderUtf8;
    std::string DecoderUtf8;
    std::string TextConditionerUtf8;
    std::string VocabUtf8;
    std::string TokenScoresUtf8;
};

FCriticalSection GPocketRuntimeRegistryMutex;
TMap<FString, TWeakPtr<FPocketSharedRuntime, ESPMode::ThreadSafe>> GPocketRuntimes;

TSharedPtr<FPocketSharedRuntime, ESPMode::ThreadSafe> AcquirePocketRuntime(
    const FString& Directory, const FString& LmFlow, const FString& LmMain,
    const FString& Encoder, const FString& Decoder, const FString& TextConditioner,
    const FString& Vocab, const FString& TokenScores,
    const FLocalLLMTextToSpeechConfig& Config, FString& OutError)
{
    const int32 Threads = Config.Threads > 0 ? Config.Threads : 2;
    const FString RuntimeKey = FString::Printf(TEXT("%s|threads=%d"), *Directory.ToLower(), Threads);
    FScopeLock RegistryLock(&GPocketRuntimeRegistryMutex);
    if (TWeakPtr<FPocketSharedRuntime, ESPMode::ThreadSafe>* Existing = GPocketRuntimes.Find(RuntimeKey))
    {
        if (TSharedPtr<FPocketSharedRuntime, ESPMode::ThreadSafe> Pinned = Existing->Pin()) return Pinned;
        GPocketRuntimes.Remove(RuntimeKey);
    }

    TSharedPtr<FPocketSharedRuntime, ESPMode::ThreadSafe> Runtime =
        MakeShared<FPocketSharedRuntime, ESPMode::ThreadSafe>();
    Runtime->LmFlowUtf8 = TCHAR_TO_UTF8(*LmFlow);
    Runtime->LmMainUtf8 = TCHAR_TO_UTF8(*LmMain);
    Runtime->EncoderUtf8 = TCHAR_TO_UTF8(*Encoder);
    Runtime->DecoderUtf8 = TCHAR_TO_UTF8(*Decoder);
    Runtime->TextConditionerUtf8 = TCHAR_TO_UTF8(*TextConditioner);
    Runtime->VocabUtf8 = TCHAR_TO_UTF8(*Vocab);
    Runtime->TokenScoresUtf8 = TCHAR_TO_UTF8(*TokenScores);

    SherpaOnnxOfflineTtsConfig TtsConfig{};
    TtsConfig.model.pocket.lm_flow = Runtime->LmFlowUtf8.c_str();
    TtsConfig.model.pocket.lm_main = Runtime->LmMainUtf8.c_str();
    TtsConfig.model.pocket.encoder = Runtime->EncoderUtf8.c_str();
    TtsConfig.model.pocket.decoder = Runtime->DecoderUtf8.c_str();
    TtsConfig.model.pocket.text_conditioner = Runtime->TextConditionerUtf8.c_str();
    TtsConfig.model.pocket.vocab_json = Runtime->VocabUtf8.c_str();
    TtsConfig.model.pocket.token_scores_json = Runtime->TokenScoresUtf8.c_str();
    TtsConfig.model.pocket.voice_embedding_cache_capacity = 16;
    TtsConfig.model.num_threads = Threads;
    TtsConfig.model.debug = 0;
    TtsConfig.model.provider = "cpu";
    TtsConfig.max_num_sentences = 1;
    TtsConfig.silence_scale = 0.2f;
    Runtime->Tts = SherpaOnnxCreateOfflineTts(&TtsConfig);
    if (!Runtime->Tts)
    {
        OutError = TEXT("sherpa-onnx could not create Pocket TTS; verify that the model files match the packaged runtime");
        return {};
    }
    Runtime->NativeSampleRate = SherpaOnnxOfflineTtsSampleRate(Runtime->Tts);
    if (Runtime->NativeSampleRate <= 0)
    {
        OutError = TEXT("Pocket TTS reported an invalid output sample rate");
        return {};
    }
    GPocketRuntimes.Add(RuntimeKey, Runtime);
    return Runtime;
}

bool ResolvePocketReference(FPocketSharedRuntime& Runtime, const FString& ConfiguredPath,
    FPocketReferenceVoice*& OutVoice, FString& OutError)
{
    const FString ReferencePath = ResolveConfiguredPath(ConfiguredPath);
    if (!FPaths::FileExists(ReferencePath))
    {
        OutError = FString::Printf(TEXT("Pocket TTS reference WAV does not exist: %s"), *ReferencePath);
        return false;
    }
    const FString CacheKey = ReferencePath.ToLower();
    if (FPocketReferenceVoice* Cached = Runtime.ReferenceVoices.Find(CacheKey))
    {
        OutVoice = Cached;
        return true;
    }
    const std::string ReferenceUtf8 = TCHAR_TO_UTF8(*ReferencePath);
    const SherpaOnnxWave* Wave = SherpaOnnxReadWave(ReferenceUtf8.c_str());
    if (!Wave || !Wave->samples || Wave->num_samples <= 0 || Wave->sample_rate <= 0)
    {
        if (Wave) SherpaOnnxFreeWave(Wave);
        OutError = TEXT("Pocket TTS could not decode the reference WAV; use a mono 16-bit PCM WAV file");
        return false;
    }
    FPocketReferenceVoice& Voice = Runtime.ReferenceVoices.Add(CacheKey);
    Voice.Samples.Append(Wave->samples, Wave->num_samples);
    Voice.SampleRate = Wave->sample_rate;
    SherpaOnnxFreeWave(Wave);
    OutVoice = &Voice;
    return true;
}

class FSherpaOnnxPocketTextToSpeechBackend final : public ILocalTextToSpeechBackend
{
public:
    virtual ~FSherpaOnnxPocketTextToSpeechBackend() override { Unload(); }

    virtual bool Load(const FLocalLLMTextToSpeechConfig& InConfig, FString& OutError) override
    {
        Unload();
        if (!EnsureSherpaOnnxRuntimeLoaded())
        {
            OutError = TEXT("Could not load the packaged sherpa-onnx or ONNX Runtime DLLs");
            return false;
        }
        if (InConfig.bUseGpu)
        {
            UE_LOG(LogLocalMultimodalLLM, Warning,
                TEXT("The packaged Pocket TTS provider is CPU-only; ignoring Use GPU and continuing on CPU"));
        }

        FString Directory = InConfig.ModelPath;
        if (Directory.IsEmpty())
        {
            OutError = TEXT("Pocket TTS ModelPath must point to the extracted sherpa-onnx Pocket model directory");
            return false;
        }
        Directory = ResolveConfiguredPath(Directory);
        if (!IFileManager::Get().DirectoryExists(*Directory))
        {
            OutError = FString::Printf(TEXT("Pocket TTS model directory does not exist: %s"), *Directory);
            return false;
        }

        FString LmFlow, LmMain, Encoder, Decoder, TextConditioner, Vocab, TokenScores;
        if (!ResolveRequiredFile(Directory, TEXT("lm_flow.int8.onnx"), LmFlow) ||
            !ResolveRequiredFile(Directory, TEXT("lm_main.int8.onnx"), LmMain) ||
            !ResolveRequiredFile(Directory, TEXT("encoder.onnx"), Encoder) ||
            !ResolveRequiredFile(Directory, TEXT("decoder.int8.onnx"), Decoder) ||
            !ResolveRequiredFile(Directory, TEXT("text_conditioner.onnx"), TextConditioner) ||
            !ResolveRequiredFile(Directory, TEXT("vocab.json"), Vocab) ||
            !ResolveRequiredFile(Directory, TEXT("token_scores.json"), TokenScores))
        {
            OutError = TEXT("Pocket TTS directory is missing one or more required ONNX, vocab.json, or token_scores.json files");
            return false;
        }

        Runtime = AcquirePocketRuntime(Directory, LmFlow, LmMain, Encoder, Decoder,
            TextConditioner, Vocab, TokenScores, InConfig, OutError);
        if (!Runtime.IsValid()) return false;
        Config = InConfig;
        return true;
    }

    virtual void Unload() override
    {
        Runtime.Reset();
    }

    virtual bool Synthesize(const FLocalLLMTextToSpeechRequest& Request, FLocalTextToSpeechResult& OutResult,
        FString& OutError, const FLocalTextToSpeechCancelCheck& IsCancelled,
        const FLocalTextToSpeechChunkCallback& OnChunk) override
    {
        if (!Runtime.IsValid() || !Runtime->Tts)
        {
            OutError = TEXT("Pocket TTS is not loaded");
            return false;
        }
        const FString Text = LocalLLMSpeechTextUtils::PreparePocketSynthesisText(Request.Text);
        if (Text.IsEmpty())
        {
            OutError = TEXT("Text-to-speech input is empty");
            return false;
        }
        const FString Language = Request.Language.IsEmpty() ? Config.Language : Request.Language;
        if (!Language.IsEmpty() && !Language.StartsWith(TEXT("en"), ESearchCase::IgnoreCase))
        {
            OutError = FString::Printf(TEXT("The installed Pocket TTS model is English-only; unsupported language: %s"), *Language);
            return false;
        }
        if (IsCancelled && IsCancelled())
        {
            OutError = TEXT("Speech synthesis was cancelled");
            return false;
        }

        FScopeLock RuntimeLock(&Runtime->SynthesisMutex);
        if (IsCancelled && IsCancelled())
        {
            OutError = TEXT("Speech synthesis was cancelled");
            return false;
        }
        const FString ReferencePath = Request.SpeakerReferencePath.IsEmpty()
            ? Config.SpeakerReferencePath : Request.SpeakerReferencePath;
        if (ReferencePath.IsEmpty())
        {
            OutError = FString::Printf(TEXT("Pocket TTS voice '%s' has no reference WAV"), *Request.VoiceId);
            return false;
        }
        FPocketReferenceVoice* ReferenceVoice = nullptr;
        if (!ResolvePocketReference(*Runtime, ReferencePath, ReferenceVoice, OutError)) return false;

        const std::string TextUtf8 = TCHAR_TO_UTF8(*Text);
        const float MaxReferenceSeconds = FMath::Clamp(Config.MaxReferenceSeconds, 1.0f, 30.0f);
        const int32 MaxReferenceSamples = FMath::Min(ReferenceVoice->Samples.Num(),
            FMath::RoundToInt(MaxReferenceSeconds * ReferenceVoice->SampleRate));
        const int32 Seed = Config.Seed;
        const std::string Extra = Seed < 0
            ? std::string(TCHAR_TO_UTF8(*FString::Printf(TEXT("{\"max_reference_audio_len\":%.3f}"), MaxReferenceSeconds)))
            : std::string(TCHAR_TO_UTF8(*FString::Printf(TEXT("{\"max_reference_audio_len\":%.3f,\"seed\":%d}"), MaxReferenceSeconds, Seed)));

        SherpaOnnxGenerationConfig Generation{};
        // sherpa v1.13.2 applies ScaleSilence only to the final waveform,
        // AFTER native callbacks. Compressing it here makes final PCM shorter
        // than the already-played/face PCM and invalidates receipt clocks.
        // Preserve one timeline; inter-segment pacing belongs to the component.
        Generation.silence_scale = 1.0f;
        Generation.speed = FMath::Clamp(Request.SpeakingRate, 0.25f, 4.0f);
        Generation.sid = 0;
        Generation.reference_audio = ReferenceVoice->Samples.GetData();
        Generation.reference_audio_len = MaxReferenceSamples;
        Generation.reference_sample_rate = ReferenceVoice->SampleRate;
        Generation.num_steps = FMath::Clamp(Config.QualitySteps, 1, 16);
        Generation.extra = Extra.c_str();

        const int32 OutputRate = Config.OutputSampleRate > 0 ? Config.OutputSampleRate : Runtime->NativeSampleRate;
        FPocketStreamingContext Streaming;
        Streaming.IsCancelled = &IsCancelled;
        Streaming.OnChunk = &OnChunk;
        Streaming.SampleRate = Runtime->NativeSampleRate;
        Streaming.MaximumSamples=FMath::FloorToInt(Runtime->NativeSampleRate*FMath::Clamp(Config.MaxGeneratedSeconds,1.0f,60.0f));
        Streaming.ChunkSamples = FMath::Max(1,
            Runtime->NativeSampleRate * FMath::Max(20, Config.ChunkMilliseconds) / 1000);
        Streaming.EdgeFadeMilliseconds = 8;
        Streaming.bEmitNativeChunks = OutputRate == Runtime->NativeSampleRate;

        const SherpaOnnxGeneratedAudio* Audio = SherpaOnnxOfflineTtsGenerateWithConfig(
            Runtime->Tts, TextUtf8.c_str(), &Generation, PocketProgressCallback, &Streaming);
        if(Streaming.bDurationLimitReached||(Audio&&Audio->sample_rate>0&&
            static_cast<double>(Audio->n)/Audio->sample_rate>FMath::Clamp(Config.MaxGeneratedSeconds,1.0f,60.0f)))
        {
            if(Audio)SherpaOnnxDestroyOfflineTtsGeneratedAudio(Audio);
            OutError=FString::Printf(TEXT("Pocket speech exceeded its %.2f second audio safety budget"),Config.MaxGeneratedSeconds);
            return false;
        }
        if (IsCancelled && IsCancelled())
        {
            if (Audio) SherpaOnnxDestroyOfflineTtsGeneratedAudio(Audio);
            OutError = TEXT("Speech synthesis was cancelled");
            return false;
        }
        if (!Audio || !Audio->samples || Audio->n <= 0 || Audio->sample_rate <= 0)
        {
            if (Audio) SherpaOnnxDestroyOfflineTtsGeneratedAudio(Audio);
            OutError = TEXT("Pocket TTS did not produce audio");
            return false;
        }

        if (OutputRate == Audio->sample_rate)
        {
            OutResult.Audio.Samples.Append(Audio->samples, Audio->n);
            if (Streaming.ReceivedSamples < Audio->n)
                Streaming.PendingSamples.Append(Audio->samples + Streaming.ReceivedSamples, Audio->n - Streaming.ReceivedSamples);
            Streaming.EmitAvailable(true);
        }
        else
        {
            OutResult.Audio.Samples = ResampleMono(Audio->samples, Audio->n, Audio->sample_rate, OutputRate);
            ApplyEdgeFade(OutResult.Audio.Samples, OutputRate, 8, true, true);
            EmitCompleteChunks(OutResult.Audio.Samples, OutputRate, Config.ChunkMilliseconds, OnChunk);
        }
        if (OutputRate == Audio->sample_rate)
            ApplyEdgeFade(OutResult.Audio.Samples, OutputRate, 8, true, true);
        OutResult.Audio.SampleRate = OutputRate;
        OutResult.Audio.NumChannels = 1;
        OutResult.VoiceId = Request.VoiceId.IsEmpty() ? Config.VoiceId : Request.VoiceId;
        SherpaOnnxDestroyOfflineTtsGeneratedAudio(Audio);
        if (!OutResult.Audio.IsValid())
        {
            OutError = TEXT("Pocket TTS produced an invalid output buffer");
            return false;
        }
        return true;
    }

private:
    TSharedPtr<FPocketSharedRuntime, ESPMode::ThreadSafe> Runtime;
    FLocalLLMTextToSpeechConfig Config;
};
}

TUniquePtr<ILocalTextToSpeechBackend> CreateSherpaOnnxPocketTextToSpeechBackend()
{
    return MakeUnique<FSherpaOnnxPocketTextToSpeechBackend>();
}

#else

TUniquePtr<ILocalTextToSpeechBackend> CreateSherpaOnnxPocketTextToSpeechBackend()
{
    return nullptr;
}

#endif
