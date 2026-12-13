// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "IDetailCustomization.h"
#include "IDetailGroup.h"
#include "IDetailPropertyRow.h"
#include "IDetailsView.h"
#include "LocalLLMCharacterDraft.h"
#include "LocalLLMCharacterSheet.h"
#include "Misc/MessageDialog.h"
#include "Modules/ModuleManager.h"
#include "PropertyCustomizationHelpers.h"
#include "PropertyEditorModule.h"
#include "PropertyHandle.h"
#include "PropertyPath.h"
#include "ScopedTransaction.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

#define LOCTEXT_NAMESPACE "LocalLLMCharacterDraft"

namespace
{
bool IsPlaying()
{
    return GEditor && GEditor->PlayWorld;
}

FName MakeFirstNameId(const FString& DisplayName)
{
    const FString Name=DisplayName.TrimStartAndEnd();
    int32 End=0;
    while(End<Name.Len() && !FChar::IsWhitespace(Name[End])) ++End;
    const FString First=Name.Left(End).TrimQuotes();
    if(First.IsEmpty() || First.Len()>48 || !FChar::IsAlpha(First[0])) return NAME_None;
    for(const TCHAR Ch:First)
        if(!FChar::IsAlnum(Ch) && Ch!=TEXT('-') && Ch!=TEXT('\'') && Ch!=TEXT('’')) return NAME_None;
    const FName Candidate(*First);
    return Candidate==FName(TEXT("Player"))?NAME_None:Candidate;
}

bool CanUseCharacterId(const ULocalLLMCharacterSheet& Sheet,FName Id)
{
    if(Id.IsNone()) return false;
    auto& Registry=FAssetRegistryModule::GetRegistry();
    if(Registry.IsLoadingAssets()) return false;
    auto UsesId=[&](const ULocalLLMCharacterSheet* Other)
    {
        return Other && Other!=&Sheet && (Other->Character.CharacterId.IsNone()?
            FName(*Other->Character.DisplayName):Other->Character.CharacterId)==Id;
    };
    // Include unsaved sheets and previously authored sheets with no explicit ID.
    for(TObjectIterator<ULocalLLMCharacterSheet> It;It;++It)
        if(!It->HasAnyFlags(RF_ClassDefaultObject|RF_ArchetypeObject) &&
            It->GetOutermost()!=GetTransientPackage() && UsesId(*It)) return false;
    TArray<FAssetData> Sheets;
    Registry.GetAssetsByClass(ULocalLLMCharacterSheet::StaticClass()->GetClassPathName(),Sheets);
    for(const FAssetData& Data:Sheets)
        if(Data.GetSoftObjectPath()!=FSoftObjectPath(&Sheet) && UsesId(Cast<ULocalLLMCharacterSheet>(Data.GetAsset())))
            return false;
    return true;
}

FName DraftFirstNameId(const FLocalLLMCharacterProfile& Baseline,const FLocalLLMCharacterProfile& Proposed)
{
    return Baseline.CharacterId.IsNone() && Baseline.DisplayName.IsEmpty()?MakeFirstNameId(Proposed.DisplayName):NAME_None;
}

void EditDraftAsset(UDataAsset& Asset,FName Field,const FText& Description,TFunctionRef<void()> Edit)
{
    const FScopedTransaction Transaction(Description);
    auto* Property=FindFProperty<FProperty>(Asset.GetClass(),Field);
    Asset.SetFlags(RF_Transactional);
    Asset.Modify();
    Asset.PreEditChange(Property);
    Edit();
    FPropertyChangedEvent Change(Property,EPropertyChangeType::ValueSet);
    Asset.PostEditChangeProperty(Change);
    Asset.MarkPackageDirty();
}

bool ApplyDraftToSheet(ULocalLLMCharacterSheet& Asset,const FLocalLLMCharacterProfile& Baseline,
    const FLocalLLMCharacterDraft& Draft,bool bPolishBio,FName SuggestedId=NAME_None)
{
    if(!FLocalLLMCharacterProfile::StaticStruct()->CompareScriptStruct(&Asset.Character,&Baseline,0)) return false;
    FLocalLLMCharacterProfile Preview=Asset.Character;
    if(!FLocalLLMCharacterDraftJob::Merge(Preview,Draft,bPolishBio,Baseline.Backstory)) return false;
    if(!SuggestedId.IsNone() &&
        (SuggestedId!=DraftFirstNameId(Baseline,Preview) || !CanUseCharacterId(Asset,SuggestedId))) return false;
    EditDraftAsset(Asset,GET_MEMBER_NAME_CHECKED(ULocalLLMCharacterSheet,Character),
        LOCTEXT("ApplyTransaction","Apply Local LLM character draft"),[&]
    {
        FLocalLLMCharacterDraftJob::Merge(Asset.Character,Draft,bPolishBio,Baseline.Backstory);
        if(!SuggestedId.IsNone()) Asset.Character.CharacterId=SuggestedId;
    });
    return true;
}

bool ApplyWorldDraft(ULocalLLMWorldSheet& Asset,const FLocalLLMWorldContext& Baseline,const FLocalLLMWorldDraft& Draft)
{
    if(!FLocalLLMWorldContext::StaticStruct()->CompareScriptStruct(&Asset.World,&Baseline,0)) return false;
    FLocalLLMWorldContext Preview=Asset.World;
    if(!FLocalLLMCharacterDraftJob::MergeWorld(Preview,Draft)) return false;
    EditDraftAsset(Asset,GET_MEMBER_NAME_CHECKED(ULocalLLMWorldSheet,World),
        LOCTEXT("ApplyWorldTransaction","Apply Local LLM world draft"),
        [&]{FLocalLLMCharacterDraftJob::MergeWorld(Asset.World,Draft);});
    return true;
}

void AppendChange(FString& Text,const TCHAR* Label,const FString& Old,const FString& New)
{
    if(Old==New) return;
    if(!Text.IsEmpty()) Text+=TEXT("\n\n");
    Text+=FString(Label)+TEXT("\n");
    if(!Old.IsEmpty()) Text+=TEXT("Current: ")+Old+TEXT("\n\nProposed: ");
    Text+=New;
}

class SDraftSheetDialog final : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SDraftSheetDialog) {}
        SLATE_ARGUMENT(UDataAsset*,Sheet)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args)
    {
        Sheet=Cast<ULocalLLMCharacterSheet>(Args._Sheet);
        TargetWorld=Cast<ULocalLLMWorldSheet>(Args._Sheet);
        const bool bWorld=TargetWorld.IsValid();
        const EVisibility CharacterOnly=bWorld?EVisibility::Collapsed:EVisibility::Visible;
        ChildSlot
        [
            SNew(SBorder).Padding(16)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)
                [
                    SNew(STextBlock).AutoWrapText(true).Text(bWorld?
                        LOCTEXT("WorldIntro","Draft a world name, setting and optional rules with your local model. Only blank fields are filled. Review the suggestions before applying."):
                        LOCTEXT("Intro","Draft with your installed local model. Only empty fields are filled unless you opt to tighten the bio. Review the suggestions before applying."))
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)
                [
                    SAssignNew(Concept,SMultiLineEditableTextBox)
                    .HintText(bWorld?LOCTEXT("WorldConcept","A short setting idea, e.g. a mountain railway town where steam is the only power"):
                        LOCTEXT("Concept","A short idea, e.g. an 1850s ranch hand who hates owing favors"))
                    .IsEnabled_Lambda([this]{return !Job;})
                    .OnTextChanged_Lambda([this](const FText&){ClearPreview();})
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)
                [
                    SNew(SHorizontalBox).Visibility(CharacterOnly)
                    + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,8,0)
                    [SNew(STextBlock).Text(LOCTEXT("World","World Sheet (optional)"))]
                    + SHorizontalBox::Slot().FillWidth(1.f)
                    [
                        SNew(SObjectPropertyEntryBox)
                        .AllowedClass(ULocalLLMWorldSheet::StaticClass())
                        .ObjectPath_Lambda([this]{return World.IsValid()?World->GetPathName():FString();})
                        .OnObjectChanged_Lambda([this](const FAssetData& Data)
                        {
                            World.Reset(Cast<ULocalLLMWorldSheet>(Data.GetAsset()));
                            ClearPreview();
                        })
                        .IsEnabled_Lambda([this]{return !Job;})
                    ]
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)
                [
                    SNew(SCheckBox).Visibility(CharacterOnly)
                    .IsEnabled_Lambda([this]{return !Job && Sheet.IsValid() && !Sheet->Character.Backstory.IsEmpty();})
                    .OnCheckStateChanged_Lambda([this](ECheckBoxState State)
                    {
                        bPolish=State==ECheckBoxState::Checked;
                        ClearPreview();
                    })
                    [SNew(STextBlock).Text(LOCTEXT("Polish","Tighten existing bio (review for changes to canon)"))]
                ]
                + SVerticalBox::Slot().AutoHeight().Padding(0,0,0,8)
                [
                    SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]{return Status;})
                ]
                + SVerticalBox::Slot().FillHeight(1.f).Padding(0,0,0,8)
                [
                    SNew(SScrollBox)
                    + SScrollBox::Slot()
                    [
                        SNew(SMultiLineEditableTextBox).IsReadOnly(true).AutoWrapText(true)
                        .HintText(LOCTEXT("Preview","Proposed changes appear here."))
                        .Text_Lambda([this]{return Preview;})
                    ]
                ]
                + SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
                [
                    SNew(SHorizontalBox)
                    + SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,0)
                    [
                        SNew(SButton).Text(LOCTEXT("Generate","Generate Draft"))
                        .IsEnabled_Lambda([this]{return !Job && HasTarget() && !IsPlaying();})
                        .OnClicked(this,&SDraftSheetDialog::Generate)
                    ]
                    + SHorizontalBox::Slot().AutoWidth().Padding(0,0,8,0)
                    [
                        SNew(SButton).Text(LOCTEXT("Cancel","Cancel"))
                        .IsEnabled_Lambda([this]{return bool(Job);})
                        .OnClicked_Lambda([this]{Cancel();return FReply::Handled();})
                    ]
                    + SHorizontalBox::Slot().AutoWidth()
                    [
                        SNew(SButton).Text(LOCTEXT("Apply","Apply"))
                        .IsEnabled_Lambda([this]{return bCanApply && HasTarget() && !IsPlaying();})
                        .OnClicked(this,&SDraftSheetDialog::Apply)
                    ]
                ]
            ]
        ];
    }

    virtual void Tick(const FGeometry& Geometry,const double Now,const float Delta) override
    {
        SCompoundWidget::Tick(Geometry,Now,Delta);
        if(!Job || !Job->IsReady()) return;
        if(bCancelled || !HasTarget())
        {
            Job.Reset();
            Status=LOCTEXT("Cancelled","Draft cancelled. The sheet was not changed.");
            return;
        }
        if(TargetWorld.IsValid())
        {
            WorldDraft=Job->TakeWorld();
            Job.Reset();
            if(!WorldDraft.Error.IsEmpty())
            {
                Status=FText::FromString(WorldDraft.Error);
                return;
            }
            FLocalLLMWorldContext Proposed=WorldBaseline;
            bCanApply=FLocalLLMCharacterDraftJob::MergeWorld(Proposed,WorldDraft);
            FString Text;
            AppendChange(Text,TEXT("World name"),WorldBaseline.WorldName,Proposed.WorldName);
            AppendChange(Text,TEXT("Setting"),WorldBaseline.SettingDescription,Proposed.SettingDescription);
            AppendChange(Text,TEXT("World rules"),FString::Join(WorldBaseline.WorldRules,TEXT("\n")),FString::Join(Proposed.WorldRules,TEXT("\n")));
            Preview=FText::FromString(Text);
            Status=bCanApply?LOCTEXT("Ready","Review this draft. Apply is undoable; the asset is not saved automatically."):
                LOCTEXT("NoWorldChanges","No blank fields to fill. The world sheet was not changed.");
            return;
        }
        Draft=Job->Take();
        Job.Reset();
        if(!Draft.Error.IsEmpty())
        {
            Status=FText::FromString(Draft.Error);
            return;
        }
        FLocalLLMCharacterProfile Proposed=Baseline;
        bCanApply=FLocalLLMCharacterDraftJob::Merge(Proposed,Draft,bGeneratedWithPolish,Baseline.Backstory);
        const FName Candidate=DraftFirstNameId(Baseline,Proposed);
        if(CanUseCharacterId(*Sheet.Get(),Candidate)) SuggestedId=Candidate;
        FString Text;
        auto Compare=[&](const TCHAR* Label,const FString& Old,const FString& New){AppendChange(Text,Label,Old,New);};
        Compare(TEXT("Display name"),Baseline.DisplayName,Proposed.DisplayName);
        if(!SuggestedId.IsNone()) Compare(TEXT("Character ID"),FString(),SuggestedId.ToString());
        Compare(TEXT("Role"),Baseline.Role,Proposed.Role);
        Compare(TEXT("Age"),Baseline.Age,Proposed.Age);
        Compare(TEXT("Pronouns"),Baseline.Pronouns,Proposed.Pronouns);
        Compare(TEXT("Backstory"),Baseline.Backstory,Proposed.Backstory);
        Compare(TEXT("Personality"),FString::Join(Baseline.PersonalityTraits,TEXT("\n")),FString::Join(Proposed.PersonalityTraits,TEXT("\n")));
        Compare(TEXT("Goals"),FString::Join(Baseline.Goals,TEXT("\n")),FString::Join(Proposed.Goals,TEXT("\n")));
        Compare(TEXT("Example dialogue"),FString::Join(Baseline.ExampleDialogue,TEXT("\n")),FString::Join(Proposed.ExampleDialogue,TEXT("\n")));
        Preview=FText::FromString(Text);
        Status=bCanApply?LOCTEXT("Ready","Review this draft. Apply is undoable; the asset is not saved automatically."):
            LOCTEXT("NoChanges","No blank fields to fill. Enable Tighten existing bio if you'd like a rewrite.");
        if(!bGeneratedWithPolish && !Baseline.Backstory.IsEmpty())
            Status=FText::Format(LOCTEXT("BioKept","{0} Existing backstory will be kept."),Status);
        else if(Proposed.Backstory.IsEmpty())
            Status=FText::Format(LOCTEXT("BioMissing","{0} This draft did not suggest a backstory."),Status);
        if(!Candidate.IsNone() && SuggestedId.IsNone())
            Status=FText::Format(LOCTEXT("DraftIdUnavailable","{0} First-name ID unavailable; a blank ID still uses the full name."),Status);
    }

    void Cancel()
    {
        if(Job)
        {
            bCancelled=true;
            Job->Cancel();
            Status=LOCTEXT("Cancelling","Cancelling local generation…");
        }
    }

    bool IsRunning() const { return Job && !Job->IsReady(); }

private:
    bool HasTarget() const {return Sheet.IsValid() || TargetWorld.IsValid();}

    FReply Generate()
    {
        if(!HasTarget() || Job || IsPlaying()) return FReply::Handled();
        ClearPreview();
        bCancelled=false;
        FString Error;
        if(const auto* WorldAsset=TargetWorld.Get())
        {
            WorldBaseline=WorldAsset->World;
            Job=FLocalLLMCharacterDraftJob::StartWorld(WorldBaseline,Concept->GetText().ToString(),Error);
        }
        else
        {
            Baseline=Sheet->Character;
            bGeneratedWithPolish=bPolish && !Baseline.Backstory.IsEmpty();
            Job=FLocalLLMCharacterDraftJob::Start(Baseline,Concept->GetText().ToString(),World.IsValid()?&World->World:nullptr,
                bGeneratedWithPolish,Error);
        }
        Status=Job?LOCTEXT("Generating","Loading the local model and drafting…"):FText::FromString(Error);
        return FReply::Handled();
    }

    FReply Apply()
    {
        if(!HasTarget() || !bCanApply || IsPlaying()) return FReply::Handled();
        auto* WorldAsset=TargetWorld.Get();
        const bool bApplied=WorldAsset?ApplyWorldDraft(*WorldAsset,WorldBaseline,WorldDraft):
            ApplyDraftToSheet(*Sheet.Get(),Baseline,Draft,bGeneratedWithPolish,SuggestedId);
        if(!bApplied)
        {
            ClearPreview();
            Status=LOCTEXT("Stale","The sheet changed or the suggested ID is no longer available. Generate again to refresh the preview.");
            return FReply::Handled();
        }
        ClearPreview();
        Status=LOCTEXT("Applied","Draft applied. Save the sheet when you're ready.");
        return FReply::Handled();
    }

    void ClearPreview()
    {
        bCanApply=false;
        SuggestedId=NAME_None;
        Preview=FText::GetEmpty();
        Status=FText::GetEmpty();
    }

    TWeakObjectPtr<ULocalLLMCharacterSheet> Sheet;
    TWeakObjectPtr<ULocalLLMWorldSheet> TargetWorld;
    TStrongObjectPtr<ULocalLLMWorldSheet> World;
    TSharedPtr<SMultiLineEditableTextBox> Concept;
    TUniquePtr<FLocalLLMCharacterDraftJob> Job;
    FLocalLLMCharacterProfile Baseline;
    FLocalLLMCharacterDraft Draft;
    FLocalLLMWorldContext WorldBaseline;
    FLocalLLMWorldDraft WorldDraft;
    FText Preview,Status;
    FName SuggestedId;
    bool bPolish=false,bGeneratedWithPolish=false,bCanApply=false,bCancelled=false;
};

class FDraftSheetDetails final : public IDetailCustomization
{
public:
    FDraftSheetDetails(TFunction<void(UDataAsset*)> InOpen,bool bInWorld):Open(MoveTemp(InOpen)),bWorld(bInWorld) {}
    void CustomizeDetails(IDetailLayoutBuilder& Builder) override
    {
        TArray<TWeakObjectPtr<UObject>> Objects;
        Builder.GetObjectsBeingCustomized(Objects);
        const TWeakObjectPtr<UDataAsset> Sheet=Objects.Num()==1?Cast<UDataAsset>(Objects[0].Get()):nullptr;
        if(bWorld)
        {
            if(Sheet.IsValid())
                AddDraftButton(Builder.EditCategory(TEXT("WorldDraft"),LOCTEXT("WorldDraftCategory","World Draft"),
                    ECategoryPriority::Important),Sheet);
            return;
        }
        const auto Profile=Builder.GetProperty(GET_MEMBER_NAME_CHECKED(ULocalLLMCharacterSheet,Character),
            ULocalLLMCharacterSheet::StaticClass());
        if(!Profile->IsValidHandle()) return;
        Builder.HideProperty(Profile);
        auto& Basics=Builder.EditCategory(TEXT("CharacterBasics"),LOCTEXT("BasicsCategory","Character"),
            ECategoryPriority::Important);
        if(Sheet.IsValid()) AddDraftButton(Basics,Sheet);
        auto& Dialogue=Builder.EditCategory(TEXT("CharacterDialogue"),LOCTEXT("DialogueCategory","Dialogue"),
            ECategoryPriority::TypeSpecific);
        auto& Advanced=Builder.EditCategory(TEXT("CharacterAdvanced"),LOCTEXT("AdvancedCategory","Advanced"),
            ECategoryPriority::Uncommon).InitiallyCollapsed(true);
        auto& Lore=Advanced.AddGroup(TEXT("LoreRules"),LOCTEXT("LoreRules","Lore & Rules"));
        auto& Prompt=Advanced.AddGroup(TEXT("PromptMemory"),LOCTEXT("PromptMemory","Prompt & Memory"));
        auto& Links=Advanced.AddGroup(TEXT("Relationships"),LOCTEXT("Relationships","Relationships"));
        auto& Runtime=Advanced.AddGroup(TEXT("RuntimeOverrides"),LOCTEXT("RuntimeOverrides","Runtime Overrides"));
        TSet<FName> Placed;
        auto Add=[&](IDetailCategoryBuilder& Category,std::initializer_list<FName> Names)
        {
            for(FName Name:Names)
                if(const auto Child=Profile->GetChildHandle(Name);Child && Child->IsValidHandle())
                {
                    Category.AddProperty(Child);
                    Placed.Add(Name);
                }
        };
        auto Group=[&](IDetailGroup& Where,std::initializer_list<FName> Names)
        {
            for(FName Name:Names)
                if(const auto Child=Profile->GetChildHandle(Name);Child && Child->IsValidHandle())
                {
                    Where.AddPropertyRow(Child.ToSharedRef());
                    Placed.Add(Name);
                }
        };
#define FIELD(Name) GET_MEMBER_NAME_CHECKED(FLocalLLMCharacterProfile,Name)
        Add(Basics,{FIELD(DisplayName),FIELD(Role),FIELD(Age),FIELD(Pronouns),FIELD(Backstory),FIELD(VoiceProfileId)});
        Add(Dialogue,{FIELD(PersonalityTraits),FIELD(Goals),FIELD(ExampleDialogue)});
        if(const auto Patterns=Profile->GetChildHandle(FIELD(SpeechPatterns));Patterns && Patterns->IsValidHandle())
        {
            Dialogue.AddProperty(Patterns,EPropertyLocation::Advanced)
                .DisplayName(LOCTEXT("SpeechStyleNotes","Speech Style Notes"))
                .ToolTip(LOCTEXT("SpeechStyleNotesTip","Optional: describe how the character talks, for example 'short, formal replies.' Example Dialogue demonstrates their voice; most characters only need the examples."));
            Placed.Add(FIELD(SpeechPatterns));
        }
        Group(Lore,{FIELD(KnowledgeBoundaries),FIELD(BehavioralRules),FIELD(KnownFacts),FIELD(ActiveKnowledgeAreas),FIELD(DevelopedCanon)});
        Group(Prompt,{FIELD(bUseGeneratedContext),FIELD(bUseAuthoritativeWorldGrounding),FIELD(bAllowUnsupportedWorldSpeculation),
            FIELD(CustomSystemPrompt),FIELD(bIncludeToolInstructions),FIELD(bIncludeConversationHistory),FIELD(ConversationMemory),
            FIELD(MaxHistoryTurns),FIELD(JailbreakGuard),FIELD(ImmersionGuard)});
        Group(Links,{FIELD(Relationships),FIELD(RelationshipEvaluation)});
        Group(Runtime,{FIELD(CharacterId),FIELD(PreferredModelId),FIELD(PhysicalDescription),
            FIELD(PreferredSpokenSentences),FIELD(MaxSpokenSentences),FIELD(OutOfWorldDeflection)});
#undef FIELD
        uint32 Count=0;
        Profile->GetNumChildren(Count);
        for(uint32 Index=0;Index<Count;++Index)
        {
            const auto Child=Profile->GetChildHandle(Index);
            if(Child && Child->IsValidHandle() && Child->GetProperty() && !Placed.Contains(Child->GetProperty()->GetFName()))
                Advanced.AddProperty(Child);
        }
    }
private:
    void AddDraftButton(IDetailCategoryBuilder& Category,TWeakObjectPtr<UDataAsset> Sheet)
    {
        const auto Label=bWorld?LOCTEXT("DraftWorldButton","Draft World"):LOCTEXT("DraftButton","Draft Character");
        Category.AddCustomRow(Label).WholeRowContent()
        [
            SNew(SButton).Text(Label)
            .ToolTipText(LOCTEXT("DraftTooltip","Use your installed local model to preview suggestions. Stop Play in Editor first."))
            .IsEnabled_Lambda([Sheet]{return Sheet.IsValid() && !IsPlaying();})
            .OnClicked_Lambda([Sheet,Action=Open]
            {
                // Commit any inline text edit before the draft window reads the sheet.
                FSlateApplication::Get().ClearKeyboardFocus();
                if(auto* Asset=Sheet.Get()) Action(Asset);
                return FReply::Handled();
            })
        ];
    }
    TFunction<void(UDataAsset*)> Open;
    bool bWorld;
};
}

class FLocalMultimodalLLMEditorModule final : public IModuleInterface
{
    void StartupModule() override
    {
        if(IsRunningCommandlet() || !FSlateApplication::IsInitialized()) return;
        auto& Properties=FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
        Properties.RegisterCustomClassLayout(ULocalLLMCharacterSheet::StaticClass()->GetFName(),
            FOnGetDetailCustomizationInstance::CreateLambda([this]
            {
                return MakeShared<FDraftSheetDetails>([this](UDataAsset* Sheet){Open(Sheet);},false);
            }));
        Properties.RegisterCustomClassLayout(ULocalLLMWorldSheet::StaticClass()->GetFName(),
            FOnGetDetailCustomizationInstance::CreateLambda([this]
            {
                return MakeShared<FDraftSheetDetails>([this](UDataAsset* Sheet){Open(Sheet);},true);
            }));
        Properties.NotifyCustomizationModuleChanged();
        PrePIE=FEditorDelegates::PreBeginPIE.AddLambda([this](bool){if(Dialog) Dialog->Cancel();});
        bRegistered=true;
    }

    void ShutdownModule() override
    {
        if(PrePIE.IsValid()) FEditorDelegates::PreBeginPIE.Remove(PrePIE);
        if(Dialog) Dialog->Cancel();
        if(auto Existing=Window.Pin())
        {
            Existing->SetOnWindowClosed(FOnWindowClosed());
            Existing->RequestDestroyWindow();
        }
        Dialog.Reset();
        if(bRegistered)
            if(auto* Properties=FModuleManager::GetModulePtr<FPropertyEditorModule>(TEXT("PropertyEditor")))
            {
                Properties->UnregisterCustomClassLayout(ULocalLLMCharacterSheet::StaticClass()->GetFName());
                Properties->UnregisterCustomClassLayout(ULocalLLMWorldSheet::StaticClass()->GetFName());
                Properties->NotifyCustomizationModuleChanged();
            }
    }

    void Open(UDataAsset* Sheet)
    {
        if(IsPlaying()) return;
        if(auto Existing=Window.Pin())
        {
            Existing->BringToFront();
            return;
        }
        if(Dialog && Dialog->IsRunning())
        {
            FMessageDialog::Open(EAppMsgType::Ok,LOCTEXT("StillCancelling","The previous local draft is still cancelling. Try again in a moment."));
            return;
        }
        Dialog=SNew(SDraftSheetDialog).Sheet(Sheet);
        const auto NewWindow=SNew(SWindow)
            .Title(FText::Format(Sheet->IsA<ULocalLLMWorldSheet>()?LOCTEXT("WorldWindow","Draft World — {0}"):
                LOCTEXT("Window","Draft Character — {0}"),FText::FromString(Sheet->GetName())))
            .ClientSize(FVector2D(650,520))
            [Dialog.ToSharedRef()];
        Window=NewWindow;
        NewWindow->SetOnWindowClosed(FOnWindowClosed::CreateLambda([this](const TSharedRef<SWindow>&)
        {
            if(Dialog) Dialog->Cancel();
            Window.Reset();
        }));
        FSlateApplication::Get().AddWindow(NewWindow);
    }

    TSharedPtr<SDraftSheetDialog> Dialog;
    TWeakPtr<SWindow> Window;
    FDelegateHandle PrePIE;
    bool bRegistered=false;
};

IMPLEMENT_MODULE(FLocalMultimodalLLMEditorModule,LocalMultimodalLLMEditor)

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMCharacterSheetEditorTest,"LocalMultimodalLLM.Editor.CharacterDraft.Sheet",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMCharacterSheetEditorTest::RunTest(const FString&)
{
    auto* Asset=NewObject<ULocalLLMCharacterSheet>();
    Asset->Character.Backstory=TEXT("An astronaut on a secret assignment.");
    const auto Original=Asset->Character;
    FLocalLLMCharacterDraft Draft;
    Draft.DisplayName=TEXT("Alex");
    Draft.Age=TEXT("Early 40s");
    Draft.Pronouns=TEXT("they/them");
    Draft.Backstory=TEXT("Model-authored proposal.");
    TestTrue(TEXT("Editor transaction applies other changes"),ApplyDraftToSheet(*Asset,Original,Draft,false));
    TestEqual(TEXT("Editor Apply does not replace an existing bio"),Asset->Character.Backstory,Original.Backstory);
    TestEqual(TEXT("Editor Apply fills age"),Asset->Character.Age,Draft.Age);
    TestFalse(TEXT("An outdated preview cannot overwrite the current profile"),ApplyDraftToSheet(*Asset,Original,Draft,true));
    TestTrue(TEXT("Explicit rewrite applies against the current baseline"),ApplyDraftToSheet(*Asset,FLocalLLMCharacterProfile(Asset->Character),Draft,true));
    TestEqual(TEXT("Explicit rewrite updates the bio"),Asset->Character.Backstory,Draft.Backstory);

    const FName First=MakeFirstNameId(TEXT("  Alexei 'Alex' Volkov"));
    TestEqual(TEXT("First name is drawn from the display name, not the nickname or surname"),First,FName(TEXT("Alexei")));
    TestEqual(TEXT("Hyphenated first name is preserved"),MakeFirstNameId(TEXT("Anne-Marie Dubois")),FName(TEXT("Anne-Marie")));
    TestTrue(TEXT("Reserved Player ID is never proposed"),MakeFirstNameId(TEXT("Player Test")).IsNone());
    TestTrue(TEXT("Empty display name has no first name"),MakeFirstNameId(TEXT(" ")).IsNone());
    FLocalLLMCharacterProfile Fresh,Proposed;
    Proposed.DisplayName=TEXT("Alexei 'Alex' Volkov");
    TestEqual(TEXT("Fresh unnamed sheet gets suggested ID"),DraftFirstNameId(Fresh,Proposed),First);
    Fresh.DisplayName=TEXT("Existing Full Name");
    TestTrue(TEXT("Existing fallback IDs do not change automatically"),DraftFirstNameId(Fresh,Proposed).IsNone());
    Fresh.DisplayName.Reset();
    Fresh.CharacterId=TEXT("ExistingStableId");
    TestTrue(TEXT("An authored ID wins even when the sheet has no display name"),DraftFirstNameId(Fresh,Proposed).IsNone());

    auto* NewSheet=NewObject<ULocalLLMCharacterSheet>();
    FLocalLLMCharacterDraft NewDraft;
    NewDraft.DisplayName=TEXT("Draft")+FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(" Example");
    const FName Unique=MakeFirstNameId(NewDraft.DisplayName);
    TestTrue(TEXT("A unique first name is persisted by Apply"),
        ApplyDraftToSheet(*NewSheet,FLocalLLMCharacterProfile(NewSheet->Character),NewDraft,false,Unique));
    TestEqual(TEXT("Applied ID remains independent of future display-name edits"),NewSheet->Character.CharacterId,Unique);
    auto* Existing=NewObject<ULocalLLMCharacterSheet>(CreatePackage(TEXT("/Temp/LocalLLMDraftIdAutomation")));
    Existing->Character.DisplayName=Unique.ToString(); // A legacy sheet using the blank-ID fallback.
    auto* Collision=NewObject<ULocalLLMCharacterSheet>();
    TestFalse(TEXT("A legacy fallback reserves the same ID for new sheets"),
        ApplyDraftToSheet(*Collision,FLocalLLMCharacterProfile(Collision->Character),NewDraft,false,Unique));
    TestTrue(TEXT("Rejected draft does not change the sheet"),Collision->Character.DisplayName.IsEmpty());

    auto& Properties=FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
    FDetailsViewArgs Args;
    Args.ViewIdentifier=TEXT("LocalLLMCharacterDraftAutomation");
    auto View=Properties.CreateDetailView(Args);
    View->SetObject(Asset);
    TArray<FName> Fields;
    for(const auto& Path:View->GetPropertiesInOrderDisplayed())
        if(Path.IsValid())
            if(const auto* Field=Path.GetLeafMostProperty().Property.Get())
                Fields.Add(Field->GetFName());
    const int32 Bio=Fields.Find(GET_MEMBER_NAME_CHECKED(FLocalLLMCharacterProfile,Backstory));
    const int32 Memory=Fields.Find(GET_MEMBER_NAME_CHECKED(FLocalLLMCharacterProfile,ConversationMemory));
    const int32 Lore=Fields.Find(GET_MEMBER_NAME_CHECKED(FLocalLLMCharacterProfile,ActiveKnowledgeAreas));
    TestTrue(TEXT("Bio sorts before memory tuning"),Bio!=INDEX_NONE && Memory>Bio);
    TestTrue(TEXT("Knowledge areas stay editable below the essentials"),Lore>Bio && Bio!=INDEX_NONE);
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMWorldSheetEditorTest,"LocalMultimodalLLM.Editor.WorldDraft.Sheet",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FLocalLLMWorldSheetEditorTest::RunTest(const FString&)
{
    auto* Asset=NewObject<ULocalLLMWorldSheet>();
    Asset->World.WorldName=TEXT("Authored name");
    Asset->World.CanonicalFacts.Add({TEXT("Rail"),TEXT("No line runs north.")});
    const auto Baseline=Asset->World;
    FLocalLLMWorldDraft Draft;
    Draft.Name=TEXT("Generated name");
    Draft.Setting=TEXT("A quiet railway town.");
    Draft.Rules={TEXT("Only steam power.")};
    Asset->World.CurrentSituation=TEXT("The bridge is closed.");
    TestFalse(TEXT("An outdated preview cannot overwrite the current world"),ApplyWorldDraft(*Asset,Baseline,Draft));
    TestTrue(TEXT("Apply fills blank fields on the fresh snapshot"),
        ApplyWorldDraft(*Asset,FLocalLLMWorldContext(Asset->World),Draft));
    TestEqual(TEXT("World apply preserves the authored name"),Asset->World.WorldName,Baseline.WorldName);
    TestEqual(TEXT("World apply preserves live state"),Asset->World.CurrentSituation,FString(TEXT("The bridge is closed.")));
    TestEqual(TEXT("World apply preserves canon"),Asset->World.CanonicalFacts[0].Value,Baseline.CanonicalFacts[0].Value);
    TestEqual(TEXT("World apply writes the reviewed setting"),Asset->World.SettingDescription,Draft.Setting);
    return !HasAnyErrors();
}
#endif
#undef LOCTEXT_NAMESPACE
