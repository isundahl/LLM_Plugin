// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_POCKET_NATIVE
#include "ILocalTextToSpeechBackend.h"
#include "Speech/LocalLLMSpeechTextUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMPocketDurationTest,"LocalMultimodalLLM.Native.PocketDurationRegression",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMPocketDurationTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunPocketDuration")))
    {AddInfo(TEXT("Opt in with -LocalLLMRunPocketDuration"));return true;}
    auto Backend=FLocalTextToSpeechBackendRegistry::Create(TEXT("pocket-tts"));
    if(!TestNotNull(TEXT("Pocket registered"),Backend.Get()))return false;
    FLocalLLMTextToSpeechConfig C;C.Provider=TEXT("pocket-tts");C.Threads=2;C.ChunkMilliseconds=20;
    C.ModelPath=TEXT("Models/PocketTTS/english_18m_refl_2026-10");
    C.SpeakerReferencePath=TEXT("Plugin:/Content/LocalMultimodalLLM/Voices/pocket-bill-boerst.wav");
    const FString Original=TEXT("I will check the bridge structure now. It needs to be sound before we move the mail.");
    auto Parts=LocalLLMSpeechTextUtils::SplitQueuedSpeech(Original,C.MaxQueuedSegmentCharacters,C.PreferredQueuedSplitFraction);
    // First sentence is captured from the failing live run. The unheard second
    // sentence was not logged: this follow-up is a representative fixture, not
    // a claim to reproduce its unknown text exactly. Exercise split quote edges.
    const FString QuotedGroup=TEXT("\"Ada, starting with the westbound parcels makes sense given the quiet start to the day. Shall we check the labels before we begin sorting them?\"");
    Parts.Append(LocalLLMSpeechTextUtils::SplitQueuedSpeech(QuotedGroup,C.MaxQueuedSegmentCharacters,C.PreferredQueuedSplitFraction));
    int32 Generated=0;
    for(int32 Seed:{42,7})
    {
        C.Seed=Seed;FString Error;
        if(!Backend->Load(C,Error)){AddError(Error);return false;}
        for(const TCHAR* Voice:{TEXT("pocket-bill-boerst"),TEXT("pocket-caro-davy"),TEXT("pocket-peter-yearsley"),TEXT("pocket-stuart-bell")})
        for(const FString& Part:Parts)
        {
            FLocalLLMTextToSpeechRequest R;R.Text=Part;R.VoiceId=Voice;
            R.SpeakerReferencePath=FString::Printf(TEXT("Plugin:/Content/LocalMultimodalLLM/Voices/%s.wav"),Voice);
            FLocalTextToSpeechResult Out;int32 Streamed=0;
            const bool Ok=Backend->Synthesize(R,Out,Error,[]{return false;},[&](const FLocalLLMAudioChunk& Chunk){Streamed+=Chunk.Samples.Num();});
            TestTrue(FString::Printf(TEXT("Complete regression sentence: %s seed %d"),Voice,Seed),Ok);
            if(!Ok){AddError(Error);continue;}
            ++Generated;
            TestEqual(TEXT("No missing or duplicated PCM"),Streamed,Out.Audio.Samples.Num());
            AddInfo(FString::Printf(TEXT("Pocket duration %.2fs (%s seed %d): %s"),double(Streamed)/Out.Audio.SampleRate,Voice,Seed,*Part));
        }
    }
    TestEqual(TEXT("All four voices, two seeds and quoted/unquoted sentences completed"),Generated,32);
    // Deliberately use the direct API (no queue splitter) for a healthy slower
    // line longer than the former eight-second ceiling. Stream/final parity
    // must survive crossing that old boundary, not just short synthetic PCM.
    C.Seed=42;FString LongError;
    if(!TestTrue(TEXT("Load new duration default"),Backend->Load(C,LongError))){AddError(LongError);return false;}
    FLocalLLMTextToSpeechRequest LongRequest;
    LongRequest.Text=TEXT("Ada, I will sort the westbound letters by destination, check the labels carefully, and set the parcels on the counter before we open the station for the afternoon.");
    LongRequest.VoiceId=TEXT("pocket-bill-boerst");LongRequest.SpeakingRate=0.8f;
    FLocalTextToSpeechResult LongOut;int32 LongStreamed=0;
    const bool LongOk=Backend->Synthesize(LongRequest,LongOut,LongError,[]{return false;},[&](const FLocalLLMAudioChunk& Chunk){LongStreamed+=Chunk.Samples.Num();});
    TestTrue(TEXT("Healthy longer speech is allowed within the new cap"),LongOk);
    if(!LongOk)AddError(LongError);
    else
    {
        const double Seconds=double(LongOut.Audio.Samples.Num())/LongOut.Audio.SampleRate;
        AddInfo(FString::Printf(TEXT("Pocket extended-budget regression: %.2fs, limit %.2fs"),Seconds,C.MaxGeneratedSeconds));
        TestTrue(TEXT("Regression actually crosses the former eight-second ceiling"),Seconds>8.0);
        TestTrue(TEXT("Long speech remains inside the new finite limit"),Seconds<=C.MaxGeneratedSeconds);
        TestEqual(TEXT("Long streamed and final PCM agree"),LongStreamed,LongOut.Audio.Samples.Num());
    }
    // Deliberately undersized budget: direct/batch clients must also stop, even
    // without a component callback. This is not fixed by disabling the guard.
    C.MaxGeneratedSeconds=1.0f;FString Error;
    TestTrue(TEXT("Reload low-budget configuration"),Backend->Load(C,Error));
    FLocalLLMTextToSpeechRequest R;R.Text=Original;R.VoiceId=TEXT("pocket-bill-boerst");
    FLocalTextToSpeechResult Out;
    TestFalse(TEXT("Direct synthesis without callback cannot bypass duration safety"),Backend->Synthesize(R,Out,Error,[]{return false;},{}));
    TestTrue(TEXT("Duration failure is actionable"),Error.Contains(TEXT("safety budget")));
    C.MaxGeneratedSeconds=FLocalLLMTextToSpeechConfig().MaxGeneratedSeconds;TestTrue(TEXT("Reload after guard"),Backend->Load(C,Error));
    R.Text=TEXT("The mail is ready.");
    TestTrue(TEXT("Provider recovers after a duration stop"),Backend->Synthesize(R,Out,Error,[]{return false;},{}));
    Backend->Unload();return !HasAnyErrors();
}
#endif
