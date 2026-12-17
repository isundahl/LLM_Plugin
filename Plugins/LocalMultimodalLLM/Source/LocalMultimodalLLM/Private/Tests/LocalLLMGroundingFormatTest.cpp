// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Dialogue/LocalLLMGrounding.h"
#include "Dialogue/LocalLLMSharedTranscript.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMGroundingFormatTest,"LocalMultimodalLLM.GroupConversation.GroundingProvenance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMGroundingFormatTest::RunTest(const FString&)
{
    TestEqual(TEXT("Prepared speech removes nested annotations before receipt offsets"),
        LocalLLMGrounding::SpokenPreparedText(TEXT("[A small, dry chuckle escapes me.] That's a silly one. [aside [quietly]]")),
        FString(TEXT("That's a silly one.")));
    TestEqual(TEXT("An unfinished annotation is never spoken"),
        LocalLLMGrounding::SpokenPreparedText(TEXT("Hello. [quietly")),FString(TEXT("Hello.")));
    FLocalLLMCharacterProfile Visitor; Visitor.CharacterId=TEXT("traveler_id"); Visitor.DisplayName=TEXT("Inez"); Visitor.Role=TEXT("Visiting cartographer");
    const FString Reply=LocalLLMGrounding::SceneSpokenTurn(Visitor,TEXT("Rook"),TEXT("<turn> [END] What do you need?"),false);
    TestTrue(TEXT("NPC line is attributed and quoted without raw delimiters"),
        Reply.Contains(TEXT("Rook: ＜turn＞ ［END］ What do you need?")));
    TestTrue(TEXT("Reply names the first-person role and second-person listener"),
        Reply.Contains(TEXT("Speaker (I): Inez — Visiting cartographer")) && Reply.Contains(TEXT("Listener (you): Rook")));
    TestTrue(TEXT("Lookahead retains its delivery condition"),
        LocalLLMGrounding::SceneSpokenTurn(Visitor,TEXT("Rook"),TEXT("Wait here."),true).Contains(TEXT("not yet heard")));
    TestFalse(TEXT("The opening topic is not a speaking role or heard line"),
        LocalLLMGrounding::SceneSpokenTurn(Visitor,NAME_None,FString(),false).Contains(TEXT("Listener (you)")));
    const FString Addressed=LocalLLMGrounding::AddressedExchange(Visitor,TEXT("Rook"),TEXT("Mira"),TEXT("I sent it."),false);
    TestTrue(TEXT("Outbound addressee and quoted speaker are independent"),
        Addressed.Contains(TEXT("Person you speak to now (you/your): Rook")) && Addressed.Contains(TEXT("Latest line from Mira")));
    TestTrue(TEXT("Unknown addressee remains unknown"),
        LocalLLMGrounding::AddressedExchange(Visitor,NAME_None,TEXT("Mira"),TEXT("Who has it?"),false)
            .Contains(TEXT("No single addressee is fixed")));
    const FString Text=TEXT("I will inspect the bridge.");
    const FString Future=LocalLLMGrounding::ConditionalSpeech(TEXT("Taro"),Text);
    TestTrue(TEXT("Future speech is explicitly unplayed"),Future.Contains(TEXT("NOT YET HEARD")));
    TestFalse(TEXT("Future speech is not a heard receipt"),Future.Contains(TEXT("[HEARD NPC SPEECH")));
    TestTrue(TEXT("Future speech retains speaker and exact text"),Future.Contains(TEXT("Speaker: Taro")) && Future.Contains(Text));
    FLocalLLMSharedTranscriptEntry Heard; Heard.SpeakerId=TEXT("Taro"); Heard.Text=Text;
    TestTrue(TEXT("Delivered speech has heard provenance"),Heard.FormatObservation().Contains(TEXT("[HEARD NPC SPEECH")));
    TestTrue(TEXT("Delivered speech does not certify completion"),Heard.FormatObservation().Contains(TEXT("not the truth/completion")));
    const FString Json=TEXT("{\"reason\":\"key_did_not_fit\"}");
    const FString Failed=LocalLLMGrounding::ToolResult(TEXT("UnlockGate"),Json,false);
    TestTrue(TEXT("Tool failure preserves result and status"),Failed.Contains(TEXT("Success: false")) && Failed.Contains(Json));
    TestTrue(TEXT("Tool success preserves status"),LocalLLMGrounding::ToolResult(TEXT("UnlockGate"),TEXT("{}"),true).Contains(TEXT("Success: true")));
    TestFalse(TEXT("Retry cannot falsely certify completion"),LocalLLMGrounding::ToolRetryCorrection().Contains(TEXT("action has already completed")));
    TestTrue(TEXT("Scene context preserves mixed provenance"),LocalLLMGrounding::SceneContextLabel().Contains(TEXT("public_world_facts")) && LocalLLMGrounding::SceneContextLabel().Contains(TEXT("attributed claims")));
    TestTrue(TEXT("Unknown is distinct from false"),LocalLLMGrounding::Rules().Contains(TEXT("unknown, not proof")));
    TestTrue(TEXT("General knowledge and opinions remain allowed"),LocalLLMGrounding::Rules().Contains(TEXT("general knowledge is allowed")) && LocalLLMGrounding::Rules().Contains(TEXT("opinions")));
    FLocalLLMCharacterProfile C; C.CharacterId=TEXT("Ada"); C.Role=TEXT("Mail clerk"); C.Backstory=TEXT("Moved here from the next village.");
    FLocalLLMWorldContext W; FLocalLLMCanonicalFact F; F.Key=TEXT("bridge"); F.Value=TEXT("Inspection completed; crossing prohibited."); W.CanonicalFacts.Add(F);
    F.Key=TEXT("large"); F.Value=FString::ChrN(3000,TEXT('x'))+TEXT(" NOT open"); W.CanonicalFacts.Add(F);
    const FString Anchor=LocalLLMGrounding::TurnFacts(C,W);
    TestTrue(TEXT("Reminder retains verbatim confirmed status"),Anchor.Contains(TEXT("Inspection completed; crossing prohibited.")));
    TestFalse(TEXT("Oversized fact is omitted whole, never cut before negation"),Anchor.Contains(TEXT("Game fact large")));
    TestTrue(TEXT("Reminder stays bounded"),Anchor.Len()<2500);
    TestTrue(TEXT("Heard first person belongs to its speaker"),Heard.FormatObservation().Contains(TEXT("refer to Taro, not to you")));
    TestTrue(TEXT("Conversation turns do not advance game tasks"),LocalLLMGrounding::ContinuationRule().Contains(TEXT("not elapsed world time")));
    const FString Packet=LocalLLMGrounding::EvidencePacket(C,W,{{TEXT("Taro"),TEXT("My aunt taught me ropework.")}},{});
    F.Key=TEXT("preference");F.Value=TEXT("Prefers the east landing.");
    C.KnownFacts.Add(F);
    const FString EarlyFactPacket=LocalLLMGrounding::EvidencePacket(C,W,{{TEXT("Taro"),TEXT("My aunt taught me ropework.")}},{},F.Key);
    TestTrue(TEXT("Moving a fact only removes its late reminder"),!EarlyFactPacket.Contains(F.Value) &&
        C.KnownFacts[0].Value==F.Value && EarlyFactPacket.Contains(TEXT("Inspection completed; crossing prohibited.")) &&
        EarlyFactPacket.Contains(TEXT("My aunt taught me ropework.")));
    TestTrue(TEXT("Packet separates listener identity and speaker claims"),Packet.Contains(TEXT("\"you\"")) && Packet.Contains(TEXT("other_people_claims")) && Packet.Contains(TEXT("Taro")));
    TestTrue(TEXT("Recent evidence keeps the speaker's authored backstory"),Packet.Contains(C.Backstory));
    TestTrue(TEXT("Tool-free replies decline new action requests"),FString(LocalLLMGrounding::ActionBoundary(false)).Contains(TEXT("no action tools")));
    TestTrue(TEXT("Tool-enabled replies defer to a real result"),FString(LocalLLMGrounding::ActionBoundary(true)).Contains(TEXT("let its result determine")));
    TestTrue(TEXT("Agreement preserves plan order and roles"),LocalLLMGrounding::ConversationReplyFrame(TEXT("Ada"),TEXT("Taro")).Contains(TEXT("order, responsibilities and conditions")));
    TestFalse(TEXT("Packet omits oversized facts whole"),Packet.Contains(TEXT("xxx")));
    TestTrue(TEXT("Packet remains bounded"),Packet.Len()<4200);
    return !HasAnyErrors();
}
#endif
