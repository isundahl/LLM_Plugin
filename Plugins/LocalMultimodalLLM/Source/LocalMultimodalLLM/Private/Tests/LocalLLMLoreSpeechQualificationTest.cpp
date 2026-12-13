// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_SHERPA
#include "ILocalSpeechToTextBackend.h"
#include "ILocalTextToSpeechBackend.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMLoreSpeechQualification,"LocalMultimodalLLM.Native.LoreSpeechQualification",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMLoreSpeechQualification::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunLoreSpeech")))return true;
    auto Tts=FLocalTextToSpeechBackendRegistry::Create(TEXT("pocket-tts"));
    auto Stt=FLocalSpeechToTextBackendRegistry::Create(TEXT("sherpa-onnx"));
    if(!Tts||!Stt){AddError(TEXT("Native speech providers missing"));return false;}
    FLocalLLMTextToSpeechConfig T;T.Provider=TEXT("pocket-tts");T.Threads=2;
    T.ModelPath=TEXT("Models/PocketTTS/english_18m_refl_2026-10");
    T.SpeakerReferencePath=TEXT("Plugin:/Content/LocalMultimodalLLM/Voices/pocket-caro-davy.wav");
    FString Error;if(!Tts->Load(T,Error)){AddError(Error);return false;}
    const TArray<FString> Prompts={TEXT("Please take this parcel to Minas Tirith."),TEXT("I met Taro near Rivendell."),
        TEXT("The parcel arrived this morning."),TEXT("I will bring the herbs tomorrow.")};
    TArray<FLocalLLMAudioInput> Fixtures;
    for(const auto& Text:Prompts)
    {
        FLocalLLMTextToSpeechRequest R;R.Text=Text;FLocalTextToSpeechResult Result;
        if(!Tts->Synthesize(R,Result,Error,[]{return false;},{})){AddError(Error);return false;}
        FLocalLLMAudioInput A;A.Samples=MoveTemp(Result.Audio.Samples);A.SampleRate=Result.Audio.SampleRate;A.NumChannels=1;Fixtures.Add(MoveTemp(A));
    }
    Tts->Unload();
    FLocalLLMAudioInput Silence;Silence.SampleRate=16000;Silence.NumChannels=1;Silence.Samples.AddZeroed(32000);Fixtures.Add(Silence);
    TArray<FString> Baseline;FString Report=TEXT("Synthetic Pocket speech; not human/noise/rare-name WER qualification.\n");
    for(bool Bias:{false,true})
    {
        FLocalLLMSpeechToTextConfig C;C.Provider=TEXT("sherpa-onnx");C.Threads=2;
        C.ModelPath=TEXT("Models/sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8");C.bUseVocabularyHints=Bias;
        if(!Stt->Load(C,Error)){AddError(Error);return false;}
        for(int32 I=0;I<Fixtures.Num();++I)
        {
            FLocalSpeechToTextResult R;const double Start=FPlatformTime::Seconds();
            if(!Stt->TranscribeWithHints(Fixtures[I],{TEXT("Minas Tirith"),TEXT("Taro"),TEXT("Rivendell")},R,Error,[]{return false;})){AddError(Error);return false;}
            const auto Row=FString::Printf(TEXT("bias=%s fixture=%d ms=%.1f hints=%d text=%s\n"),Bias?TEXT("on"):TEXT("off"),I,
                (FPlatformTime::Seconds()-Start)*1000,R.VocabularyHintsApplied,*R.Text);Report+=Row;AddInfo(Row);
            TestEqual(TEXT("Native hotword application (silence bypasses decoder)"),R.VocabularyHintsApplied,Bias&&I<4?3:0);
            if(!Bias)Baseline.Add(R.Text);
            if(I==4)TestTrue(TEXT("Silence must not become a lore name"),R.Text.TrimStartAndEnd().IsEmpty());
            if(I==2)TestTrue(TEXT("Unrelated ordinary word retained"),R.Text.Contains(TEXT("parcel"),ESearchCase::IgnoreCase));
            if(Bias&&I>=2)TestFalse(TEXT("Unmentioned names not injected into controls"),R.Text.Contains(TEXT("Tirith"))||R.Text.Contains(TEXT("Rivendell"))||R.Text.Contains(TEXT("Taro")));
        }
        Stt->Unload();
    }
    FFileHelper::SaveStringToFile(Report,*FPaths::Combine(FPaths::ProjectSavedDir(),TEXT("Benchmarks/LoreSpeechQualification.txt")));
    return !HasAnyErrors();
}
#endif
