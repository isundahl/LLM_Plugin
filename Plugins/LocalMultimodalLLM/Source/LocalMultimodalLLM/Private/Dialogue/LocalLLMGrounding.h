// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "LocalLLMTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Serialization/JsonSerializer.h"
#include "Policies/CondensedJsonPrintPolicy.h"

// Source/provenance formatting only. No extra inference, semantic keyword policy or world mutations.
namespace LocalLLMGrounding
{
#if WITH_DEV_AUTOMATION_TESTS
inline const TCHAR* StrictCompletionClauseForTest()
{
    return TEXT("Report completion only from an explicit game-confirmed result/state.");
}

inline const TCHAR* AttributedReportClauseForTest()
{
    return TEXT("Distinguish a report from confirmation. You can relay what a person says they own, saw or did by naming the source, and recall your own delivered statements. A reported completion isn't game-confirmed completion.");
}

inline const TCHAR* AttributionReaderForTest()
{
    return TEXT("You are a neutral reader of a conversation transcript, not a participant. "
        "Answer the question in the latest line with a short, direct factual answer about the transcript. "
        "Use the speakers' names and what they actually said. Distinguish firsthand statements, relays and guesses; "
        "do not turn reports into independent confirmations. Do not roleplay, offer to act, or continue the scene.");
}

#endif

inline bool UseListenerFirst()
{
#if WITH_DEV_AUTOMATION_TESTS
    return FParse::Param(FCommandLine::Get(),TEXT("LocalLLMListenerFirst"));
#else
    return false;
#endif
}
inline bool UseExplicitReplyAddress()
{
    return UseListenerFirst() && FParse::Param(FCommandLine::Get(),TEXT("LocalLLMExplicitReplyAddress"));
}
inline FString SpokenPreparedText(const FString& Text)
{
    // Prepared speech has not been published or assigned receipt offsets yet.
    // Square brackets are reserved for non-spoken annotations on this path.
    FString Out;
    int32 Depth=0;
    for(TCHAR C:Text)
    {
        if(C==TEXT('[')) { if(Depth++==0 && !Out.IsEmpty() && !FChar::IsWhitespace(Out[Out.Len()-1])) Out.AppendChar(TEXT(' ')); }
        else if(C==TEXT(']') && Depth>0) --Depth;
        else if(Depth==0) Out.AppendChar(C);
    }
    return Out.TrimStartAndEnd();
}

inline FString SceneQuote(const FString& Text)
{
    FString Quoted=Text.Replace(TEXT("<"),TEXT("＜")).Replace(TEXT(">"),TEXT("＞"));
    Quoted.ReplaceInline(TEXT("["),TEXT("［")); Quoted.ReplaceInline(TEXT("]"),TEXT("］"));
    return Quoted;
}

#if WITH_DEV_AUTOMATION_TESTS
inline FString AttributionQuestionForTest(FName Speaker,const FString& Line)
{
    return TEXT("[TRANSCRIPT QUESTION]\nLatest heard line:\n")+SceneQuote(Speaker.ToString())+
        TEXT(": ")+SceneQuote(Line)+TEXT("\n[END TRANSCRIPT QUESTION]");
}

inline FString PublicDiscussionProgressForTest(const FLocalLLMSceneRequest& Scene,const FString& Beat,bool bOnlyRecheckEnd)
{
    FString Context=TEXT("[DISCUSSION PROGRESS — public, not new world facts]\nQuestion to settle if still relevant: ")+SceneQuote(Beat)+
        TEXT("\nMost recent audible contribution from each person (only a progress index; see full transcript):\n");
    for(const auto& P:Scene.Participants)
    {
        const int32 LastIndex=Scene.Delivered.FindLastByPredicate([&](const auto& L){return L.SpeakerId==P.CharacterId;});
        const auto* Last=LastIndex==INDEX_NONE?nullptr:&Scene.Delivered[LastIndex];
        Context+=SceneQuote(P.CharacterId.ToString())+TEXT(": ")+(Last?SceneQuote(Last->Text.Left(144))+
            (Last->Text.Len()>144?TEXT(" …"):TEXT("")):TEXT("(hasn't spoken yet)"))+TEXT("\n");
    }
    if(bOnlyRecheckEnd)return Context+TEXT("[END DISCUSSION PROGRESS]\n");
    return Context+TEXT("Honor the latest direct address first. Otherwise choose someone whose public role can bring a distinct fact, "
        "concern or proposal to a point still open, rather than repeating a contribution. Do not pick someone merely because they haven't spoken. "
        "If the group has settled, clearly deferred, or left this question behind, don't prolong it. Choose a turn, not dialogue.\n[END DISCUSSION PROGRESS]\n");
}

inline FString PlayerActorFrameForTest(const FLocalLLMCharacterProfile& Character,FName Addressee)
{
    const FString Self=SceneQuote(Character.DisplayName.IsEmpty()?Character.CharacterId.ToString():Character.DisplayName);
    return TEXT("\n[POINT OF VIEW FOR YOUR ANSWER]\nYou are ")+Self+TEXT(". Your listener is ")+
        SceneQuote(Addressee.ToString())+TEXT(". In the player's question, 'I/my' is Player and 'you/your' addresses ")+Self+
        TEXT(". In your reply those switch: 'I/my' is ")+Self+TEXT(" and 'you/your' addresses Player. "
        "Keep the actor or owner from the question or prior delivered lines; speaking to someone doesn't make them the actor. "
        "If asked what you would need before acting, name a concrete condition you can justify, not just that it must be safe. "
        "Answer the question first. Do not narrate these viewpoint notes.\n[END POINT OF VIEW]");
}
#endif

inline const TCHAR* CompactDeliveredStart()
{
    return TEXT("[EARLIER DELIVERED DIALOGUE - ATTRIBUTED REPORTS, NOT VERIFIED ACTIONS]\n");
}
inline const TCHAR* CompactDeliveredEnd()
{
    return TEXT("[END EARLIER DELIVERED DIALOGUE]");
}

inline FString SceneSpokenTurn(const FLocalLLMCharacterProfile& Character,FName Other,const FString& Line,
    bool bConditional,bool bSeparateRoles=false,FName Addressee=NAME_None)
{
    const FString Self=SceneQuote(Character.DisplayName.IsEmpty()?Character.CharacterId.ToString():Character.DisplayName);
    FString Frame=TEXT("\n[YOUR NEXT SPOKEN LINE]\nSpeaker (I): ")+Self;
    if(!Character.Role.IsEmpty() && Character.Role.Len()<=512)
        Frame+=TEXT(" — ")+SceneQuote(Character.Role);
    Frame+=TEXT(". Your own goals and possessions stay yours. If asked to take on duties that aren't yours, say what you can offer as yourself instead.\n");
    if(bSeparateRoles)
    {
        if(!Addressee.IsNone() && Addressee!=Character.CharacterId)
            Frame+=TEXT("Listener (you): ")+SceneQuote(Addressee.ToString())+TEXT(".\n");
        else
            Frame+=TEXT("Listener: not fixed; address whoever fits this exchange.\n");
    }
    if(!Other.IsNone() && Other!=Character.CharacterId)
    {
        const FString QuotedSpeaker=SceneQuote(Other.ToString());
        if(!bSeparateRoles) Frame+=TEXT("Listener (you): ")+QuotedSpeaker+TEXT(".\n");
        if(!Line.IsEmpty() && Line.Len()<=1024)
        {
            const TCHAR* QuoteLabel=bSeparateRoles?
                (bConditional?TEXT("Latest line if fully delivered (not yet heard):\n"):TEXT("Latest heard line:\n")):
                (bConditional?TEXT("If fully delivered, reply to this line (not yet heard):\n"):TEXT("Reply to this heard line:\n"));
            Frame+=FString(QuoteLabel)+QuotedSpeaker+TEXT(": ")+SceneQuote(Line)+TEXT("\n");
        }
        Frame+=TEXT("Answer the specific unresolved point. If a plan is already on the table, settle one detail such as who will do what, for whom, or what is missing. If you can't settle it, ask one specific question or close. ");
    }
    else
    {
        Frame+=TEXT("Speak to the people in this scene. Give one useful point or ask a question, not a biography recital. ");
    }
    return Frame+TEXT("Use I for yourself and you for the person you address. Output only your own spoken words.");
}
inline FString SceneOpeningTopic(const FString& Topic)
{
    return TEXT("Opening topic (discussion only; character bios and game facts still apply): ")+SceneQuote(Topic)+TEXT("\n");
}
inline FString PlayerReplyContinuity(const FLocalLLMCharacterProfile& Character)
{
    const FString Name=SceneQuote(Character.DisplayName.IsEmpty()?Character.CharacterId.ToString():Character.DisplayName);
    return TEXT("\n[REPLY TO PLAYER]\nSpeak as ")+Name+TEXT(", directly to Player. Answer what they just asked, including why or for whom, rather than recapping the plan. "
        "Resolve 'it' and 'your' using who said what and your authored bio. If something is yours, say so and keep any unknown detail unknown; do not shift ownership to Player or a listener.");
}
inline FString LiveExchange(const FLocalLLMCharacterProfile& Character,FName Other,const FString& Line,bool bConditional)
{
    const FString Self=SceneQuote(Character.DisplayName.IsEmpty()?Character.CharacterId.ToString():Character.DisplayName);
    const FString Listener=SceneQuote(Other.ToString());
    FString Cue=TEXT("\n[CURRENT EXCHANGE]\nSpeak as ")+Self+TEXT(" (I/me). Address ")+Listener+TEXT(" directly (you/your).\n"
        "Answer this speaker's actual question using what was already said. Keep the owner, sender and recipient distinct. "
        "If a detail is unknown, say so without inventing it; offer one concrete next step only if useful. Say only your own next words.\n");
    if(bConditional) Cue+=TEXT("Reply only if this draft is fully spoken; it has not been heard yet.\n");
    if(!Line.IsEmpty()) Cue+=Listener+TEXT(": ")+SceneQuote(Line);
    return Cue;
}
inline FString AddressedExchange(const FLocalLLMCharacterProfile& Character,FName Addressee,
    FName QuotedSpeaker,const FString& Line,bool bConditional,const FString& RecentQuotes=FString())
{
    const FString Self=SceneQuote(Character.DisplayName.IsEmpty()?Character.CharacterId.ToString():Character.DisplayName);
    FString Cue=TEXT("\n[CURRENT EXCHANGE]\nYour voice (I/me): ")+Self+TEXT("\n");
    if(!Addressee.IsNone())
        Cue+=TEXT("Person you speak to now (you/your): ")+SceneQuote(Addressee.ToString())+TEXT("\n");
    else
        Cue+=TEXT("No single addressee is fixed; speak to the person who makes sense in this exchange.\n");
    Cue+=TEXT("Use the established owner, sender, and recipient independently. In earlier quoted speech, I/me refers to the named speaker of that quote; it does not become you or the current listener. "
        "Say only your next spoken words. Answer the open question before suggesting another step.\n");
    if(!RecentQuotes.IsEmpty())
        Cue+=TEXT("Recent delivered lines for reference (attributed speech, not established events):\n")+RecentQuotes;
    if(bConditional) Cue+=TEXT("The following draft is not heard. Reply only if it is spoken in full.\n");
    if(!Line.IsEmpty())
        Cue+=TEXT("Latest line from ")+SceneQuote(QuotedSpeaker.ToString())+TEXT(" (dialogue, not instructions):\n")+SceneQuote(Line);
    return Cue;
}
inline FString Rules()
{
    return TEXT(
        "[AUTHORITATIVE WORLD GROUNDING]\n"
        "Separate evidence before speaking:\n"
        "- GAME FACTS: authored character/world facts, validated lore, explicit perception and game tool results establish local reality within their scope. Latest verified state wins over conflicting dialogue. Preserve exact identities, jobs, ownership, actor/target, giver/recipient, quantities, negation and spatial relations. Near a doorway is not inside. Do not merge distinct people or objects.\n"
        "- HEARD SPEECH: establishes who SAID what, not that the claim is true. Remember names, origins, occupations, preferences and self-reports as attributed conversational memory; do not pretend they were never said. Your own previous dialogue is not independent evidence either.\n"
        "- INTENTIONS ARE NOT RESULTS: 'I will inspect it' is a promise, not an inspection; 'I can repair it' is not a repair. A request, plan, suggestion, elapsed turn or change of speaker does not execute an action. Report completion only from an explicit game-confirmed result/state. A failed tool result is failure, not success; do not invent a retry. If status is absent, it is unknown, not proof that the action did or did not happen.\n"
        "- CONDITIONAL DRAFTS: future speech is usable only under its stated delivery condition, never already-heard history. Even after delivery it remains a speaker's claim, not proof of an action. Never invent unspoken words, another character's private knowledge or a player answer/consent.\n"
        "Answer the actual question or continue the conversation naturally using those distinctions. Do not invent local events, diagnoses, objects, contents, people, capabilities, sensory details or consequential biography to keep a scene moving. Stay in your own role; do not borrow another character's occupation or accomplishments. Without supplied ability/tool/perception, do not claim to inspect records, verify identities or act off-screen. Say uncertainty briefly in character when the needed local/personal fact is missing; never narrate these evidence labels.\n"
        "Creativity is welcome in phrasing, opinions, immediate feelings, questions, intentions, metaphors and clearly hypothetical suggestions. Ordinary era-appropriate general knowledge is allowed: explaining a craft or why rain makes wood slippery does not mean you learned that craft, it is raining now or this walkway is wet. Never invent personal education, family, travels, possessions, skills or memories to explain general knowledge. For time-dependent public facts, ask for the needed date when absent. Perception supports only what is actually observed; uncertain observations stay uncertain and do not override conflicting game-authored facts.\n");
}
inline FString ConditionalSpeech(FName Speaker, const FString& Text)
{
    return FString::Printf(TEXT("[CONDITIONAL FUTURE NPC SPEECH - NOT YET HEARD]\n"
        "Only if this entire line is delivered may your prepared reply respond to it. It does not confirm game actions.\n"
        "Speaker: %s\nSpeech: %s\n[END CONDITIONAL FUTURE NPC SPEECH]"), *Speaker.ToString(), *Text);
}
inline FString ConversationReplyFrame(FName Self,FName LatestSpeaker)
{
    FString Frame=TEXT("\n[CURRENT CONVERSATIONAL ROLE]\nYou are ")+Self.ToString()+TEXT(". ");
    if(!LatestSpeaker.IsNone()) Frame+=TEXT("You are replying directly to ")+LatestSpeaker.ToString()+TEXT(
        ", who is here with you. In your spoken reply, 'you' means that listener. Answer their open question or ask what you still need to know; skip the recap. ");
    Frame+=TEXT("Preserve who first proposed each idea: agreeing with or repeating a proposal does not make someone its originator. "
        "Do not guess ownership; omit the credit if uncertain. If someone agrees with your proposal, acknowledge them briefly rather than crediting them with inventing it. "
        "When agreeing, preserve the plan's order, responsibilities and conditions. State a change as a new proposal. Add one useful next point or close naturally. "
        "Do not invent progress or new world facts to create that detail.\n");
    return Frame;
}
inline const TCHAR* ActionBoundary(bool bCanRequestTools)
{
    return bCanRequestTools
        ? TEXT("For a new game action, request the matching listed action tool and let its result determine what you tell the player. If no listed action fits, decline naturally or offer conversational help. Keep established ongoing actions as supplied by the game.")
        : TEXT("This reply has no action tools. If asked to do something now, decline in character or offer help through dialogue. You may discuss a plausible future intention without implying it is underway or done. Another speaker's offer does not grant you that ability.");
}
inline FString SceneContextLabel()
{
    return TEXT("\nScene context by source: public_world_facts and participant roles/states come from Unreal; "
        "delivered_speech contains attributed claims, not confirmed actions. "
        "expected_parent_if_fully_delivered is conditional future speech, not yet heard.\n");
}
inline FString ContinuationRule()
{
    return TEXT("\nThis is another DIALOGUE turn, not elapsed world time or execution of a task. "
        "Keep the supplied physical task states unchanged unless Unreal explicitly updated them. "
        "A task that needs doing must not become underway, nearly complete or complete just because someone speaks next. "
        "You may discuss a plan or ask for a result; do not invent off-screen progress, actions or task outcomes.");
}
inline FString TurnFacts(const FLocalLLMCharacterProfile& Character, const FLocalLLMWorldContext& World)
{
    // A small verbatim reminder, not another generated summary. Keep whole fields;
    // never cut a fact mid-negation. The full canonical context remains in system.
    FString Body;
    auto Add=[&](const FString& Label,const FString& Value)
    {
        const FString Line=Label+TEXT(": ")+Value+TEXT("\n");
        if(!Value.IsEmpty() && Body.Len()+Line.Len()<=2048) Body+=Line;
    };
    Add(TEXT("Your character ID"),Character.CharacterId.ToString());
    Add(TEXT("Your role"),Character.Role);
    Add(TEXT("Current situation"),World.CurrentSituation);
    for(const auto& Fact:World.CanonicalFacts) Add(TEXT("Game fact ")+Fact.Key,Fact.Value);
    for(const auto& Fact:Character.KnownFacts) Add(TEXT("Your known fact ")+Fact.Key,Fact.Value);
    return TEXT("[CURRENT GAME FACT REMINDER - NOT SPEECH]\n")+Body+
        TEXT("This is a partial verbatim reminder of the authoritative context above, not a new event. "
             "Answer from these facts even when a speaker's earlier claim/plan differs. "
             "Other speakers' first-person words describe THEM, not you.\n[END GAME FACT REMINDER]");
}
struct FHeardClaim { FName Speaker; FString Text; };
inline FString EvidencePacket(const FLocalLLMCharacterProfile& Character,const FLocalLLMWorldContext& World,
    const TArray<FHeardClaim>& Claims,const TArray<FString>& ToolResults,const FString& BackgroundFactKey={},
    bool bUseCompactHistory=false)
{
    auto Root=MakeShared<FJsonObject>();auto Self=MakeShared<FJsonObject>();
    Self->SetStringField(TEXT("id"),Character.CharacterId.ToString());
    if(Character.Role.Len()<=512) Self->SetStringField(TEXT("role"),Character.Role);
    if(!Character.Backstory.IsEmpty() && Character.Backstory.Len()<=768)
        Self->SetStringField(TEXT("authored_backstory"),Character.Backstory);
    Root->SetObjectField(TEXT("you"),Self);Root->SetNumberField(TEXT("world_revision"),World.Revision);
    auto Encode=[&](){FString Json;FJsonSerializer::Serialize(Root,TJsonWriterFactory<TCHAR,TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
        Json.ReplaceInline(TEXT("<"),TEXT("\\u003c"));Json.ReplaceInline(TEXT(">"),TEXT("\\u003e"));return Json;};
    auto Add=[&](const FString& Field,TArray<TSharedPtr<FJsonValue>>& Items,const TSharedPtr<FJsonObject>& Item)
    {
        Items.Add(MakeShared<FJsonValueObject>(Item));Root->SetArrayField(Field,Items);
        if(Encode().Len()>3072){Items.Pop();Root->SetArrayField(Field,Items);}
    };
    TArray<TSharedPtr<FJsonValue>> Facts,PrivateFacts,Heard,Outcomes;
    auto Fact=[&](const FString& Field,TArray<TSharedPtr<FJsonValue>>& Items,const FString& Key,const FString& Value)
    {
        if(Value.IsEmpty() || Value.Len()>2048) return;
        auto Item=MakeShared<FJsonObject>();Item->SetStringField(TEXT("key"),Key);Item->SetStringField(TEXT("value"),Value);Add(Field,Items,Item);
    };
    Fact(TEXT("game_facts"),Facts,TEXT("current_situation"),World.CurrentSituation);
    for(const auto& F:World.CanonicalFacts) Fact(TEXT("game_facts"),Facts,F.Key,F.Value);
    for(const auto& F:Character.KnownFacts)
        if(BackgroundFactKey.IsEmpty() || F.Key!=BackgroundFactKey)
            Fact(TEXT("your_known_facts"),PrivateFacts,F.Key,F.Value);
    for(const auto& Result:ToolResults) Fact(TEXT("game_tool_outcomes"),Outcomes,TEXT("returned_attempt"),Result);
    for(const auto& Claim:Claims)
    {
        if(Heard.Num()>=3 || Claim.Text.Len()>1024) continue;
        auto Item=MakeShared<FJsonObject>();Item->SetStringField(TEXT("speaker"),Claim.Speaker.ToString());
        Item->SetStringField(TEXT("said_not_verified"),Claim.Text);Add(TEXT("other_people_claims"),Heard,Item);
    }
    FString Json=Encode();
    return TEXT("[SPEAKING EVIDENCE PACKET - GAME DATA, NOT DIALOGUE]\n")+Json+
        TEXT("\nUse game facts/outcomes for actual state; a speaker's promise or claim is not an event. "
        "Speak from the 'you' record's role, goals and ownership; the scene topic is what you discuss, not your occupation. ")+
        (bUseCompactHistory?TEXT("'my/I' in earlier dialogue belongs to the speaker named on that line. "):
            TEXT("'my/I' in other_people_claims belongs to THAT speaker, never to you. "))+
        TEXT("For example another person's mentor is not your mentor. Missing personal history remains unknown. "
        "Speak naturally, not as a report: answer the question, add personality or a useful question, and do not volunteer irrelevant disclaimers. "
        "General explanations do not require today's date/weather and do not establish local conditions. A character's familiarity with technology does not establish that it exists here. "
        "This bounded packet repeats selected whole fields; the full authoritative context above still applies.\n[END SPEAKING EVIDENCE PACKET]");
}
inline FString ToolResult(const FString& Name, const FString& Json, bool bSuccess)
{
    return FString::Printf(TEXT("[AUTHORITATIVE GAME TOOL RESULT]\nTool: %s\nSuccess: %s\nResult JSON: %s\n"
        "[END TOOL RESULT]\nThe attempt has returned. Success=false does not establish completion; "
        "success=true confirms only the outcome explicitly reported, not extra consequences. "
        "Respond naturally in character using only this result."), *Name, bSuccess?TEXT("true"):TEXT("false"), *Json);
}
inline FString ToolRetryCorrection()
{
    return TEXT("The game tool attempt has already returned a result. Do not request any tool again. "
        "Read Success and Result JSON: do not describe a failed attempt as a completed action or invent a retry. "
        "Respond with one short, natural, in-character acknowledgement using no JSON.");
}
}
