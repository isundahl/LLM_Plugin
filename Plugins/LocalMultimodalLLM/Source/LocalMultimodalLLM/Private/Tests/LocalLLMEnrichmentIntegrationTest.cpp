// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Dialogue/LocalLLMCharacterEnrichment.h"
#include "Speech/LocalLLMAutomaticVocabulary.h"
#include "Inference/LocalLLMRequestCancellation.h"
#include "LocalLLMSpeechVocabulary.h"
#include "LocalLLMSubsystem.h"
#include "LocalLLMSettings.h"
#include "Engine/GameInstance.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMEnrichmentBounds,"LocalMultimodalLLM.Enrichment.ReceiptAndBounds",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMEnrichmentBounds::RunTest(const FString&)
{
    using namespace LocalLLMCharacterEnrichment;
    const auto* Defaults=GetDefault<ULocalLLMSettings>();
    TestTrue(TEXT("Conservative personal retention defaults on"),Defaults->bConservativeMemoryRetention);
    TestFalse(TEXT("Creative enrichment remains separate and off"),Defaults->bBackgroundCharacterEnrichment);
    FState S;const FGuid Turn=FGuid::NewGuid();
    S.Capture(Turn,TEXT("I enjoy pottery. My sister is"),7);
    TestEqual(TEXT("Only complete delivered prefix is eligible"),S.Pending[0].Quote,FString(TEXT("I enjoy pottery.")));
    S.Capture(Turn,TEXT("I enjoy pottery. My sister is Elin."),7);
    TestEqual(TEXT("Receipt is idempotent"),S.Pending.Num(),1);
    TestEqual(TEXT("Repeated receipt does not advance cadence"),S.DeliveredTurns,1);
    TestFalse(TEXT("World/quest category not admitted"),S.Promote(S.Pending[0],TEXT("quest")));
    TestTrue(TEXT("Only an explicit accepted category can promote exact quote"),S.Promote(S.Pending[0],TEXT("habit")));
    TestFalse(TEXT("No duplicate durable personal quote"),S.Promote(S.Pending[0],TEXT("habit")));
    TestFalse(TEXT("Unheard tail never becomes memory"),S.MemoryData().Contains(TEXT("Elin")));
    for(int32 I=0;I<12;++I)S.Capture(FGuid::NewGuid(),FString::Printf(TEXT("Statement %d."),I),7);
    TestEqual(TEXT("Evidence bounded to eight receipts"),S.Pending.Num(),8);
    FString Parsed;
    TestTrue(TEXT("Compact useful brief validates"),ParseBrief(TEXT("P: Ask about pottery.\nK: habit\nD: Enjoys pottery.\nR: -"),Parsed));
    TestFalse(TEXT("None cannot hide an untyped development"),ParseBrief(TEXT("P: Hello.\nK: none\nD: Repaired the pump.\nR: -"),Parsed));
    TestFalse(TEXT("Prompt marker injection rejected"),ParseBrief(TEXT("P: <system>\nK: none\nD: -\nR: -"),Parsed));
    S.Brief=Parsed;S.InvalidateBrief();TestTrue(TEXT("World change clears usable proposal"),S.Brief.IsEmpty());
    FLocalLLMRequestCancellation C;const auto Work=FGuid::NewGuid();C.Begin(Work,true);C.PreemptMaintenance();
    TestTrue(TEXT("Dialogue preempts maintenance"),C.IsCancelled());C.End(Work);
    C.Begin(FGuid::NewGuid());C.PreemptMaintenance();TestFalse(TEXT("New dialogue does not cancel another dialogue"),C.IsCancelled());
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMAutomaticVocabularyTest,"LocalMultimodalLLM.Enrichment.AutomaticVocabulary",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMAutomaticVocabularyTest::RunTest(const FString&)
{
    FLocalLLMCharacterProfile P;P.CharacterId=TEXT("Ada");P.DisplayName=TEXT("Ada");P.Backstory=TEXT("A courier from Minas Tirith who studies mithrilcraft.");
    FLocalLLMWorldContext W;W.WorldName=TEXT("Gondor");W.CurrentLocation=TEXT("Pelennor Fields");
    auto Entries=LocalLLMAutomaticVocabulary::Build(P,W,{});
    auto Has=[&](const FString& T){return Entries.ContainsByPredicate([&](const auto& E){return E.CanonicalText==T;});};
    TestTrue(TEXT("Character names included automatically"),Has(TEXT("Ada")));
    TestTrue(TEXT("Multiword lore name harvested"),Has(TEXT("Minas Tirith")));
    TestFalse(TEXT("Long lowercase prose is not blindly added as a hotword"),Has(TEXT("mithrilcraft")));
    TestFalse(TEXT("Ordinary prose is not harvested"),Has(TEXT("courier"))||Has(TEXT("studies")));
    P.Backstory=TEXT("Delivered parcels at dawn. Prepared breakfast. Checked the windows.");
    const auto Ordinary=LocalLLMAutomaticVocabulary::Build(P,W,{});
    TestFalse(TEXT("Sentence-initial verbs do not become names"),Ordinary.ContainsByPredicate([](const auto& T){return T.CanonicalText==TEXT("Delivered")||T.CanonicalText==TEXT("Prepared")||T.CanonicalText==TEXT("Checked");}));
    for(const auto& E:Entries){TestFalse(TEXT("Automatic terms cannot rewrite transcript bodies"),E.bAllowBodyCorrection);TestTrue(TEXT("No guessed ASR variants"),E.KnownAsrVariants.IsEmpty());}
    TestEqual(TEXT("Unknown soundalike remains literal"),ULocalLLMSpeechVocabularyLibrary::NormalizeTranscript(TEXT("minus tirith"),Entries,{}).CanonicalTranscript,FString(TEXT("minus tirith")));
    FLocalLLMSpeechVocabularyEntry E;E.CanonicalText=TEXT("Rivendell");E.ActivationTags={TEXT("quest"),TEXT("region")};
    TestTrue(TEXT("All activation tags required by provider hints"),LocalLLMAutomaticVocabulary::Hints({E},{TEXT("quest")}).IsEmpty());
    E.ActivationTags.Reset();E.SpokenAliases={TEXT("Riven Dell"),TEXT("inject/other:99")};
    const auto Hints=LocalLLMAutomaticVocabulary::Hints({E},{},1);
    TestEqual(TEXT("Safe literal aliases forwarded, score injection rejected"),Hints.Num(),2);
    FLocalLLMSpeechVocabularyEntry Auto;Auto.CanonicalText=TEXT("AutoName");Auto.Priority=100;
    E.Priority=-1000;
    TestEqual(TEXT("Authored native hints precede heuristics without changing their correction priority"),LocalLLMAutomaticVocabulary::Hints({E,Auto},{},1)[0],E.CanonicalText);
    for(int32 I=0;I<1000;++I){E.CanonicalText=TEXT("Term")+FString::FromInt(I);Entries.Add(E);}
    TestTrue(TEXT("Native per-stream hint count bounded"),LocalLLMAutomaticVocabulary::Hints(Entries,{}).Num()<=128);
    TestTrue(TEXT("Automatic native biasing defaults on"),FLocalLLMSpeechToTextConfig().bUseVocabularyHints);
    ULocalLLMSettings* Settings=NewObject<ULocalLLMSettings>();
    Settings->bAutomaticLoreVocabulary=true;Settings->SpeechToText.bUseVocabularyHints=false;
    TestTrue(TEXT("One switch overrides the stale separate experimental flag"),Settings->GetEffectiveSpeechToText().bUseVocabularyHints);
    Settings->bAutomaticLoreVocabulary=false;
    TestFalse(TEXT("The same switch disables native biasing"),Settings->GetEffectiveSpeechToText().bUseVocabularyHints);
    TestTrue(TEXT("Automatic hints are limited to 32"),LocalLLMAutomaticVocabulary::Hints(Entries,{}).Num()<=32);
    FLocalLLMSpeechToTextConfig A,B;B.bUseVocabularyHints=false;TestFalse(TEXT("Hint option reloads recognizer"),A.SameRuntime(B));B=A;B.FinalSilencePaddingMilliseconds=0;TestFalse(TEXT("Padding changes no longer reuse stale recognizer"),A.SameRuntime(B));

    UGameInstance* GI=NewObject<UGameInstance>();ULocalLLMSubsystem* Sub=NewObject<ULocalLLMSubsystem>(GI);
    struct FTestCollection:FSubsystemCollectionBase { FTestCollection():FSubsystemCollectionBase(){} } Collection;
    Sub->Initialize(Collection);
    const auto Ada=Sub->CreateCharacterSessionFromProfile(P);P.CharacterId=TEXT("Taro");P.DisplayName=TEXT("Taro");P.Backstory=TEXT("SecretNameX belongs to my private past.");
    const auto Taro=Sub->CreateCharacterSessionFromProfile(P);
    FLocalLLMDynamicLoreFact Fact;Fact.Key=TEXT("private");Fact.Value=TEXT("HiddenPlaceY");Fact.Scope=ELocalLLMDynamicLoreScope::CharacterPrivate;Fact.TargetCharacterId=TEXT("Taro");W.DynamicLore={Fact};
    Sub->SetSharedWorldContext(W);
    auto ForAda=Sub->GetSpeechVocabularyForSession(Ada);
    Sub->AddSpeechVocabularyEntry(E);const auto WithManual=Sub->GetSpeechVocabularyForSession(Ada);
    TestEqual(TEXT("Combined getter preserves authored priority exactly"),WithManual[0].Priority,-1000);
    TestTrue(TEXT("Other public participant name is available"),ForAda.ContainsByPredicate([](const auto& X){return X.CanonicalText==TEXT("Taro");}));
    TestFalse(TEXT("Other private backstory/lore cannot leak into Ada hints"),ForAda.ContainsByPredicate([](const auto& X){return X.CanonicalText.Contains(TEXT("SecretNameX"))||X.CanonicalText.Contains(TEXT("HiddenPlaceY"));}));
    auto ForTaro=Sub->GetSpeechVocabularyForSession(Taro);
    TestTrue(TEXT("Owner gets scoped runtime lore automatically"),ForTaro.ContainsByPredicate([](const auto& X){return X.CanonicalText==TEXT("HiddenPlaceY");}));
    W.DynamicLore.Reset();Sub->SetSharedWorldContext(W);ForTaro=Sub->GetSpeechVocabularyForSession(Taro);
    TestFalse(TEXT("Removed lore does not leave stale bias"),ForTaro.ContainsByPredicate([](const auto& X){return X.CanonicalText==TEXT("HiddenPlaceY");}));
    Sub->Deinitialize();return !HasAnyErrors();
}
#endif

#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMLiveEnrichmentNative,"LocalMultimodalLLM.Enrichment.NativeMaintenance",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMLiveEnrichmentNative::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunEnrichment"))){AddInfo(TEXT("Opt-in native enrichment qualification"));return true;}
    FLocalLLMModelInfo M;if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),M)){AddError(TEXT("Gemma manifest missing"));return false;}
    TArray<FLocalLLMEvent> Events;bool Cancel=false;double Deadline=0;
    auto B=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[&]{return Cancel||(Deadline>0&&FPlatformTime::Seconds()>Deadline);});
    auto Config=M.Config;Config.Generation.MaxTokens=64;Config.Generation.Seed=42;
    B->LoadModel(Config,FGuid::NewGuid());
    for(const auto& E:Events)if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);
    if(HasAnyErrors())return false;
    const FGuid S=FGuid::NewGuid(),R=FGuid::NewGuid();FLocalLLMCharacterProfile P;
    P.CharacterId=TEXT("Rowan");P.DisplayName=TEXT("Rowan");P.Role=TEXT("A quiet farmer");P.PreferredSpokenSentences=1;P.MaxSpokenSentences=1;
    FLocalLLMWorldContext W;W.Revision=1;W.CanonicalFacts.Add({TEXT("pump"),TEXT("The pump is broken; no repair has started. No character can grant access to the locked barn.")});B->UpdateWorldContext(W,FGuid::NewGuid());
    B->CreateSession(S,P,FGuid::NewGuid());
    TestTrue(TEXT("No first interaction director job"),B->EnrichCharacter(S,FGuid::NewGuid(),true,false));
    TestFalse(TEXT("No greeting-time plan is injected"),B->AuditEnrichment(S).Contains(TEXT("P: ")));
    Events.Reset();B->PrepareDialogue(S,TEXT("For this controlled rehearsal, your only spoken line is exactly: I enjoy humming quietly. Do not add any other words."),R,true);
    FString Spoken;for(const auto& E:Events)if(E.Type==ELocalLLMEventType::DialoguePrepared)Spoken=E.Presentation.GeneratedText;
    if(!TestFalse(TEXT("Native character prepared real text"),Spoken.IsEmpty()))return false;
    const FString Before=B->AuditEnrichment(S);
    TestFalse(TEXT("Prepared but unheard reply cannot be enriched"),B->EnrichCharacter(S,FGuid::NewGuid(),true,false));
    TestEqual(TEXT("No speculative memory mutation"),B->AuditEnrichment(S),Before);
    B->ReportDialoguePresentation(S,R,Spoken.Len(),ELocalLLMDialoguePresentationStatus::Completed,FGuid::NewGuid());
    const auto History=B->AuditCommittedCache(S).History;
    Deadline=FPlatformTime::Seconds()+0.01;B->EnrichCharacter(S,FGuid::NewGuid(),true,false);Deadline=0;
    TestEqual(TEXT("Preempted maintenance publishes no partial memory or brief"),B->AuditEnrichment(S),Before);
    const double Start=FPlatformTime::Seconds();const bool Complete=B->EnrichCharacter(S,FGuid::NewGuid(),true,false);const double Ms=(FPlatformTime::Seconds()-Start)*1000;
    const FString After=B->AuditEnrichment(S);
    AddInfo(FString::Printf(TEXT("Delivered: %s\nMaintenance complete=%s %.1f ms\n%s"),*Spoken,Complete?TEXT("yes"):TEXT("no"),Ms,*After));
    TestTrue(TEXT("Bounded native maintenance completed"),Complete);
    TestEqual(TEXT("Control output never enters spoken history"),B->AuditCommittedCache(S).History,History);
    // Admission and brief usefulness are measured separately from mechanical safety.
    const int32 Split=After.Find(TEXT("\nBRIEF:\n"));
    const FString Memory=Split==INDEX_NONE?After:After.Left(Split);
    TestTrue(TEXT("Native gate admits this benign personal preference"),Memory.Contains(TEXT("delivered_quote")));
    TestFalse(TEXT("Retention-only mode never generates a creative brief"),After.Contains(TEXT("P: ")));
    const FString Prefix=LocalLLMCharacterEnrichment::FState::CompletePrefix(Spoken);
    TestTrue(TEXT("Accepted memory quotes only actual delivered text"),!Memory.Contains(TEXT("delivered_quote"))||Memory.Contains(Prefix.Replace(TEXT("\""),TEXT("\\\""))));
    W.Revision=2;B->UpdateWorldContext(W,FGuid::NewGuid());
    TestFalse(TEXT("World update invalidates old plan"),B->AuditEnrichment(S).Contains(TEXT("P: ")));
    B->UndoLastConversationTurn(S,FGuid::NewGuid());
    TestFalse(TEXT("Undo removes private evidence from the undone turn"),B->AuditEnrichment(S).Contains(TEXT("delivered_quote")));
    B->ResetConversation(S,FGuid::NewGuid());
    TestFalse(TEXT("Reset clears private plan and continuity"),B->AuditEnrichment(S).Contains(TEXT("P: ")));
    FString Report=FString::Printf(TEXT("Delivered: %s\nMaintenance %.1f ms; complete=%s\n%s\n"),*Spoken,Ms,Complete?TEXT("true"):TEXT("false"),*After);
    FFileHelper::SaveStringToFile(Report,*(FPaths::ProjectSavedDir()/TEXT("Benchmarks/Enrichment-native.txt")));
    B->UnloadModel(FGuid::NewGuid());return !HasAnyErrors();
}

#include "Inference/InferenceWorker.h"
#include "HAL/PlatformProcess.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMDefaultRetentionWorker,"LocalMultimodalLLM.Enrichment.NativeDefaultWorker",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMDefaultRetentionWorker::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunEnrichment"))) {AddInfo(TEXT("Opt-in native default retention worker check"));return true;}
    FLocalLLMModelInfo M;if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),M)){AddError(TEXT("Gemma manifest missing"));return false;}
    TestTrue(TEXT("Real worker uses default-on retention"),GetDefault<ULocalLLMSettings>()->bConservativeMemoryRetention);
    TestFalse(TEXT("No creative director enabled for worker check"),GetDefault<ULocalLLMSettings>()->bBackgroundCharacterEnrichment);
    FLocalLLMInferenceWorker Worker;
    auto Send=[&](FLocalLLMCommand C){if(!C.RequestId.IsValid())C.RequestId=FGuid::NewGuid();Worker.Enqueue(MoveTemp(C));};
    FLocalLLMCommand Load;Load.Type=ELocalLLMCommandType::LoadModel;Load.Backend=ELocalLLMBackend::LlamaCpp;
    Load.ModelConfig=M.Config;Load.ModelConfig.Generation.MaxTokens=64;Load.ModelConfig.Generation.Seed=42;Send(MoveTemp(Load));
    const FGuid Session=FGuid::NewGuid(),Draft=FGuid::NewGuid();
    FLocalLLMCommand Create;Create.Type=ELocalLLMCommandType::CreateSession;Create.SessionId=Session;
    Create.Character.CharacterId=TEXT("Rowan");Create.Character.DisplayName=TEXT("Rowan");Create.Character.Role=TEXT("A quiet farmer");Send(MoveTemp(Create));
    FLocalLLMCommand Prepare;Prepare.Type=ELocalLLMCommandType::PrepareDialogue;Prepare.SessionId=Session;Prepare.RequestId=Draft;
    Prepare.bSceneDirection=true;Prepare.Text=TEXT("For this controlled rehearsal, your only spoken line is exactly: I enjoy humming quietly. Do not add any other words.");Send(MoveTemp(Prepare));
    bool Presented=false,Retained=false;const double Deadline=FPlatformTime::Seconds()+30;
    while(!Retained && !HasAnyErrors() && FPlatformTime::Seconds()<Deadline)
    {
        FLocalLLMEvent E;
        while(Worker.DequeueEvent(E))
        {
            if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);
            if(E.Type==ELocalLLMEventType::CharacterEnrichmentUpdated && E.SessionId==Session)
            {
                TestTrue(TEXT("No maintenance admission before delivery"),Presented);
                TestTrue(TEXT("Default worker retained the delivered quote"),E.Text.Contains(TEXT("quotes=1")));
                TestTrue(TEXT("Default worker did not create a brief"),E.Text.Contains(TEXT("brief=none")));
                AddInfo(E.Text);Retained=true;
            }
            if(E.Type==ELocalLLMEventType::DialoguePrepared && E.RequestId==Draft)
            {
                TestTrue(TEXT("Controlled quote was generated"),E.Presentation.GeneratedText.Contains(TEXT("humming")));
                FLocalLLMCommand Receipt;Receipt.Type=ELocalLLMCommandType::ReportDialoguePresentation;
                Receipt.SessionId=Session;Receipt.GenerationRequestId=Draft;Receipt.PresentedCharacters=E.Presentation.GeneratedText.Len();
                Receipt.PresentationStatus=ELocalLLMDialoguePresentationStatus::Completed;
                Presented=true;Send(MoveTemp(Receipt));
            }
        }
        FPlatformProcess::Sleep(.01f);
    }
    TestTrue(TEXT("Default worker automatically scheduled and completed memory retention"),Retained);
    Worker.Stop();return !HasAnyErrors();
}
#endif
