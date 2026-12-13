// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_POCKET_NATIVE && LOCAL_MULTIMODAL_LLM_WITH_SHERPA
#include "ILocalTextToSpeechBackend.h"
#include "ILocalSpeechToTextBackend.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMPocketOnsetSpeechTest,"LocalMultimodalLLM.Native.PocketOnsetSpeech",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMPocketOnsetSpeechTest::RunTest(const FString&)
{
    auto Tts=FLocalTextToSpeechBackendRegistry::Create(TEXT("pocket-tts"));
    auto Stt=FLocalSpeechToTextBackendRegistry::Create(TEXT("sherpa-onnx"));
    FLocalLLMTextToSpeechConfig C;C.Provider=TEXT("pocket-tts");C.ModelPath=TEXT("Models/PocketTTS/english_18m_refl_2026-10");C.Threads=2;C.ChunkMilliseconds=20;
    FLocalLLMSpeechToTextConfig S;S.Provider=TEXT("sherpa-onnx");S.ModelPath=TEXT("Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8");S.Threads=2;S.bUseVocabularyHints=false;
    FString Error;
    if(!Tts||!Stt||!Tts->Load(C,Error)||!Stt->Load(S,Error)){AddError(Error);return false;}
    const FString Dir=FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Benchmarks/PocketOnsetSpeech"));
    IFileManager::Get().MakeDirectory(*Dir,true);
    const TCHAR* Prompts[]={TEXT("Soft footsteps faded along the hallway."),TEXT("Fine, I will send the letter tomorrow."),TEXT("Here is the parcel you requested.")};
    const TCHAR* Starts[]={TEXT("Soft"),TEXT("Fine"),TEXT("Here")};
    FString Report=TEXT("Synthetic four-voice onset spot-check; unbiased Parakeet agreement, not perceptual quality or biometric validation.\n");
    for(const TCHAR* Voice:{TEXT("pocket-caro-davy"),TEXT("pocket-bill-boerst"),TEXT("pocket-peter-yearsley"),TEXT("pocket-stuart-bell")})
    for(int32 I=0;I<3;++I)
    {
        FLocalLLMTextToSpeechRequest R;R.Text=Prompts[I];R.VoiceId=Voice;
        R.SpeakerReferencePath=FString::Printf(TEXT("Plugin:/Content/LocalMultimodalLLM/Voices/%s.wav"),Voice);
        FLocalTextToSpeechResult Result;TArray<float> Stream;
        if(!Tts->Synthesize(R,Result,Error,{},[&](const FLocalLLMAudioChunk& Chunk){Stream.Append(Chunk.Samples);})) {AddError(Error);continue;}
        TestTrue(TEXT("Gated streamed/final PCM are identical"),Stream==Result.Audio.Samples);
        int32 FirstEnergy=INDEX_NONE;
        const int32 Window=Result.Audio.SampleRate/100;
        for(int32 Start=0;Start+Window<=Stream.Num();Start+=Window)
        {
            double Power=0;for(int32 N=Start;N<Start+Window;++N)Power+=double(Stream[N])*Stream[N];
            if(Power/Window>1.e-5){FirstEnergy=Start;break;} // -50 dBFS RMS
        }
        TestTrue(FString::Printf(TEXT("Reduced initial quiet (%s / %s)"),Voice,Starts[I]),FirstEnergy!=INDEX_NONE&&FirstEnergy<=Result.Audio.SampleRate*150/1000);
        AddInfo(FString::Printf(TEXT("Onset %s prompt=%d energy_ms=%.1f"),Voice,I,FirstEnergy*1000.0/Result.Audio.SampleRate));
        FLocalLLMAudioInput A;A.Samples=Result.Audio.Samples;A.SampleRate=Result.Audio.SampleRate;A.NumChannels=1;
        FLocalSpeechToTextResult Transcript;
        if(!Stt->TranscribeWithHints(A,{},Transcript,Error,{})){AddError(Error);continue;}
        TestTrue(FString::Printf(TEXT("Initial word survives (%s / %s)"),Voice,Starts[I]),Transcript.Text.StartsWith(Starts[I],ESearchCase::IgnoreCase));
        const FString Line=FString::Printf(TEXT("%s prompt=%d transcript=%s\n"),Voice,I,*Transcript.Text);Report+=Line;AddInfo(Line);
        TArray<uint8> Bytes;
        auto U16=[&](uint16 V){Bytes.Add(uint8(V));Bytes.Add(uint8(V>>8));};
        auto U32=[&](uint32 V){U16(uint16(V));U16(uint16(V>>16));};
        auto Tag=[&](const ANSICHAR* V){for(int32 N=0;N<4;++N)Bytes.Add(uint8(V[N]));};
        Tag("RIFF");U32(36+A.Samples.Num()*2);Tag("WAVE");Tag("fmt ");U32(16);U16(1);U16(1);
        U32(A.SampleRate);U32(A.SampleRate*2);U16(2);U16(16);Tag("data");U32(A.Samples.Num()*2);
        for(float Sample:A.Samples)U16(uint16(int16(FMath::RoundToInt(FMath::Clamp(Sample,-1.f,1.f)*32767.f))));
        TestTrue(TEXT("Retain listening sample"),FFileHelper::SaveArrayToFile(Bytes,*FPaths::Combine(Dir,FString::Printf(TEXT("%s-%d.wav"),Voice,I))));
    }
    FFileHelper::SaveStringToFile(Report,*FPaths::Combine(Dir,TEXT("transcripts.txt")));
    return !HasAnyErrors();
}
#endif
