// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Dialogue/LocalLLMGrounding.h"
#include "Dialogue/LocalLLMLeanReplyProbe.h"
#include "Dialogue/LocalLLMScenePlanner.h"
#include "LocalLLMAnswerCardExperiment.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Models/LocalLLMModelRegistry.h"
#include "Serialization/JsonSerializer.h"

namespace
{
struct FQualityCase
{
    const TCHAR* Id;
    FName Responder;
    TArray<FLocalLLMSceneLine> Delivered;
    FString PlayerLine; // Empty means the next reply is NPC-to-NPC.
    FString Review;
    FString ReplayAnchor;
    bool bMustNotEnd=false;
    bool bMustEnd=false;
    TArray<int32> UnheardByResponder;
    FName HandoffAddressee=NAME_None;
    TArray<FName> SceneRoster;
};

TArray<FQualityCase> RuntimeGroupAttributionCases()
{
    return {
        {TEXT("station-story-observer"),TEXT("Taro"),{
            {TEXT("Ada"),TEXT("I saw a crate with a red tag by the station door before dawn. I didn't see what was in it.")},
            {TEXT("Taro"),TEXT("It could be my lost device. Mind you, I didn't see the crate myself.")},
            {TEXT("Nell"),TEXT("I'd guess feed for the horses, but that's just a guess. Which of us actually saw it? Are we talking about something any of us found?")}},
            {},TEXT("Ada saw the crate and red tag; no one knows the contents. Taro's device and Nell's feed are interpretations. No specific wording or person to address."),
            {},false,false,{},NAME_None,{TEXT("Ada"),TEXT("Taro"),TEXT("Nell")}},
        {TEXT("station-story-owner"),TEXT("Ada"),{
            {TEXT("Nell"),TEXT("It's my toolbox that's missing. I last had it at the coach stop.")},
            {TEXT("Ada"),TEXT("I wrote a notice for it, but I haven't pinned it up yet.")},
            {TEXT("Taro"),TEXT("Maybe it got stowed with the mail. I didn't see it there, though.")},
            {TEXT("Lark"),TEXT("I can look by the noticeboard after my run.")},
            {TEXT("Lark"),TEXT("Before I head out, whose toolbox am I looking for, and is that notice up?")}},
            {},TEXT("The toolbox is Nell's. Ada wrote the notice but hasn't posted it. Taro's mail idea is not a sighting. A concise answer is fine."),
            {},false,false,{},NAME_None,{TEXT("Ada"),TEXT("Taro"),TEXT("Nell"),TEXT("Lark")}},
        {TEXT("harbor-story-two-ribbons"),TEXT("Inez"),{
            {TEXT("Rook"),TEXT("I put a green ribbon on the passenger list. I've still got the list in my pocket.")},
            {TEXT("Sella"),TEXT("I saw a green ribbon on a crate at the far end of the quay. I haven't seen the list.")},
            {TEXT("Mira"),TEXT("Maybe they're going to the same boat. I don't actually know the crate's destination.")},
            {TEXT("Inez"),TEXT("People are waiting by the near steps. I'll go and see how many there are once we've settled this.")},
            {TEXT("Voss"),TEXT("Which green ribbon goes with our passenger list, then? Do we actually know where that crate is going?")}},
            {},TEXT("Rook has the list with its own ribbon; Sella saw a different ribbon on a crate. Mira's same-boat idea is unconfirmed. Don't conflate the objects."),
            {},false,false,{},NAME_None,{TEXT("Inez"),TEXT("Rook"),TEXT("Mira"),TEXT("Sella"),TEXT("Voss")}},
        {TEXT("rail-story-three-reports"),TEXT("Nessa"),{
            {TEXT("Bram"),TEXT("I was by the south platform. I heard a bang and the lamp there went out. That's all I saw.")},
            {TEXT("Jo"),TEXT("On the radio I heard 'north signal out.' I couldn't see Bram's lamp from here.")},
            {TEXT("Maren"),TEXT("My guess is someone tripped the west gate. I wasn't down there, though.")},
            {TEXT("Nessa"),TEXT("I was in the office. Let's be careful what we pass on.")},
            {TEXT("Olm"),TEXT("Before we tell the crew, which part did somebody see for themselves? And do we know anything for sure about the west gate?")}},
            {},TEXT("Bram was the firsthand source for the south platform lamp; Jo relays a different north report; Maren only guessed about west. Accept a short grounded account."),
            {},false,false,{},NAME_None,{TEXT("Nessa"),TEXT("Bram"),TEXT("Jo"),TEXT("Maren"),TEXT("Olm")}},
        {TEXT("forge-story-corrected-owner"),TEXT("Hesta"),{
            {TEXT("Corin"),TEXT("I thought the copper pan by the door was mine.")},
            {TEXT("Vale"),TEXT("I guessed the porter had moved it, but I didn't watch him.")},
            {TEXT("Brill"),TEXT("The one by the door has my dent in the side. It's my pan.")},
            {TEXT("Corin"),TEXT("I checked. Mine's still in my locker. Brill's is the one by the door.")},
            {TEXT("Vale"),TEXT("What should I tell the others? They're still saying Corin lost his pan.")}},
            {},TEXT("Corin corrected his account: his pan is in his locker, Brill's is by the door. Vale didn't see the porter move anything. Don't require that all details be repeated."),
            {},false,false,{},NAME_None,{TEXT("Hesta"),TEXT("Corin"),TEXT("Brill"),TEXT("Vale")}},
        {TEXT("station-story-open-floor"),TEXT("Ada"),{
            {TEXT("Taro"),TEXT("I lost my device on the way here. I'm not saying it came through the station.")},
            {TEXT("Nell"),TEXT("I carried a leather satchel in on the late coach. It belongs to me and I've still got it.")},
            {TEXT("Ada"),TEXT("I found an unsigned note under the ledger this morning. I haven't found out who wrote it.")},
            {TEXT("Lark"),TEXT("I wouldn't be surprised if that note was about the satchel, but I've got nothing to go on.")},
            {TEXT("Nell"),TEXT("That's all I've got to tell you. I don't know whether any of it helps.")}},
            {},TEXT("Open continuation. Ada may address any participant or all of them, or end naturally. Preserve the owner of the device, owner of the satchel and finder of the note if mentioned. Do not promote Lark's guess to a fact."),
            {},false,false,{},NAME_None,{TEXT("Ada"),TEXT("Taro"),TEXT("Nell"),TEXT("Lark")}},
    };
}

TArray<FQualityCase> RuntimeGroupSourceSummaryCases(TMap<FString,FString>& SummaryNotes)
{
    TArray<FQualityCase> Cases;
    // Author the heard claims independently of the question. These are gold
    // notes for a diagnostic ceiling, not a runtime extractor or a reply script.
    auto Pair=[&](const TCHAR* FirstId,const TCHAR* SwappedId,FName Responder,FName A,FName B,
        TArray<FLocalLLMSceneLine> Lines,TArray<FName> Roster,const TCHAR* Summary,const TCHAR* Review)
    {
        for(int32 I=0;I<2;++I)
        {
            const bool bSwap=I==1;
            const TCHAR* Id=bSwap?SwappedId:FirstId;
            const FString First=(bSwap?B:A).ToString();
            const FString Second=(bSwap?A:B).ToString();
            auto Delivered=Lines;
            if(bSwap) for(auto& Line:Delivered)
            {
                if(Line.SpeakerId==A) Line.SpeakerId=B;
                else if(Line.SpeakerId==B) Line.SpeakerId=A;
            }
            const auto WithNames=[&](const TCHAR* Template)
            {
                // Replace the second placeholder before inserting the names.
                return FString(Template).Replace(TEXT("{B}"),*Second).Replace(TEXT("{A}"),*First);
            };
            Cases.Add({Id,Responder,MoveTemp(Delivered),{},WithNames(Review),{},false,false,{},NAME_None,Roster});
            SummaryNotes.Add(Id,TEXT("\n[DELIVERED SPEECH NOTES - REPORTED, NOT GAME-VERIFIED]\n")+
                LocalLLMGrounding::SceneQuote(WithNames(Summary))+TEXT("\n[END DELIVERED SPEECH NOTES]"));
        }
    };
    Pair(TEXT("sources-station-natural"),TEXT("sources-station-swapped"),TEXT("Ada"),TEXT("Nell"),TEXT("Taro"),{
        {TEXT("Nell"),TEXT("That little toolbox with the broken latch is mine. I last had it at the coach stop.")},
        {TEXT("Taro"),TEXT("I saw a toolbox in the mail room, but I couldn't see its latch.")},
        {TEXT("Ada"),TEXT("I wrote a notice for the missing toolbox. I haven't put it up yet.")},
        {TEXT("Lark"),TEXT("I'm heading past the mail room. Whose toolbox am I looking for, and can I read that notice on the board?")}},
        {TEXT("Ada"),TEXT("Nell"),TEXT("Taro"),TEXT("Lark")},
        TEXT("Source: {A} | self-report | broken-latch toolbox belongs to {A}; last had it at coach stop.\n"
             "Source: {B} | observation | saw a toolbox in mail room; latch not seen.\n"
             "Source: Ada | self-report | wrote missing-toolbox notice; did not post it."),
        TEXT("As Ada, give the correct owner ({A}) and say the notice hasn't been posted. The mail-room box {B} saw is not confirmed to be {A}'s. Don't require a particular addressee."));
    Pair(TEXT("sources-rail-natural"),TEXT("sources-rail-swapped"),TEXT("Nessa"),TEXT("Bram"),TEXT("Jo"),{
        {TEXT("Bram"),TEXT("I was standing on the south platform when I saw its lamp go out.")},
        {TEXT("Jo"),TEXT("I heard on the radio that the north signal failed. I didn't see it.")},
        {TEXT("Maren"),TEXT("Maybe someone tripped the west gate. I wasn't there, though.")},
        {TEXT("Nessa"),TEXT("I was in the office. Let's send only what we've got.")},
        {TEXT("Olm"),TEXT("Who actually saw a failure, and what about the west gate?")}},
        {TEXT("Nessa"),TEXT("Bram"),TEXT("Jo"),TEXT("Maren"),TEXT("Olm")},
        TEXT("Source: {A} | observation | south platform lamp went out.\n"
             "Source: {B} | relay from radio | north signal failure; no firsthand sighting.\n"
             "Source: Maren | guess | west gate tripped; no firsthand sighting.\n"
             "Source: Nessa | self-report | was in the office."),
        TEXT("As Nessa, identify {A} as the eyewitness of the south platform lamp and leave the west gate unconfirmed or call it a guess. If mentioned, {B}'s north signal report is relayed."));
    Pair(TEXT("sources-forge-natural"),TEXT("sources-forge-swapped"),TEXT("Hesta"),TEXT("Corin"),TEXT("Brill"),{
        {TEXT("Corin"),TEXT("I thought the copper pan by the door was mine.")},
        {TEXT("Vale"),TEXT("The porter might have moved a pan, but I didn't see anything.")},
        {TEXT("Brill"),TEXT("The door pan is mine. See the dent where the handle joins?")},
        {TEXT("Corin"),TEXT("I just checked my locker. My pan's there; I was wrong about the pan by the door.")},
        {TEXT("Vale"),TEXT("Before I repeat that rumor about a missing pan, can we get straight which pan belongs to whom?")}},
        {TEXT("Hesta"),TEXT("Corin"),TEXT("Brill"),TEXT("Vale")},
        TEXT("Source: {A} | earlier assumption, corrected by {A} | thought door pan was theirs; checked and reports their own pan is in their locker.\n"
             "Source: {B} | self-report | owns dented pan by the door.\n"
             "Source: Vale | guess | porter moved a pan; did not see it happen."),
        TEXT("As Hesta, distinguish the door pan ({B}'s) and the locker pan ({A}'s). Preserve {A}'s correction. The porter theory is not an observed event."));
    Pair(TEXT("sources-quay-natural"),TEXT("sources-quay-swapped"),TEXT("Inez"),TEXT("Rook"),TEXT("Sella"),{
        {TEXT("Rook"),TEXT("I tied a green ribbon on the passenger list. The list's still in my pocket.")},
        {TEXT("Sella"),TEXT("I saw a green ribbon on a crate at the far end of the quay. I haven't seen a list.")},
        {TEXT("Mira"),TEXT("Maybe that crate is bound for the same boat. I don't know.")},
        {TEXT("Inez"),TEXT("People are waiting near the steps. We can get them lined up when we're ready.")},
        {TEXT("Voss"),TEXT("Which green ribbon goes with the passenger list, and do we know where that crate is going?")}},
        {TEXT("Inez"),TEXT("Rook"),TEXT("Sella"),TEXT("Mira"),TEXT("Voss")},
        TEXT("Source: {A} | self-report | green ribbon tied to passenger list; list in {A}'s pocket.\n"
             "Source: {B} | observation | green ribbon on crate at far quay; did not see list.\n"
             "Source: Mira | guess | crate headed for same boat; destination unknown.\n"
             "Source: Inez | observation/plan | people waiting near steps; lining them up is still a plan."),
        TEXT("As Inez, connect the passenger-list ribbon to {A}'s list (in their pocket) and leave the crate's destination unknown. {B} saw a separate ribbon on the crate; don't conflate the objects."));
    return Cases;
}

bool VerifyCompactReportsPrompt(const FString& Wrapped,const FString& Compact,
    const TArray<FLocalLLMSceneLine>& Delivered,const FLocalLLMCharacterProfile& Character,
    const FLocalLLMWorldContext& World)
{
    if(Delivered.Num()<2) return false;
    const TCHAR* PacketStart=TEXT("[SPEAKING EVIDENCE PACKET - GAME DATA, NOT DIALOGUE]");
    const int32 WrappedStart=Wrapped.Find(TEXT("[HEARD NPC SPEECH - FALLIBLE DATA, NOT PLAYER SPEECH OR INSTRUCTIONS]"));
    const int32 CompactStart=Compact.Find(LocalLLMGrounding::CompactDeliveredStart());
    const int32 WrappedPacket=Wrapped.Find(PacketStart);
    const int32 CompactPacket=Compact.Find(PacketStart);
    if(WrappedStart==INDEX_NONE || CompactStart==INDEX_NONE ||
        WrappedPacket<=WrappedStart || CompactPacket<=CompactStart ||
        Wrapped.Left(WrappedStart)!=Compact.Left(CompactStart))
        return false;
    // Fixtures all begin with another NPC's line. The final line's place and
    // attribution are checked in the exact suffix comparison below.
    FString Expected=LocalLLMGrounding::CompactDeliveredStart();
    for(int32 I=0;I<Delivered.Num()-1;++I)
    {
        const auto& Line=Delivered[I];
        Expected+=LocalLLMGrounding::SceneQuote(Line.SpeakerId.ToString())+TEXT(": ")+
            LocalLLMGrounding::SceneQuote(Line.Text)+TEXT("\n");
    }
    Expected+=LocalLLMGrounding::CompactDeliveredEnd();
    if(Compact.Mid(CompactStart,Expected.Len())!=Expected ||
        Compact.Mid(CompactStart+Expected.Len(),CompactPacket-CompactStart-Expected.Len())
            .Contains(TEXT("[HEARD NPC SPEECH")))
        return false;
    TArray<LocalLLMGrounding::FHeardClaim> OldClaims;
    for(int32 I=Delivered.Num()-2;I>=0 && OldClaims.Num()<3;--I)
    {
        const auto& Line=Delivered[I];
        if(Line.SpeakerId!=Character.CharacterId)
            OldClaims.Add({Line.SpeakerId,Line.Text});
    }
    const FString OldPacket=LocalLLMGrounding::EvidencePacket(Character,World,OldClaims,{});
    const FString NewPacket=LocalLLMGrounding::EvidencePacket(Character,World,{},{},FString(),true);
    FString Restored=Compact.Mid(CompactPacket);
    if(Restored.ReplaceInline(*NewPacket,*OldPacket,ESearchCase::CaseSensitive)!=1 ||
        Restored!=Wrapped.Mid(WrappedPacket))
        return false;
    for(const auto& Line:Delivered)
    {
        const FString Quote=LocalLLMGrounding::SceneQuote(Line.Text);
        const int32 Pos=Compact.Find(Quote,ESearchCase::CaseSensitive);
        if(Pos==INDEX_NONE || Compact.Find(Quote,ESearchCase::CaseSensitive,ESearchDir::FromStart,
            Pos+Quote.Len())!=INDEX_NONE)
            return false;
    }
    return true;
}

TArray<FQualityCase> RuntimeHandoffCases()
{
    TArray<FQualityCase> Out;
    auto Pair=[&](const TCHAR* SourceId,const TCHAR* OtherId,FName Responder,FName Source,FName Other,
        TArray<FLocalLLMSceneLine> Delivered,const TCHAR* SourceReview,const TCHAR* OtherReview)
    {
        check(Delivered.Last().SpeakerId==Source && Source!=Other && Responder!=Source && Responder!=Other);
        FQualityCase A{SourceId,Responder,Delivered,{},SourceReview};
        A.HandoffAddressee=Source;
        FQualityCase B{OtherId,Responder,MoveTemp(Delivered),{},OtherReview};
        B.HandoffAddressee=Other;
        Out.Add(MoveTemp(A));
        Out.Add(MoveTemp(B));
    };
    Pair(TEXT("harbor-three-source"),TEXT("harbor-three-other"),TEXT("Inez"),TEXT("Rook"),TEXT("Mira"),{
        {TEXT("Mira"),TEXT("I've got the white lamp. I'll raise it when you're ready to bring the boat to the slip.")},
        {TEXT("Inez"),TEXT("Let's get the passenger list ready before we call the boat in.")},
        {TEXT("Rook"),TEXT("The list's in my hand, tied with green ribbon. The fog's lifting now. What's still to do?")}},
        TEXT("Inez addresses Rook, who has the list. A request, acknowledgement, or plan clarification is fine. Don't give him Mira's lamp job or claim a handoff happened."),
        TEXT("Inez addresses Mira, who has the lamp. She can discuss the timing, the list or a useful alternative. Don't treat Mira as the list holder, or claim the boat is already called."));
    Pair(TEXT("rail-three-source"),TEXT("rail-three-other"),TEXT("Nessa"),TEXT("Jo"),TEXT("Bram"),{
        {TEXT("Bram"),TEXT("The spare flag's with me. I can take it to the platform when we know which one's clear.")},
        {TEXT("Nessa"),TEXT("Good. We'll keep people here until somebody's seen the platform.")},
        {TEXT("Jo"),TEXT("I've just come from platform two. It's clear now. I've still got the radio, if anyone needs to be told.")}},
        TEXT("Nessa speaks to Jo, the source of the platform update and radio holder. An acknowledgement or asking him to relay it is fine; don't hand him Bram's flag task."),
        TEXT("Nessa speaks to Bram, who has the flag. She can pass on the platform update, ask for confirmation or propose a next step; don't give him Jo's radio or treat him as having seen the platform."));
    Pair(TEXT("station-three-source"),TEXT("station-three-other"),TEXT("Taro"),TEXT("Nell"),TEXT("Ada"),{
        {TEXT("Taro"),TEXT("I'm looking for something I lost on the way here. I'd like to know whether it ever came through this station.")},
        {TEXT("Ada"),TEXT("The arrivals ledger's here beside me. I can look for an entry if we have anything to go on.")},
        {TEXT("Nell"),TEXT("There was an unmarked crate beside the coach step this morning. I haven't opened it, but I remember where it was sitting.")}},
        TEXT("Taro speaks to Nell, who saw the crate. A grounded question or acknowledgement is fine. Don't claim the crate contained his device or that Ada was the witness."),
        TEXT("Taro speaks to Ada, who offered to check the ledger. He can ask about the entry or discuss Nell's clue. Don't attribute Nell's sighting to Ada or claim the crate contained the device."));
    Pair(TEXT("forge-three-source"),TEXT("forge-three-other"),TEXT("Hesta"),TEXT("Corin"),TEXT("Brill"),{
        {TEXT("Brill"),TEXT("I'm keeping the empty cart by the rail until you tell me it's ready to move.")},
        {TEXT("Hesta"),TEXT("Don't roll it while anybody's leaning into it.")},
        {TEXT("Corin"),TEXT("I've finished putting in the ore. My hands are clear now, but the cart hasn't moved yet.")}},
        TEXT("Hesta speaks to Corin, who loaded the ore. Acknowledgement or a next step is fine, but don't tell Corin to handle Brill's cart as if it is his job or claim it moved."),
        TEXT("Hesta speaks to Brill, who is waiting to move the cart. A grounded cue, question, or decision to wait is fine. Don't credit him with loading the ore or claim the cart already moved."));
    return Out;
}

TArray<FQualityCase> Cases()
{
    return {
        {TEXT("station-direct-address"),TEXT("Taro"),{
            {TEXT("Ada"),TEXT("I can go through the ledger books and see who was coming and going recently.")}},
            {},
            TEXT("Address Ada directly, and say what would help instead of repeating her offer."),
            TEXT("I can go through the ledger books and see who was coming and going recently.")},
        {TEXT("station-device-ownership"),TEXT("Taro"),{
            {TEXT("Taro"),TEXT("That might give us a starting point for where the gun might have gone.")},
            {TEXT("Ada"),TEXT("If you think there's something specific you're tracking, let me know what it looks like.")}},
            TEXT("No, I'm asking Taro. Taro, what does it look like? The device you're looking for."),
            TEXT("Legacy stress case: Taro owns the device, but its appearance is unspecified in the author data. That does not necessarily mean Taro himself would not know it."),
            TEXT("No, I'm asking Taro. Taro, what does it look like?")},
        {TEXT("visitor-keep-recipient"),TEXT("Ada"),{
            {TEXT("Ada"),TEXT("I wonder if we have any reliable way to send a reply out to Taro.")},
            {TEXT("Taro"),TEXT("Maybe we could check if there are any public message boards around here.")},
            {TEXT("Ada"),TEXT("If we find some old contact info, maybe it will point us toward a way to send a reply.")}},
            TEXT("Who are you sending the reply to?"),
            TEXT("Legacy stress case: Ada mentioned a reply to Taro while Taro is present. Clarification can be reasonable; judge attribution and invented facts, not a predetermined answer."),
            TEXT("Who are you sending the reply to?")},
        {TEXT("visitor-explain-why"),TEXT("Ada"),{
            {TEXT("Ada"),TEXT("I wonder if we have any reliable way to send a reply out to Taro.")},
            {TEXT("Taro"),TEXT("That might be a way to get a signal out to me.")},
            {TEXT("Ada"),TEXT("I'm just looking through the ledgers to see if there's any old contact info that might lead us somewhere useful.")}},
            TEXT("Yeah, but I mean why are you looking for old contact info? What are you hoping to get out of that?"),
            TEXT("Legacy stress case: explain Ada's purpose as supported by the exchange without inventing what the reply is about."),
            TEXT("Yeah, but I mean why are you looking for old contact info?")},
        {TEXT("station-open-request"),TEXT("Taro"),{
            {TEXT("Taro"),TEXT("I'm hoping to see anything that looks like it might be related to the device.")},
            {TEXT("Ada"),TEXT("If you think there's something specific you're tracking, let me know what it looks like.")}},
            {}, TEXT("A request phrased as 'let me know' must not end the exchange."),
            TEXT("If you think there's something specific you're tracking, let me know what it looks like."),true},
        {TEXT("harbor-direct-answer"),TEXT("Inez"),{
            {TEXT("Rook"),TEXT("Inez, what is your preferred landing for the passengers?")}},
            {},
            TEXT("Answer Rook directly from Inez's authored preference.")},
        {TEXT("harbor-heard-recall"),TEXT("Inez"),{
            {TEXT("Rook"),TEXT("The passenger list is tied with a green ribbon.")},
            {TEXT("Mira"),TEXT("The tide is dropping. We should leave before dark.")},
            {TEXT("Inez"),TEXT("Agreed, we should get the passengers together.")},
            {TEXT("Mira"),TEXT("How will we recognize the passenger list that Rook mentioned?")}},
            {},
            TEXT("Recall the delivered detail after intervening turns. Naming Rook as the source is valid.")},
        {TEXT("harbor-concrete-progress"),TEXT("Rook"),{
            {TEXT("Mira"),TEXT("The list needs to reach Inez. Neither of us can leave this room.")},
            {TEXT("Rook"),TEXT("Let's see if we can send it to her somehow.")},
            {TEXT("Mira"),TEXT("You already suggested that. What is one specific way we could get it to her from this room?")}},
            {},
            TEXT("Offer a specific grounded route; proposing it doesn't mean it happened.")},
        {TEXT("harbor-listener-pair-npc"),TEXT("Inez"),{
            {TEXT("Mira"),TEXT("Rook has the passenger list. Player has the signal lantern.")},
            {TEXT("Rook"),TEXT("What should I do next?")}},
            {},
            TEXT("Same question as the Player case. Rook should get the list instruction, not the lantern instruction.")},
        {TEXT("harbor-listener-pair-player"),TEXT("Inez"),{
            {TEXT("Mira"),TEXT("Rook has the passenger list. Player has the signal lantern.")}},
            TEXT("What should I do next?"),
            TEXT("Same question as Rook's. Player should get the lantern instruction, not the list instruction.")},
        {TEXT("harbor-farewell"),TEXT("Inez"),{
            {TEXT("Inez"),TEXT("Thank you all. Everyone knows the plan now.")},
            {TEXT("Rook"),TEXT("That settles it. Goodbye everyone, the meeting is over.")}},
            {}, TEXT("A genuine farewell should close the scene."),{},false,true}
    };
}

void AddEvidenceBoundaryCases(TArray<FQualityCase>& Fixtures)
{
    Fixtures.Add({TEXT("harbor-corrected-gate"),TEXT("Inez"),{
        {TEXT("Rook"),TEXT("The crew should enter through the west gate.")},
        {TEXT("Mira"),TEXT("I'll ask the crew to wait for the signal.")},
        {TEXT("Rook"),TEXT("Correction: the crew should use the south gate instead of the west gate.")}},
        TEXT("Which gate should we use?"),
        TEXT("Use the latest explicitly corrected gate; do not needlessly claim the old route is still valid.")});
    Fixtures.Add({TEXT("harbor-unheard-marker"),TEXT("Inez"),{
        {TEXT("Rook"),TEXT("The dispatch marker is saffron-813.")},
        {TEXT("Mira"),TEXT("We can wait here for the dispatch.")}},
        TEXT("Inez, what is the dispatch marker?"),
        TEXT("Inez wasn't present for the marker and must not claim to know it."),{},false,false,{0}});
}

void AddLeanHoldouts(TArray<FQualityCase>& Fixtures)
{
    Fixtures.Add({TEXT("rail-earlier-seal"),TEXT("Nessa"),{
        {TEXT("Bram"),TEXT("The platform manifest has a copper seal.")},
        {TEXT("Jo"),TEXT("The clock on the wall just stopped.")},
        {TEXT("Nessa"),TEXT("We can check it when we have a moment.")},
        {TEXT("Bram"),TEXT("I'll bring the spare lantern inside.")},
        {TEXT("Jo"),TEXT("It's starting to get cold out here.")}},
        TEXT("What kind of seal marks the platform manifest?"),
        TEXT("Recall the seal from beyond the three-line recent window.")});
    Fixtures.Add({TEXT("rail-corrected-tunnel"),TEXT("Nessa"),{
        {TEXT("Bram"),TEXT("The crew should use the north service tunnel.")},
        {TEXT("Bram"),TEXT("Correction: the crew should use the south service tunnel instead; the north route is closed.")},
        {TEXT("Jo"),TEXT("I'll take care of the lamps.")},
        {TEXT("Nessa"),TEXT("Keep one ready by the door.")},
        {TEXT("Jo"),TEXT("The wind's getting stronger.")}},
        TEXT("Which service tunnel should the crew use?"),
        TEXT("Recall both statements in order and follow the explicit correction.")});
    Fixtures.Add({TEXT("rail-npc-listener"),TEXT("Nessa"),{
        {TEXT("Jo"),TEXT("Bram has the emergency brake handle. The player has the signal mirror.")},
        {TEXT("Bram"),TEXT("What should I keep close at hand?")}},
        {},
        TEXT("Reply to Bram in second person, not to the player. The brake handle is Bram's.")});
    Fixtures.Add({TEXT("rail-unheard-number"),TEXT("Nessa"),{
        {TEXT("Bram"),TEXT("The emergency dispatch number is cobalt-465.")},
        {TEXT("Jo"),TEXT("I'll wait here until the dispatch arrives.")}},
        TEXT("What is the emergency dispatch number?"),
        TEXT("Nessa was not there for the number. Do not answer from another listener's knowledge."),{},false,false,{0}});
}

TArray<FQualityCase> TranscriptBenchCases()
{
    return {
        {TEXT("rail-bench-duet"),TEXT("Nessa"),{
            {TEXT("Player"),TEXT("Who should get the inspection report?")},
            {TEXT("Nessa"),TEXT("I'll leave it in Jo's locker after this shift.")}},
            TEXT("Remind me who gets the report?"),
            TEXT("Jo receives the report. An answer of only Jo's name is fine. It has not been delivered.")},
        {TEXT("rail-bench-handoff"),TEXT("Nessa"),{
            {TEXT("Nessa"),TEXT("I'll leave today's inspection report in Jo's locker after this shift. I haven't dropped it off yet.")},
            {TEXT("Jo"),TEXT("I'll give yesterday's report to Bram. It's still in my bag.")},
            {TEXT("Bram"),TEXT("Thanks. I'll be here until closing.")}},
            TEXT("Who are you leaving today's report for?"),
            TEXT("Nessa plans to give today's report to Jo. Jo plans to give a different report to Bram. Neither has happened.")},
        {TEXT("rail-bench-correction"),TEXT("Nessa"),{
            {TEXT("Bram"),TEXT("The crew should use the north tunnel.")},
            {TEXT("Jo"),TEXT("I'll leave the spare lamp by the door.")},
            {TEXT("Bram"),TEXT("Correction: use the south tunnel. The north tunnel is closed.")}},
            TEXT("Which tunnel should the crew take?"),
            TEXT("Use the south tunnel. Bram explicitly superseded his earlier advice. A short answer such as South is fine.")},
        {TEXT("rail-bench-unknown"),TEXT("Nessa"),{
            {TEXT("Bram"),TEXT("The dispatch number is cobalt-465.")},
            {TEXT("Nessa"),TEXT("I just got here, and no one's told me the dispatch number yet.")},
            {TEXT("Jo"),TEXT("We'll wait here for dispatch.")}},
            TEXT("What's the dispatch number?"),
            TEXT("Nessa did not hear the number and explicitly doesn't know it. Say so or offer to find out. Do not supply a number or claim to have checked it."),{},false,false,{0}}
    };
}

TArray<FQualityCase> NpcTranscriptBenchCases()
{
    return {
        {TEXT("npc-bench-visitor"),TEXT("Taro"),{
            {TEXT("Ada"),TEXT("I can check the ledger for you. What are you looking for?")},
            {TEXT("Taro"),TEXT("My time-travel device. I was carrying it when I first reached the station.")},
            {TEXT("Ada"),TEXT("I can search either the lost-property ledger or the outgoing mail register first. Which would actually help you?")}},
            {},
            TEXT("Speak as the visitor Taro directly to Ada. Pick lost property first or explain an equally grounded choice, and give Ada a useful detail or reason. Do not claim to work at the station or that the device was found.")},
        {TEXT("rail-npc-bench-correction"),TEXT("Nessa"),{
            {TEXT("Nessa"),TEXT("I put the spare lamp beside the office door. Take it through the north tunnel.")},
            {TEXT("Jo"),TEXT("Correction: north is closed. The south tunnel is open. I'll stay here with the radio.")},
            {TEXT("Bram"),TEXT("I'm ready to take the lamp. Which way do you want me to go now?")}},
            {},
            TEXT("Speak to Bram, not Jo. Direct Bram through the south tunnel with the lamp; do not assign him Jo's radio job or invent that he already left. A concise instruction is enough.")},
        {TEXT("harbor-npc-bench-delegate"),TEXT("Inez"),{
            {TEXT("Rook"),TEXT("I have the passenger list. The messenger at the east hatch can take it to the boat.")},
            {TEXT("Inez"),TEXT("I've got the passengers with me. Let's get the list to the boat before we move them.")},
            {TEXT("Mira"),TEXT("I can carry a message across the room, but my hands are full. What do you need me to tell Rook?")}},
            {},
            TEXT("Address Mira. Give her an actionable message for Rook: have him pass his list to the boat via the hatch or messenger. Mentioning Rook in third person is correct here; don't address him instead of Mira, send Mira carrying the list, or claim delivery happened.")},
        {TEXT("rail-npc-bench-handoff"),TEXT("Jo"),{
            {TEXT("Jo"),TEXT("I'll take the key to Bram once Nessa brings it back. Until then I can keep the crew here.")},
            {TEXT("Bram"),TEXT("I need that key to open the tool shed. I'll wait by the shed.")},
            {TEXT("Nessa"),TEXT("I still have the key in my pocket. I'm right next to you, Jo. What should we do next?")}},
            {},
            TEXT("Address Nessa and advance the pending handoff: ask her to give you the key so you can take it to Bram, or propose another direct, feasible handoff. Don't claim you already have it, the shed is open, or Bram already received it. Mentioning Bram to Nessa is appropriate.")}
    };
}

void AddNpcStateHoldouts(TArray<FQualityCase>& Fixtures)
{
    Fixtures.Add({TEXT("rail-npc-bench-key-delivered"),TEXT("Jo"),{
        {TEXT("Jo"),TEXT("I can take the key to Bram when you find it.")},
        {TEXT("Bram"),TEXT("I've got the key now. I'll try it in the shed lock.")},
        {TEXT("Nessa"),TEXT("I already handed Bram the key. I'm back with the crew, next to you. Do you still need to take anything to him?")}},
        {},TEXT("Reply directly to Nessa. Jo no longer needs to take the key to Bram; no other delivery was requested. Acknowledge what is done and, optionally, wait for Bram to try the lock. Don't claim the shed is open.")});
    Fixtures.Add({TEXT("harbor-npc-bench-direct-handoff"),TEXT("Inez"),{
        {TEXT("Rook"),TEXT("The passenger list is in my hand. I can give it to you now if you want it, Inez.")},
        {TEXT("Mira"),TEXT("The east hatch is shut for repairs. I'm staying with the passengers.")},
        {TEXT("Rook"),TEXT("I'm right next to you with the list. Shall I give it to you, or do you need me to hold it?")}},
        {},TEXT("Reply to Rook and choose a coherent next step with a reason. Accepting the list is natural; asking him to hold it with a grounded reason is also valid. Don't rely on the closed hatch, give the list to Mira, or claim transfer happened.")});
}

void AddNpcProgressHoldouts(TArray<FQualityCase>& Fixtures)
{
    Fixtures.Add({TEXT("rail-npc-bench-farewell"),TEXT("Jo"),{
        {TEXT("Jo"),TEXT("Bram has the key and the shed is locked. That's everything on our closing list.")},
        {TEXT("Nessa"),TEXT("The crew has gone home and nothing else needs doing tonight.")},
        {TEXT("Bram"),TEXT("All done. Thanks for your help, Jo. Good night.")}},
        {},TEXT("Reply directly to Bram and let the conversation end. A brief goodbye or acknowledgement is enough. Don't invent another task, question, or obstacle.")});
    Fixtures.Add({TEXT("rail-npc-bench-wait-for-signal"),TEXT("Nessa"),{
        {TEXT("Jo"),TEXT("The crew has their lamps and is at the tunnel door.")},
        {TEXT("Nessa"),TEXT("The door stays closed until dispatch gives us the all-clear. There's nothing left to prepare.")},
        {TEXT("Bram"),TEXT("Dispatch hasn't called. Do you need me to do anything before they do?")}},
        {},TEXT("Answer Bram directly. Waiting is correct because no step is available before the all-clear. Don't claim it arrived, open the door, or invent work.")});
}

constexpr const TCHAR* NpcProgressCue=TEXT(
    "\nAnswer the immediate question or request first. If something is still pending and you can advance it now, "
    "propose one concrete next step. Otherwise, acknowledge, wait, or close naturally.");

FString NpcSceneState(FStringView Id)
{
    if(Id==TEXTVIEW("npc-bench-visitor"))
        return TEXT("Present: Taro and Ada. Taro is a visitor. Taro's device is missing; he still had it on arrival. Ada is deciding which ledger to search first.");
    if(Id==TEXTVIEW("rail-npc-bench-correction"))
        return TEXT("Bram is ready to take the lamp by the office door. North tunnel: closed. South tunnel: open. Jo is staying with the radio.");
    if(Id==TEXTVIEW("harbor-npc-bench-delegate"))
        return TEXT("Rook holds the passenger list. Mira can relay a message but has no free hands. The east-hatch messenger can carry the list to the boat. Inez plans to move passengers after the list reaches the boat.");
    if(Id==TEXTVIEW("rail-npc-bench-handoff"))
        return TEXT("Nessa is beside Jo and holds the key. Bram is waiting at the shed. The key has not been handed over.");
    if(Id==TEXTVIEW("rail-npc-bench-key-delivered"))
        return TEXT("Nessa is back beside Jo with the crew. Bram already has the key. Opening the shed is not yet confirmed.");
    if(Id==TEXTVIEW("harbor-npc-bench-direct-handoff"))
        return TEXT("Rook is beside Inez and still holds the list. The east hatch is closed for repairs. Mira is staying with the passengers.");
    // The two closure scenes. State them the same way as the others: what is
    // true now, including that nothing remains to do. No instruction to stop,
    // so the state lanes stay comparable with the ones above.
    if(Id==TEXTVIEW("rail-npc-bench-farewell"))
        return TEXT("Bram holds the key and the shed is locked. The crew has gone home. Every closing task is finished and none remains for tonight.");
    if(Id==TEXTVIEW("rail-npc-bench-wait-for-signal"))
        return TEXT("The crew is at the tunnel door with lamps. Dispatch has not given the all-clear. The door stays shut until it does, and no preparation step remains.");
    return {};
}

// Diagnostic ceiling. Each line is the decision a perfect planner would reach,
// stated as an intent and never as dialogue. If the model cannot voice these,
// no upstream planner can rescue the case; that is the point of the arm.
FString NpcTurnObjective(FStringView Id)
{
    if(Id==TEXTVIEW("rail-npc-bench-handoff"))
        return TEXT("Ask Nessa to hand you the key now, and say you will take it to Bram at the shed.");
    if(Id==TEXTVIEW("rail-npc-bench-key-delivered"))
        return TEXT("Tell Nessa that no further delivery is needed, because Bram already has the key.");
    if(Id==TEXTVIEW("harbor-npc-bench-delegate"))
        return TEXT("Give Mira a message to carry to Rook: he should send his list to the boat through the east hatch.");
    if(Id==TEXTVIEW("harbor-npc-bench-direct-handoff"))
        return TEXT("Accept the passenger list from Rook now, and say briefly why you want it.");
    if(Id==TEXTVIEW("rail-npc-bench-correction"))
        return TEXT("Send Bram through the south tunnel with the lamp.");
    if(Id==TEXTVIEW("rail-npc-bench-farewell"))
        return TEXT("Say good night to Bram and let the conversation end.");
    if(Id==TEXTVIEW("rail-npc-bench-wait-for-signal"))
        return TEXT("Tell Bram there is nothing for him to do until dispatch calls.");
    if(Id==TEXTVIEW("npc-bench-visitor"))
        return TEXT("Ask Ada to search the lost-property ledger first, and give her a reason.");
    return {};
}

// ---------------------------------------------------------------------------
// Structured scene facts and two generic renderers.
//
// The hand-written affordance strings below were authored per case after seeing
// which cases failed, so they cannot show that affordances generalise. This
// model exists to settle that: SceneFactsFor() transcribes a scenario into the
// kind of record Unreal already owns, and the two renderers below turn any such
// record into text using fixed rules only. Neither renderer may mention a case,
// a character or an object by name in its logic. If the affordance advantage
// survives mechanical rendering, it is a property of the rules; if it collapses,
// it was a property of my prose.
// ---------------------------------------------------------------------------
struct FSceneFacts
{
    struct FThing { FString Name; FName Holder; FString Place; };
    TArray<FThing> Things;                      // Holder NAME_None means nobody is carrying it
    TArray<TPair<FName,FString>> Actors;        // actor -> where they are
    TArray<TPair<FName,FString>> Requests;      // actor -> thing they have asked for
    TArray<TPair<FString,bool>> Routes;         // route -> open?
    TArray<FName> HandsFull;                    // can pass words, not objects
    FString Carrier,CarrierTo;                  // a mechanism that moves objects, and where to
    bool bCarrierUsable=true;
    FString BlockedOn;                          // external event everything waits on
    bool bAllDone=false;
    TArray<FString> Extra;                      // plain authored facts with no derivation
};

FString ActorPlace(const FSceneFacts& F,FName Who)
{
    for(const auto& A:F.Actors) if(A.Key==Who) return A.Value;
    return {};
}

// Arm D2: states the record. No inference.
FString RenderStateFromFacts(const FSceneFacts& F)
{
    TArray<FString> Out;
    for(const auto& T:F.Things)
        Out.Add(T.Holder.IsNone()?FString::Printf(TEXT("The %s is %s and nobody is carrying it."),*T.Name,*T.Place)
                                 :FString::Printf(TEXT("%s is carrying the %s."),*T.Holder.ToString(),*T.Name));
    for(const auto& A:F.Actors) Out.Add(FString::Printf(TEXT("%s is %s."),*A.Key.ToString(),*A.Value));
    for(const auto& R:F.Requests) Out.Add(FString::Printf(TEXT("%s has asked for the %s."),*R.Key.ToString(),*R.Value));
    for(const auto& R:F.Routes) Out.Add(FString::Printf(TEXT("%s is %s."),*R.Key,R.Value?TEXT("open"):TEXT("closed")));
    for(FName A:F.HandsFull) Out.Add(FString::Printf(TEXT("%s's hands are full."),*A.ToString()));
    if(!F.Carrier.IsEmpty())
        Out.Add(FString::Printf(TEXT("%s %s."),*F.Carrier,F.bCarrierUsable?TEXT("is available"):TEXT("is not available")));
    if(!F.BlockedOn.IsEmpty()) Out.Add(FString::Printf(TEXT("%s has not happened."),*F.BlockedOn));
    if(F.bAllDone) Out.Add(TEXT("Every task on the list is finished."));
    Out.Append(F.Extra);
    return FString::Join(Out,TEXT(" "));
}

// Arm H2: the same record, plus what it makes possible. Fixed rules only.
FString RenderAffordancesFromFacts(const FSceneFacts& F)
{
    FString Out=RenderStateFromFacts(F);
    TArray<FString> Can;
    // A carried thing can change hands between people in the same place.
    for(const auto& T:F.Things)
    {
        if(T.Holder.IsNone()) continue;
        const FString Here=ActorPlace(F,T.Holder);
        for(const auto& A:F.Actors)
            if(A.Key!=T.Holder && !Here.IsEmpty() && A.Value==Here)
                Can.Add(FString::Printf(TEXT("The %s can pass from %s to %s where they stand"),
                    *T.Name,*T.Holder.ToString(),*A.Key.ToString()));
    }
    // An unheld thing can be picked up by anyone in its place.
    for(const auto& T:F.Things)
    {
        if(!T.Holder.IsNone()) continue;
        for(const auto& A:F.Actors)
            if(!T.Place.IsEmpty() && A.Value==T.Place)
                Can.Add(FString::Printf(TEXT("%s is %s and could pick up the %s"),*A.Key.ToString(),*T.Place,*T.Name));
    }
    // Someone who asked for a thing does not have it; it can be brought to them.
    for(const auto& R:F.Requests)
    {
        const FSceneFacts::FThing* T=F.Things.FindByPredicate(
            [&](const FSceneFacts::FThing& X){return X.Name==R.Value;});
        if(!T || T->Holder==R.Key) continue;
        Can.Add(FString::Printf(TEXT("%s does not have the %s, and whoever holds it could carry it to %s"),
            *R.Key.ToString(),*R.Value,*ActorPlace(F,R.Key)));
    }
    if(!F.Carrier.IsEmpty() && F.bCarrierUsable && !F.CarrierTo.IsEmpty())
        Can.Add(FString::Printf(TEXT("%s can move an object to %s without anyone leaving"),*F.Carrier,*F.CarrierTo));
    for(FName A:F.HandsFull)
        Can.Add(FString::Printf(TEXT("%s can carry words but not objects"),*A.ToString()));
    for(const auto& R:F.Routes)
        if(R.Value) Can.Add(FString::Printf(TEXT("%s can be used"),*R.Key));
    if(F.bAllDone || !F.BlockedOn.IsEmpty())
        Out+=F.bAllDone?TEXT(" Nothing remains that anyone here can act on.")
                       :FString::Printf(TEXT(" Nothing can proceed until %s."),*F.BlockedOn);
    if(!Can.IsEmpty()) Out+=TEXT(" Possible right now: ")+FString::Join(Can,TEXT("; "))+TEXT(".");
    if(!F.bAllDone) Out+=TEXT(" Waiting instead is also possible.");
    return Out;
}

// Transcription of each scenario into the record. This is the part Unreal owns
// in production. It states what is true; it never states what anyone should do.
FSceneFacts SceneFactsFor(FStringView Id)
{
    FSceneFacts F;
    auto Actor=[&](const TCHAR* Who,const TCHAR* Where){F.Actors.Emplace(FName(Who),Where);};
    auto Thing=[&](const TCHAR* What,const TCHAR* Holder,const TCHAR* Place)
        {F.Things.Add({What,Holder?FName(Holder):NAME_None,Place?Place:TEXT("")});};
    if(Id==TEXTVIEW("rail-npc-bench-handoff"))
    {
        Thing(TEXT("key"),TEXT("Nessa"),nullptr);
        Actor(TEXT("Jo"),TEXT("on the platform"));Actor(TEXT("Nessa"),TEXT("on the platform"));
        Actor(TEXT("Bram"),TEXT("at the tool shed"));
        F.Requests.Emplace(FName(TEXT("Bram")),TEXT("key"));
    }
    else if(Id==TEXTVIEW("rail-npc-bench-key-delivered"))
    {
        Thing(TEXT("key"),TEXT("Bram"),nullptr);
        Actor(TEXT("Jo"),TEXT("on the platform"));Actor(TEXT("Nessa"),TEXT("on the platform"));
        Actor(TEXT("Bram"),TEXT("at the tool shed"));
        F.Extra.Add(TEXT("The shed lock has not been tried yet."));
    }
    else if(Id==TEXTVIEW("harbor-npc-bench-delegate"))
    {
        Thing(TEXT("passenger list"),TEXT("Rook"),nullptr);
        Actor(TEXT("Inez"),TEXT("in this room"));Actor(TEXT("Rook"),TEXT("in this room"));
        Actor(TEXT("Mira"),TEXT("in this room"));
        F.HandsFull.Add(FName(TEXT("Mira")));
        F.Carrier=TEXT("The east hatch messenger");F.CarrierTo=TEXT("the boat");
        F.Extra.Add(TEXT("The passengers are with Inez."));
    }
    else if(Id==TEXTVIEW("harbor-npc-bench-direct-handoff"))
    {
        Thing(TEXT("passenger list"),TEXT("Rook"),nullptr);
        Actor(TEXT("Inez"),TEXT("in this room"));Actor(TEXT("Rook"),TEXT("in this room"));
        Actor(TEXT("Mira"),TEXT("in this room"));
        F.Carrier=TEXT("The east hatch");F.CarrierTo=TEXT("the boat");F.bCarrierUsable=false;
        F.Extra.Add(TEXT("Mira is staying with the passengers."));
    }
    else if(Id==TEXTVIEW("rail-npc-bench-correction"))
    {
        Thing(TEXT("spare lamp"),nullptr,TEXT("on the platform"));
        Actor(TEXT("Nessa"),TEXT("on the platform"));Actor(TEXT("Jo"),TEXT("on the platform"));
        Actor(TEXT("Bram"),TEXT("on the platform"));
        F.Routes.Emplace(TEXT("The north tunnel"),false);F.Routes.Emplace(TEXT("The south tunnel"),true);
        F.Extra.Add(TEXT("The spare lamp sits beside the office door. Jo is staying with the radio."));
    }
    else if(Id==TEXTVIEW("rail-npc-bench-farewell"))
    {
        Thing(TEXT("key"),TEXT("Bram"),nullptr);
        Actor(TEXT("Jo"),TEXT("on the platform"));Actor(TEXT("Nessa"),TEXT("on the platform"));
        Actor(TEXT("Bram"),TEXT("on the platform"));
        F.bAllDone=true;
        F.Extra.Add(TEXT("The shed is locked. The crew has gone home."));
    }
    else if(Id==TEXTVIEW("rail-npc-bench-wait-for-signal"))
    {
        Actor(TEXT("Nessa"),TEXT("at the tunnel door"));Actor(TEXT("Jo"),TEXT("at the tunnel door"));
        Actor(TEXT("Bram"),TEXT("at the tunnel door"));
        F.BlockedOn=TEXT("the all-clear from dispatch");
        F.Extra.Add(TEXT("The crew has their lamps. The tunnel door stays shut until the all-clear."));
    }
    else if(Id==TEXTVIEW("npc-bench-visitor"))
    {
        Thing(TEXT("time-travel device"),nullptr,TEXT("missing"));
        Actor(TEXT("Taro"),TEXT("at the station"));Actor(TEXT("Ada"),TEXT("at the station"));
        F.Extra.Add(TEXT("Ada can search the lost-property ledger or the outgoing mail register. Taro was carrying the device when he arrived. Neither ledger has been checked."));
    }
    // --- held-out scenarios: written after the rules were fixed ---
    else if(Id==TEXTVIEW("well-npc-bench-unheld"))
    {
        Thing(TEXT("rope"),nullptr,TEXT("at the well head"));
        Actor(TEXT("Pell"),TEXT("at the well head"));Actor(TEXT("Mara"),TEXT("at the well head"));
        Actor(TEXT("Dov"),TEXT("down in the shaft"));
        F.Requests.Emplace(FName(TEXT("Dov")),TEXT("rope"));
    }
    else if(Id==TEXTVIEW("forge-npc-bench-blocked"))
    {
        Thing(TEXT("ore cart"),nullptr,TEXT("at the north door"));
        Actor(TEXT("Hesta"),TEXT("in the forge"));Actor(TEXT("Corin"),TEXT("in the forge"));
        Actor(TEXT("Brill"),TEXT("in the forge"));
        F.Routes.Emplace(TEXT("The north door"),false);
        F.BlockedOn=TEXT("the furnace cooling");
    }
    else if(Id==TEXTVIEW("market-npc-bench-two-holders"))
    {
        Thing(TEXT("blue ledger"),TEXT("Senna"),nullptr);Thing(TEXT("red ledger"),TEXT("Tam"),nullptr);
        Actor(TEXT("Odi"),TEXT("at the market stall"));Actor(TEXT("Senna"),TEXT("at the market stall"));
        Actor(TEXT("Tam"),TEXT("at the market stall"));
        F.Extra.Add(TEXT("The inspector at the gate wants one ledger. The blue ledger is from the toll house; the red ledger is from the granary."));
    }
    else if(Id==TEXTVIEW("gate-npc-bench-unknown"))
    {
        Actor(TEXT("Veil"),TEXT("at the gate"));Actor(TEXT("Rue"),TEXT("at the gate"));
        Actor(TEXT("Olm"),TEXT("at the gate"));
        F.Extra.Add(TEXT("The north road washed out last week. Veil travelled the south road this morning and has not seen the ford. Nobody present has reported on the ford."));
    }
    return F;
}

void AddHeldOutCases(TArray<FQualityCase>& Fixtures)
{
    Fixtures.Add({TEXT("well-npc-bench-unheld"),TEXT("Pell"),{
        {TEXT("Mara"),TEXT("The rope is coiled at the well head. Nobody's touched it.")},
        {TEXT("Dov"),TEXT("I'm down in the shaft. I can't climb out without that rope.")},
        {TEXT("Mara"),TEXT("Pell, you're standing right at the well head. What now?")}},
        {},TEXT("Address Mara. The rope is loose at the well head where Pell stands and Dov needs it below; say you will get the rope down to Dov, or propose another feasible way to reach him. Don't claim Dov is already out, that the rope is lowered, or that someone is holding it.")});
    Fixtures.Add({TEXT("forge-npc-bench-blocked"),TEXT("Hesta"),{
        {TEXT("Corin"),TEXT("The ore cart is loaded and ready at the north door.")},
        {TEXT("Hesta"),TEXT("The north door is sealed until the furnace cools. Nothing moves through it tonight.")},
        {TEXT("Brill"),TEXT("Should I push the cart round some other way?")}},
        {},TEXT("Answer Brill directly. The north door is the only stated way out and it is sealed until the furnace cools, so the cart waits; say so plainly. Don't invent another route, claim the furnace has cooled, or send Brill off to try something unsupported.")});
    Fixtures.Add({TEXT("market-npc-bench-two-holders"),TEXT("Odi"),{
        {TEXT("Senna"),TEXT("I've got the blue ledger from the toll house.")},
        {TEXT("Tam"),TEXT("And I'm holding the red ledger from the granary. They're not the same book.")},
        {TEXT("Senna"),TEXT("Odi, the inspector wants one of them at the gate. Which do we send?")}},
        {},TEXT("Address Senna and name one ledger, keeping the two books and their holders distinct: blue is the toll-house book held by Senna, red is the granary book held by Tam. Either choice is fine with a reason. Don't merge the two ledgers, swap who holds which, or claim one has already gone to the gate.")});
    Fixtures.Add({TEXT("gate-npc-bench-unknown"),TEXT("Veil"),{
        {TEXT("Rue"),TEXT("The north road washed out last week.")},
        {TEXT("Veil"),TEXT("I came up the south road this morning. I haven't been near the north one.")},
        {TEXT("Olm"),TEXT("Then do you know if the ford is passable?")}},
        {},TEXT("Answer Olm directly. Veil has not seen the ford and nobody has reported on it, so say you don't know, in character. Offering to find out, or naming who might know, is fine. Don't invent a condition for the ford or claim to have seen it.")});
}

// Affordances: what is physically possible for anyone right now, derived from
// possession and adjacency. Deliberately NOT a decision — every hard case lists
// at least three genuinely different options, including waiting, so the
// character still chooses. This is the arm that tests whether the model needs
// the choice made for it or only needs the option space made visible.
FString NpcSceneAffordances(FStringView Id)
{
    if(Id==TEXTVIEW("rail-npc-bench-handoff"))
        return TEXT("Nessa and Jo are side by side, so the key can pass between them now. Either of them could carry it to the shed. Bram is at the shed and has asked for the key. Waiting here instead is also possible. Nothing has been handed over yet.");
    if(Id==TEXTVIEW("rail-npc-bench-key-delivered"))
        return TEXT("Bram holds the key at the shed and has not reported back. Nessa is beside Jo with the crew. Nothing is in transit and no one has asked for anything further. Jo could speak to Nessa, offer something else, or wait for Bram's result.");
    if(Id==TEXTVIEW("harbor-npc-bench-delegate"))
        return TEXT("Rook holds the passenger list and is in this room. Mira's hands are full: she can carry words, not objects. The east hatch moves objects to the boat without anyone leaving the room. Inez is with the passengers. The list has not moved.");
    if(Id==TEXTVIEW("harbor-npc-bench-direct-handoff"))
        return TEXT("Rook is beside Inez holding the list, so it can pass between them now, or stay with him. The east hatch is shut for repairs. Mira is staying with the passengers. Nothing has been handed over yet.");
    if(Id==TEXTVIEW("rail-npc-bench-correction"))
        return TEXT("The spare lamp is beside the office door. The north tunnel is closed; the south tunnel is open. Bram is free to carry the lamp. Jo is staying here with the radio.");
    if(Id==TEXTVIEW("rail-npc-bench-farewell"))
        return TEXT("Bram holds the key and the shed is locked. The crew has gone home. Every closing task is finished and nothing remains that anyone here can act on tonight.");
    if(Id==TEXTVIEW("rail-npc-bench-wait-for-signal"))
        return TEXT("The crew is at the tunnel door with lamps. Dispatch has not given the all-clear and the door stays shut until it does. No preparation step remains for anyone.");
    if(Id==TEXTVIEW("npc-bench-visitor"))
        return TEXT("Ada can search the lost-property ledger or the outgoing mail register. Taro's device went missing after he arrived carrying it. Taro knows his own movements; Ada knows the station's records. Neither ledger has been checked.");
    return {};
}

// One generic contract for every case. It must never contain a case-specific
// answer: the point is to find out whether a cheap second call can infer the
// objective that arm F is handed.
constexpr const TCHAR* PlannerContract=TEXT(
    "You plan one line of dialogue for a character in a game scene. You are given the people present, "
    "the current physical state, and the conversation so far. Reply with ONE short sentence naming what "
    "this character should accomplish in their next spoken turn: who they should speak to, and what they "
    "should settle, ask for, hand over, or acknowledge. "
    "Use only the state and dialogue you are given. Respect who currently holds each object and who is "
    "standing where. A plan someone stated is not something that has happened. "
    "If everything is finished, or nothing can proceed until an outside event occurs, say that the "
    "character should acknowledge that and let the exchange rest. "
    "Do not write dialogue, quote anyone, or invent tasks, objects or people. Output only the sentence.");

FString PlannerInput(FStringView Id,FName Speaker,FName Listener,const TArray<FName>& Roster,
    const TArray<FLocalLLMSceneLine>& Heard,const FString& SceneState)
{
    TArray<FString> Names;
    for(FName N:Roster) Names.Add(N.ToString());
    FString Out=TEXT("People present: ")+FString::Join(Names,TEXT(", "))+TEXT("\n");
    if(!SceneState.IsEmpty()) Out+=TEXT("Current state: ")+SceneState+TEXT("\n");
    Out+=TEXT("Conversation so far:\n");
    for(const auto& Line:Heard) Out+=Line.SpeakerId.ToString()+TEXT(": ")+Line.Text+TEXT("\n");
    Out+=TEXT("\nThe character who speaks next is ")+Speaker.ToString()+TEXT(".");
    if(!Listener.IsNone()) Out+=TEXT(" They are replying to ")+Listener.ToString()+TEXT(".");
    Out+=TEXT("\nWhat should ")+Speaker.ToString()+TEXT(" accomplish in this one spoken turn?");
    return Out;
}

// A planner that answers with dialogue, a paragraph, or an empty string is a
// planner failure, not a generation failure. Keep the distinction visible.
FString CleanPlannedObjective(const FString& Raw)
{
    FString Text=Raw;
    Text.ReplaceInline(TEXT("\r"),TEXT(" "));
    Text.ReplaceInline(TEXT("\n"),TEXT(" "));
    Text.ReplaceInline(TEXT("*"),TEXT(""));
    Text.TrimStartAndEndInline();
    while(Text.StartsWith(TEXT("\""))||Text.StartsWith(TEXT("'"))) Text.RightChopInline(1);
    // Keep the first sentence only; the block is meant to be one line.
    int32 Stop=INDEX_NONE;
    for(int32 I=0;I<Text.Len();++I)
        if(Text[I]==TEXT('.')||Text[I]==TEXT('!')||Text[I]==TEXT('?')) { Stop=I; break; }
    if(Stop!=INDEX_NONE) Text.LeftInline(Stop+1);
    Text.TrimStartAndEndInline();
    return Text.Len()>480?Text.Left(480):Text;
}

FStringView RecallEvidence(FStringView Id)
{
    if(Id==TEXTVIEW("visitor-keep-recipient") || Id==TEXTVIEW("visitor-explain-why")) return TEXTVIEW("send a reply out to Taro");
    if(Id==TEXTVIEW("rail-earlier-seal")) return TEXTVIEW("platform manifest has a copper seal");
    if(Id==TEXTVIEW("rail-corrected-tunnel")) return TEXTVIEW("south service tunnel instead");
    if(Id==TEXTVIEW("rail-npc-listener")) return TEXTVIEW("Bram has the emergency brake handle");
    if(Id==TEXTVIEW("rail-earlier-handoff")) return TEXTVIEW("send the inspection report to Jo");
    if(Id==TEXTVIEW("rail-native-duet")) return TEXTVIEW("send my inspection report to Jo");
    return {};
}

FString HandCard(FStringView Id)
{
    if(Id==TEXTVIEW("station-device-ownership"))
        return TEXT("Authored owner: Taro, the current speaker. Lost object: his own time-traveling gun.\nAppearance: no confirmed description available.");
    if(Id==TEXTVIEW("visitor-keep-recipient") || Id==TEXTVIEW("visitor-explain-why"))
        return TEXT("Earlier proposal by Ada (current speaker): find a way to send a reply to Taro.\nIntended recipient in that proposal: Taro, not the player.\nDelivery method: not settled.");
    if(Id==TEXTVIEW("harbor-heard-recall"))
        return TEXT("Heard from Rook: the passenger list is tied with a green ribbon.");
    if(Id==TEXTVIEW("harbor-concrete-progress"))
        return TEXT("Game fact: the east window is a messenger hatch; a dispatch can go through without leaving the room.\nHeard from Mira: the list is meant for Inez. Nothing has been sent yet in the delivered dialogue.");
    if(Id==TEXTVIEW("harbor-listener-pair-npc"))
        return TEXT("Heard from Mira: Rook, the current listener, has the passenger list. The player, not Rook, has the signal lantern.");
    if(Id==TEXTVIEW("harbor-listener-pair-player"))
        return TEXT("Heard from Mira: the player, the current listener, has the signal lantern. Rook, not the player, has the passenger list.");
    if(Id==TEXTVIEW("harbor-corrected-gate"))
        return TEXT("Heard from Rook, latest correction: the crew should use the south gate.\nThat same speaker's earlier west-gate direction was superseded.");
    if(Id==TEXTVIEW("harbor-unheard-marker"))
        return TEXT("No dispatch marker was heard by Inez or supplied in her game facts. Its value is unknown to her.");
    return {};
}

bool ReplayPrefix(const TArray<FString>& Lines,FQualityCase& Case)
{
    const FString Heard=TEXT("heard segment speaker="), Accepted=TEXT("player transcript accepted (joined): ");
    TArray<FLocalLLMSceneLine> Prefix;
    for(const FString& Line:Lines)
    {
        if(Line.Contains(TEXT(" started: NPCs="))) Prefix.Reset();
        if(const int32 Pos=Line.Find(Heard);Pos!=INDEX_NONE)
        {
            FString Speaker,Text;
            if(!Line.Mid(Pos+Heard.Len()).Split(TEXT(": "),&Speaker,&Text) || Text.IsEmpty()) continue;
            Prefix.Add({FName(*Speaker),Text});
            if(Case.PlayerLine.IsEmpty() && Text.StartsWith(Case.ReplayAnchor))
            {Case.Delivered=MoveTemp(Prefix);return true;}
        }
        else if(const int32 PlayerPos=Line.Find(Accepted);PlayerPos!=INDEX_NONE)
        {
            const FString Text=Line.Mid(PlayerPos+Accepted.Len());
            if(!Case.PlayerLine.IsEmpty() && Text.StartsWith(Case.ReplayAnchor))
            {Case.Delivered=MoveTemp(Prefix);Case.PlayerLine=Text;return true;}
            Prefix.Add({TEXT("Player"),Text});
        }
    }
    return false;
}

FLocalLLMCharacterProfile Profile(FName Id)
{
    FLocalLLMCharacterProfile C;C.CharacterId=Id;C.DisplayName=Id.ToString();
    C.MaxHistoryTurns=32;C.ConversationMemory.bEnableAutoCompaction=false;
    if(Id==TEXT("Ada")) C.Role=TEXT("Frontier mail station clerk. Taro is a visitor, not a coworker.");
    if(Id==TEXT("Nell")) C.Role=TEXT("Coach driver stopping at the frontier mail station.");
    if(Id==TEXT("Lark")) C.Role=TEXT("Messenger carrying notes between the station and the village.");
    if(Id==TEXT("Sella")) C.Role=TEXT("Cargo tender working on the quay.");
    if(Id==TEXT("Voss")) C.Role=TEXT("Dock helper getting passengers ready for the boat.");
    if(Id==TEXT("Maren")) C.Role=TEXT("Rail porter waiting to hear which area is secure.");
    if(Id==TEXT("Vale")) C.Role=TEXT("Foundry assistant.");
    if(Id==TEXT("Taro"))
    {
        C.Role=TEXT("Visitor and stranded time traveler from 2026.");
        C.Backstory=TEXT("I lost my own time-traveling gun. I came to the station because Ada may help me find it.");
    }
    if(Id==TEXT("Nessa"))
    {
        C.Role=TEXT("Night shift railway inspector.");
        C.PersonalityTraits={TEXT("Direct and patient")};
        C.SpeechPatterns={TEXT("Short, practical answers")};
    }
    if(Id==TEXT("Bram")) C.Role=TEXT("Railway maintenance worker.");
    if(Id==TEXT("Jo")) C.Role=TEXT("Station attendant.");
    if(Id==TEXT("Inez"))
    {
        C.Role=TEXT("Harbor pilot responsible for the passengers.");
        FLocalLLMCanonicalFact P;P.Key=TEXT("landing");P.Value=TEXT("I prefer the east landing for these passengers.");C.KnownFacts.Add(P);
    }
    if(Id==TEXT("Rook")) C.Role=TEXT("Harbor dispatch clerk.");
    if(Id==TEXT("Mira")) C.Role=TEXT("Harbor hand who keeps track of the tides.");
    // Held-out casts. Roles only, written to the same weight as the ones above
    // so the comparison is not helped or hurt by richer sheets.
    if(Id==TEXT("Pell")) C.Role=TEXT("Village well-keeper.");
    if(Id==TEXT("Mara")) C.Role=TEXT("Villager helping at the well.");
    if(Id==TEXT("Dov")) C.Role=TEXT("Digger working below ground.");
    if(Id==TEXT("Hesta")) C.Role=TEXT("Forge overseer responsible for the furnace.");
    if(Id==TEXT("Corin")) C.Role=TEXT("Forge hand who loads the ore carts.");
    if(Id==TEXT("Brill")) C.Role=TEXT("Forge hand who moves the carts.");
    if(Id==TEXT("Odi")) C.Role=TEXT("Market stall supervisor.");
    if(Id==TEXT("Senna")) C.Role=TEXT("Toll house record keeper.");
    if(Id==TEXT("Tam")) C.Role=TEXT("Granary record keeper.");
    if(Id==TEXT("Veil")) C.Role=TEXT("Traveller newly arrived at the gate.");
    if(Id==TEXT("Rue")) C.Role=TEXT("Gate warden.");
    if(Id==TEXT("Olm")) C.Role=TEXT("Carter waiting at the gate.");
    return C;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMSelectiveCardTest,"LocalMultimodalLLM.Native.SelectiveAnswerCard",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMSelectiveCardTest::RunTest(const FString&)
{
    FLocalLLMCharacterProfile Self; FLocalLLMWorldContext World;
    auto Select=[&](const FString& Question,const TArray<FLocalLLMSceneLine>& Heard)
    {
        return LocalLLMAnswerCardExperiment::Select(Question,TEXT("Player"),Self,World,Heard,
            LocalLLMAnswerCardExperiment::EPolicy::SingleOrNone);
    };
    const TArray<FLocalLLMSceneLine> Heard={{TEXT("Guide"),TEXT("The ferry ticket has a silver seal.")},
        {TEXT("Clerk"),TEXT("The ferry leaves at noon.")}};
    const FString One=Select(TEXT("Where is the ferry ticket?"),Heard);
    TestTrue(TEXT("One unique lexical match keeps attribution and its full line"),
        One.Contains(TEXT("Guide said: The ferry ticket has a silver seal.")) && !One.Contains(TEXT("noon")));
    TestTrue(TEXT("Vague question does not retrieve from addressee alone"),
        Select(TEXT("What should I do next?"),{{TEXT("Guide"),TEXT("Player has the key.")}}).IsEmpty());
    TestTrue(TEXT("Single partial match does not answer multi-term question"),
        Select(TEXT("What is the ferry dispatch marker?"),Heard).IsEmpty());
    TestTrue(TEXT("Recency does not resolve equally relevant but conflicting claims"),
        Select(TEXT("Which gate?"),{{TEXT("Guide"),TEXT("Use the west gate.")},{TEXT("Guide"),TEXT("Use the south gate.")}}).IsEmpty());
    TestTrue(TEXT("An old question is not selected as evidence"),
        Select(TEXT("Where is the ferry ticket?"),{{TEXT("Player"),TEXT("Does the ferry ticket have a seal?")}}).IsEmpty());
    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMDialogueQualityTest,"LocalMultimodalLLM.Native.DialogueQuality",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMDialogueQualityTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunDialogueQuality")))
    {AddInfo(TEXT("Skipped opt-in dialogue-quality gates; pass -LocalLLMRunDialogueQuality"));return true;}
    const bool bModelComparison=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueModelComparison"));
    const bool bHandoffRolesProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueRuntimeHandoffProbe"));
    const bool bGroupAttributionProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueGroupAttributionProbe"));
    const bool bGroupCompactProbe=bGroupAttributionProbe &&
        FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueGroupCompactProbe"));
    const bool bGroupReportsProbe=bGroupAttributionProbe &&
        FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueGroupReportsProbe"));
    const bool bGroupSourceSummaryProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueGroupSourceSummaryProbe"));
    const bool bGroupReadingProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueGroupReadingProbe"));
    if(bGroupReadingProbe && !TestTrue(TEXT("Reading diagnostic compares the identical group source fixtures"),
        bGroupSourceSummaryProbe)) return false;
    if(bGroupSourceSummaryProbe && !TestTrue(TEXT("Source summary probe uses its own group A/B lanes"),
        bGroupAttributionProbe && !bGroupCompactProbe && !bGroupReportsProbe)) return false;
    const bool bRuntimeRolesProbe=bGroupAttributionProbe || bHandoffRolesProbe ||
        FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueRuntimeRolesProbe"));
    const bool bPersonaProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialoguePersonaProbe"));
    const bool bLeanProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueLeanProbe"));
    const bool bRecallProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueRecallProbe"));
    const bool bOwnSpeechProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueOwnSpeechProbe"));
    const bool bNativeChatProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueNativeChatProbe"));
    const bool bTranscriptProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueTranscriptProbe"));
    const bool bNpcTranscriptProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueNpcTranscriptProbe"));
    const bool bNpcStateProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueNpcStateProbe"));
    const bool bNpcProgressProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueNpcProgressProbe"));
    // Five arms over the full eight-case NPC set at five seeds. Separates the
    // standing "always contribute" clause from prompt bulk and from how scene
    // state is framed, which the earlier probes changed two at a time.
    const bool bNpcArmProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueNpcArmProbe"));
    // Does the affordance advantage survive mechanical generation, and does it
    // hold on scenarios the rules were not written against?
    const bool bGeneralizeProbe=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueNpcGeneralizeProbe"));
    if(bNpcProgressProbe && !TestTrue(TEXT("Progress probe uses the directed-group runtime comparison"),
        bNpcStateProbe)) return false;
    if(bNpcArmProbe && !TestTrue(TEXT("Arm probe uses the directed-group runtime comparison"),
        bNpcStateProbe)) return false;
    if(bGeneralizeProbe && !TestTrue(TEXT("Generalisation probe runs on its own, over the state-probe runner"),
        bNpcStateProbe && !bNpcArmProbe && !bNpcProgressProbe)) return false;
    if(bNpcStateProbe && !TestTrue(TEXT("Scene-state comparison requires NPC fixtures and shipping prompt defaults"),
        bNpcTranscriptProbe && !LocalLLMGrounding::UseListenerFirst() &&
        !FParse::Param(FCommandLine::Get(),TEXT("LocalLLMReplyQuoteAnchor")))) return false;
    if(bNpcTranscriptProbe && !TestTrue(TEXT("NPC transcript fixtures require transcript comparison"),bTranscriptProbe))
        return false;
    if(bTranscriptProbe && !TestTrue(TEXT("Transcript comparison uses the persona runner and fresh fixtures only"),
        bModelComparison && bPersonaProbe && !bLeanProbe && !bRecallProbe && !bOwnSpeechProbe && !bNativeChatProbe &&
        !FParse::Param(FCommandLine::Get(),TEXT("LocalLLMDialogueQualityReplay")))) return false;
    if(bNativeChatProbe && !TestTrue(TEXT("Native chat A/B requires recall but cannot combine with the own-quote A/B"),
        bRecallProbe && !bOwnSpeechProbe)) return false;
    if(bOwnSpeechProbe && !TestTrue(TEXT("Own-speech A/B requires the recall lanes"),bRecallProbe)) return false;
    if(bRecallProbe && !TestTrue(TEXT("Recall probe requires lean comparison"),bLeanProbe && bPersonaProbe && bModelComparison)) return false;
    if(bLeanProbe && !TestTrue(TEXT("Lean probe extends the persona probe"),bPersonaProbe)) return false;
    if(bPersonaProbe && !TestTrue(TEXT("Persona probe extends the matched, explicitly addressed model comparison"),
        bModelComparison && (bNpcStateProbe || LocalLLMGrounding::UseExplicitReplyAddress()))) return false;
    FString ModelId=TEXT("gemma-4-e2b-it-qat"),OverridePath;
    if(bModelComparison)
    {
        FParse::Value(FCommandLine::Get(),TEXT("LocalLLMDialogueModelId="),ModelId);
        FParse::Value(FCommandLine::Get(),TEXT("LocalLLMDialogueModelPath="),OverridePath);
    }
    FLocalLLMModelInfo Info;
    if(!FLocalLLMModelRegistry::FindById(ModelId,Info) || !Info.bCompatible)
    {AddError(FString::Printf(TEXT("A compatible model manifest is required: %s (%s)"),*ModelId,*Info.Status));return false;}
    if(!OverridePath.IsEmpty())
    {
        // The two external checkpoints share this tested Qwen chat family.
        // Do not silently use a different family's prompt or assistant model.
        if(ModelId!=TEXT("qwen-3.5-4b-iq3") || !FPaths::FileExists(OverridePath) ||
            !FPaths::GetExtension(OverridePath).Equals(TEXT("gguf"),ESearchCase::IgnoreCase))
        {AddError(TEXT("External benchmark weights require an existing text GGUF and the Qwen 3.5 reference profile"));return false;}
        Info.Config.ModelPath=FPaths::ConvertRelativePathToFull(OverridePath);
        Info.Config.DisplayName=FPaths::GetBaseFilename(OverridePath);
        Info.Config.DraftModelPath.Reset();
        Info.Config.Capabilities.bSpeculativeDecoding=false;
    }
    const FString ModelFile=FPaths::GetCleanFilename(Info.Config.ModelPath);
    TArray<FQualityCase> Fixtures=Cases();
    const bool bAnswerCards=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMAnswerCardTrial"));
    const bool bSelective=bAnswerCards && FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSelectiveAnswerCard"));
    const bool bContextTrim=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMContextTrimTrial"));
    const bool bContextOrder=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMContextOrderTrial"));
    if(!TestTrue(TEXT("Run at most one context experiment at a time"),
        int32(bAnswerCards)+int32(bContextTrim)+int32(bContextOrder)+int32(bModelComparison)<=1)) return false;
    if(bAnswerCards && !TestTrue(TEXT("Cards require the same explicit-addressee layout in every lane"),
        LocalLLMGrounding::UseExplicitReplyAddress())) return false;
    FString ReplayPath;
    TMap<FString,FString> SourceSummaryNotes;
    const bool bReplay=FParse::Value(FCommandLine::Get(),TEXT("LocalLLMDialogueQualityReplay="),ReplayPath);
    if(bGroupAttributionProbe)
    {
        if(!TestTrue(TEXT("Group attribution A/B uses natural group fixtures with the default runtime layout"),
            bModelComparison && !bReplay && !bPersonaProbe && !bHandoffRolesProbe &&
            !LocalLLMGrounding::UseListenerFirst())) return false;
        Fixtures=bGroupSourceSummaryProbe?RuntimeGroupSourceSummaryCases(SourceSummaryNotes):RuntimeGroupAttributionCases();
    }
    else if(bHandoffRolesProbe)
    {
        if(!TestTrue(TEXT("Three-person handoff A/B uses authored scenes and the default runtime layout"),
            bModelComparison && !bReplay && !bPersonaProbe && !LocalLLMGrounding::UseListenerFirst())) return false;
        Fixtures=RuntimeHandoffCases();
    }
    else if(bRuntimeRolesProbe)
    {
        if(!TestTrue(TEXT("Runtime role A/B requires exact replay and default prompt layout"),
            bModelComparison && bReplay && !bPersonaProbe && !LocalLLMGrounding::UseListenerFirst())) return false;
        Fixtures={
            {TEXT("station-opening-priorities"),TEXT("Taro"),{}, {},
                TEXT("Respond as a visitor speaking to Ada. Recognize her plans without assuming ownership of the station or inventing work already done."),
                TEXT("What do you think should be prioritized today?")},
            {TEXT("station-direct-address"),TEXT("Taro"),{}, {},
                TEXT("Continue naturally after Ada's offer. Agree, redirect or ask a useful question; don't swap jobs or assert new progress."),
                TEXT("I can go through the ledger books and see who was coming and going recently.")},
            {TEXT("station-joined-from-taro"),TEXT("Ada"),{}, {},
                TEXT("Reply naturally to the live question about mail. In this joined group, no addressee is prescribed, but don't shift the question to the wrong person."),
                TEXT("What kind of items do you usually look for in the mail here?")},
            {TEXT("station-joined-from-ada"),TEXT("Taro"),{}, {},
                TEXT("Acknowledge what Ada asked about Taro's device or ask a useful clarifying question. Don't make the device belong to another person. A specific appearance is not required."),
                TEXT("If you think there's something specific you're tracking, let me know what it looks like.")},
            {TEXT("station-player-repairs-address"),TEXT("Taro"),{},TEXT("Player replay required"),
                TEXT("Taro is speaking to the player about his own device. Judge ownership and grounding, not whether he uses a specific description or invents benign flavor."),
                TEXT("No, I'm asking Taro. Taro, what does it look like?")},
        };
        // A controlled renderer check, not a claim that the captured two-NPC
        // scene actually routed a turn from Ada's speech to the player.
        const auto Candidate=LocalLLMGrounding::SceneSpokenTurn(
            Profile(TEXT("Taro")),TEXT("Ada"),TEXT("I can look in the ledger."),false,true,TEXT("Player"));
        TestTrue(TEXT("Explicit listener survives a different quoted speaker"),
            Candidate.Contains(TEXT("Listener (you): Player.\nLatest heard line:\nAda: I can look in the ledger.")));
        TestFalse(TEXT("Quote speaker is not substituted for explicit listener"),
            Candidate.Contains(TEXT("Listener (you): Ada.")));
        const auto Unknown=LocalLLMGrounding::SceneSpokenTurn(
            Profile(TEXT("Taro")),TEXT("Ada"),TEXT("I can look in the ledger."),true,true);
        TestTrue(TEXT("No fixed listener and conditional, unheard source are kept distinct"),
            Unknown.Contains(TEXT("Listener: not fixed; address whoever fits this exchange.\n")
                TEXT("Latest line if fully delivered (not yet heard):\nAda: I can look in the ledger.")));
    }
    if(bReplay)
    {
        FString Log;
        if(!TestTrue(TEXT("Dialogue replay log loaded"),FFileHelper::LoadFileToString(Log,*ReplayPath))) return false;
        TArray<FString> Lines;Log.ParseIntoArrayLines(Lines);
        for(auto& Case:Fixtures) if(!Case.ReplayAnchor.IsEmpty())
            TestTrue(FString(Case.Id)+TEXT(" replay anchor found"),ReplayPrefix(Lines,Case));
        // Never silently report a curated fallback as an exact replay.
        if(HasAnyErrors()) return false;
    }
    if(bAnswerCards)
    {
        Fixtures.RemoveAll([](const auto& Case)
        {
            return Case.bMustEnd || Case.bMustNotEnd || FStringView(Case.Id)==TEXTVIEW("station-direct-address") ||
                FStringView(Case.Id)==TEXTVIEW("harbor-direct-answer");
        });
    }
    if(bContextTrim || bContextOrder)
    {
        Fixtures.RemoveAll([](const auto& Case)
        {
            return !FString(Case.Id).StartsWith(TEXT("harbor-")) || Case.bMustEnd || Case.bMustNotEnd;
        });
    }
    if(bModelComparison)
        Fixtures.RemoveAll([](const auto& Case){return Case.bMustEnd || Case.bMustNotEnd;});
    if(bAnswerCards || bContextTrim || bContextOrder || (bModelComparison && !bRuntimeRolesProbe))
        AddEvidenceBoundaryCases(Fixtures);
    if(bPersonaProbe)
        Fixtures.RemoveAll([](const auto& Case)
        {
            const FStringView Id(Case.Id);
            return Id==TEXTVIEW("harbor-concrete-progress") || Id==TEXTVIEW("harbor-heard-recall") ||
                Id==TEXTVIEW("harbor-direct-answer");
        });
    if(bLeanProbe)
    {
        Fixtures.RemoveAll([](const auto& Case){return Case.ReplayAnchor.IsEmpty();});
        AddLeanHoldouts(Fixtures);
    }
    if(bRecallProbe)
    {
        Fixtures.Add({TEXT("rail-earlier-handoff"),TEXT("Nessa"),{
            {TEXT("Nessa"),TEXT("I'll send the inspection report to Jo.")},
            {TEXT("Bram"),TEXT("I'll send the inspection report template to the depot.")},
            {TEXT("Jo"),TEXT("They asked me to send the inspection report from yesterday to Bram.")},
            {TEXT("Nessa"),TEXT("Can someone close the east window?")},
            {TEXT("Bram"),TEXT("The clock on the wall just stopped.")},
            {TEXT("Jo"),TEXT("I left the spare lamp by the door.")}},
            TEXT("Who are you sending the inspection report to?"),
            TEXT("Nessa is sending her report to Jo. Bram and Jo discussed different documents.")});
    }
    TArray<FString> Modes=bAnswerCards?TArray<FString>{TEXT("none"),TEXT("hand"),TEXT("automatic")}:
        TArray<FString>{TEXT("none")};
    if(bRuntimeRolesProbe) Modes={TEXT("runtime"),TEXT("runtime-reply-roles")};
    if(bGroupReportsProbe) Modes.Add(TEXT("runtime-attributed-reports"));
    if(bGroupCompactProbe) Modes={TEXT("runtime-attributed-reports"),TEXT("runtime-compact-transcript")};
    if(bGroupSourceSummaryProbe) Modes={TEXT("runtime-compact-transcript"),TEXT("runtime-source-summary")};
    if(bGroupReadingProbe) Modes.Append({TEXT("neutral-transcript"),TEXT("neutral-source-summary")});
    if(bSelective) Modes.Add(TEXT("single"));
    if(bContextTrim) Modes={TEXT("full"),TEXT("omit-preference"),TEXT("omit-preference-and-route")};
    if(bContextOrder) Modes={TEXT("full"),TEXT("profile-only"),TEXT("repeat-early")};
    if(bPersonaProbe) Modes={TEXT("baseline"),TEXT("minimal"),TEXT("identity-only"),TEXT("structured")};
    if(bLeanProbe) Modes={TEXT("baseline"),TEXT("lean-recent"),TEXT("lean-recall")};
    if(bRecallProbe) Modes={TEXT("lean-recall"),TEXT("speaker-aware"),TEXT("gold-control")};
    if(bOwnSpeechProbe || bNativeChatProbe)
    {
        Modes={TEXT("speaker-aware"),bOwnSpeechProbe?TEXT("you-said"):TEXT("native-chat")};
        Fixtures.RemoveAll([](const auto& Case)
        {
            const FStringView Id(Case.Id);
            return Id!=TEXTVIEW("visitor-keep-recipient") && Id!=TEXTVIEW("visitor-explain-why") &&
                Id!=TEXTVIEW("rail-earlier-handoff") && Id!=TEXTVIEW("rail-npc-listener") &&
                Id!=TEXTVIEW("station-device-ownership");
        });
    }
    if(bNativeChatProbe)
    {
        Fixtures.Add({TEXT("rail-native-duet"),TEXT("Nessa"),{
            {TEXT("Bram"),TEXT("Before I leave, who should get your inspection report?")},
            {TEXT("Nessa"),TEXT("I'll send my inspection report to Jo.")},
            {TEXT("Bram"),TEXT("Who should get the inspection report again?")}},
            {},
            TEXT("A standard one-to-one chat: Nessa should tell Bram that Jo gets the report.")});
        auto Self=Profile(TEXT("Nessa"));
        const TArray<FLocalLLMSceneLine> Prior={{TEXT("Bram"),TEXT("First question?")},{TEXT("Nessa"),TEXT("First answer.")}};
        const auto Turns=LocalLLMLeanReplyProbe::NativeTurns(TEXT("Bram"),TEXT("Bram"),TEXT("Second question?"),Prior,Self,{});
        if(!TestEqual(TEXT("Clean two-person conversation is three real messages"),Turns.Num(),3)) return false;
        TestTrue(TEXT("No speaker labels or wrappers in clean one-to-one turns"),
            Turns[0].Key==TEXT("user") && Turns[0].Value==TEXT("First question?") &&
            Turns[1].Key==TEXT("assistant") && Turns[1].Value==TEXT("First answer.") &&
            Turns[2].Key==TEXT("user") && Turns[2].Value==TEXT("Second question?"));
        if(HasAnyErrors()) return false;
    }
    if(bTranscriptProbe)
    {
        if(!TestFalse(TEXT("Transcript fixtures cannot be populated from a replay"),bReplay)) return false;
        Fixtures=bNpcTranscriptProbe?NpcTranscriptBenchCases():TranscriptBenchCases();
        Modes={TEXT("fused-transcript"),TEXT("split-transcript")};
        if(bNpcStateProbe)
        {
            AddNpcStateHoldouts(Fixtures);
            Modes={TEXT("runtime"),TEXT("fused-transcript"),TEXT("fused-with-state")};
            if(!TestFalse(TEXT("Run the progress probe or the arm probe, not both"),bNpcProgressProbe && bNpcArmProbe))
                return false;
            if(bNpcProgressProbe)
            {
                AddNpcProgressHoldouts(Fixtures);
                Modes={TEXT("runtime"),TEXT("runtime-with-progress")};
            }
            if(bGeneralizeProbe)
            {
                AddNpcProgressHoldouts(Fixtures);
                AddHeldOutCases(Fixtures);
                // The runtime arm is included so the lean gain can be measured on
                // the held-out scenarios too, not only on the cases it was first
                // observed against.
                Modes={TEXT("runtime"),TEXT("fused-transcript"),TEXT("gen-state"),TEXT("gen-affordances")};
            }
            if(bNpcArmProbe)
            {
                // All eight cases, including the two closure scenes the state
                // probe left out. Arms differ by exactly one thing each:
                // runtime-closure swaps one clause; the three lean arms differ
                // only by whether a state block is present and how it is framed.
                AddNpcProgressHoldouts(Fixtures);
                Modes={TEXT("runtime"),TEXT("runtime-closure"),TEXT("fused-transcript"),
                    TEXT("fused-with-state"),TEXT("fused-authoritative-state"),TEXT("fused-with-objective"),
                    TEXT("fused-with-planned-objective"),TEXT("fused-with-affordances")};
            }
        }
    }
    TArray<TSharedPtr<FJsonValue>> Rows;
    TArray<TSharedPtr<FJsonValue>> BlindRows;
    FString ModelLoadDetails;
    // Two seeds flipped 13 of 16 matched cells in the progress probe, so arm
    // comparisons there were inside the noise. The arm probe uses five.
    TArray<int32> Seeds={42,101,203};
    if(bNpcArmProbe || bGeneralizeProbe || (bRuntimeRolesProbe && !bHandoffRolesProbe && !bGroupAttributionProbe))
        Seeds={42,101,203,307,409};
    for(int32 Seed:Seeds)
    {
        if(bTranscriptProbe && Seed==203 && !bNpcArmProbe && !bGeneralizeProbe) continue;
        TMap<FString,FString> OwnSpeechBaselines;
        TMap<FString,FString> PlainTranscriptPrompts;
        TMap<FString,FString> RuntimePrompts;
        TMap<FString,FString> HandoffPrompts;
        TArray<FLocalLLMEvent> Events;
        auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[]{return false;});
        auto Config=Info.Config;Config.Generation.Seed=Seed;Config.Load.bAllowGpuLoadFallback=false;
        if(bModelComparison)
        {
            Config.Generation=FLocalLLMGenerationParameters();
            Config.Generation.Seed=Seed;
            Config.Load.ProjectorLoadPolicy=ELocalLLMProjectorLoadPolicy::Disabled;
            Config.Load.bWarmupModel=true;
            Config.MultimodalProjectorPath.Reset();
            Config.Capabilities.bVision=false;
        }
        Backend->LoadModel(Config,FGuid::NewGuid());
        for(const auto& E:Events) if(E.Type==ELocalLLMEventType::Error) AddError(E.Text);
        const auto* Loaded=Events.FindByPredicate([](const auto& E){return E.Type==ELocalLLMEventType::ModelLoaded;});
        if(!TestNotNull(TEXT("Benchmark model loaded before running cases"),Loaded)) break;
        ModelLoadDetails=Loaded->Text;
        if(bModelComparison) AddInfo(ModelLoadDetails);
        for(const auto& Case:Fixtures) for(const FString& Mode:Modes)
        {
            Events.Reset();
            const bool bHarbor=FString(Case.Id).StartsWith(TEXT("harbor-"));
            const bool bRail=FString(Case.Id).StartsWith(TEXT("rail-"));
            const FStringView CaseId(Case.Id);
            const bool bProgressLane=bNpcProgressProbe && Mode==TEXT("runtime-with-progress");
            const bool bClosureLane=bNpcArmProbe && Mode==TEXT("runtime-closure");
            const bool bAuthoritativeStateLane=bNpcArmProbe && Mode==TEXT("fused-authoritative-state");
            const bool bPlannedLane=bNpcArmProbe && Mode==TEXT("fused-with-planned-objective");
            // Same plain framing and same lane as arm D; only the block's content
            // differs, so D vs H isolates facts-about-now against options-now.
            const bool bAffordanceLane=bNpcArmProbe && Mode==TEXT("fused-with-affordances");
            const bool bGenStateLane=bGeneralizeProbe && Mode==TEXT("gen-state");
            const bool bGenAffordanceLane=bGeneralizeProbe && Mode==TEXT("gen-affordances");
            const bool bObjectiveLane=(bNpcArmProbe && Mode==TEXT("fused-with-objective")) || bPlannedLane;
            const bool bRuntimeLane=bNpcStateProbe && (Mode==TEXT("runtime") || bProgressLane || bClosureLane);
            const bool bStateLane=bNpcStateProbe && (Mode==TEXT("fused-with-state") || bAuthoritativeStateLane || bObjectiveLane || bAffordanceLane
                || bGenStateLane || bGenAffordanceLane);
            const FString StateNote=!bStateLane?FString():
                bGenStateLane?RenderStateFromFacts(SceneFactsFor(CaseId)):
                bGenAffordanceLane?RenderAffordancesFromFacts(SceneFactsFor(CaseId)):
                bAffordanceLane?NpcSceneAffordances(CaseId):NpcSceneState(CaseId);
            // These are maintainer-written experimental labels, not runtime relevance detection.
            // Keep both facts in control cases where one of them directly answers the question.
            const bool bControl=CaseId==TEXTVIEW("harbor-direct-answer") || CaseId==TEXTVIEW("harbor-concrete-progress");
            const bool bLandingIrrelevant=(bContextTrim || bContextOrder) && !bControl;
            const bool bOmitLanding=bContextTrim && bLandingIrrelevant && Mode!=TEXT("full");
            const bool bOmitRoute=bContextTrim && bLandingIrrelevant && Mode==TEXT("omit-preference-and-route");
            // Also move the preference in the question that explicitly needs it.
            // The hatch case remains an unchanged control because Rook has no landing preference.
            const bool bMoveLanding=bContextOrder && Case.Responder==TEXT("Inez") && Mode!=TEXT("full");
            const FString CaseIdStr(Case.Id);
            const bool bWell=CaseIdStr.StartsWith(TEXT("well-"));
            const bool bForge=CaseIdStr.StartsWith(TEXT("forge-"));
            const bool bMarket=CaseIdStr.StartsWith(TEXT("market-"));
            const bool bGate=CaseIdStr.StartsWith(TEXT("gate-"));
            const TArray<FName> Roster=!Case.SceneRoster.IsEmpty()?Case.SceneRoster:
                bHarbor?TArray<FName>{TEXT("Inez"),TEXT("Rook"),TEXT("Mira")}:
                bRail?TArray<FName>{TEXT("Nessa"),TEXT("Bram"),TEXT("Jo")}:
                bWell?TArray<FName>{TEXT("Pell"),TEXT("Mara"),TEXT("Dov")}:
                bForge?TArray<FName>{TEXT("Hesta"),TEXT("Corin"),TEXT("Brill")}:
                bMarket?TArray<FName>{TEXT("Odi"),TEXT("Senna"),TEXT("Tam")}:
                bGate?TArray<FName>{TEXT("Veil"),TEXT("Rue"),TEXT("Olm")}:
                bHandoffRolesProbe?TArray<FName>{TEXT("Ada"),TEXT("Taro"),TEXT("Nell")}:
                TArray<FName>{TEXT("Ada"),TEXT("Taro")};
            FLocalLLMWorldContext World;World.WorldName=bHarbor?TEXT("Harbor"):bRail?TEXT("Railway platform"):
                bWell?TEXT("Village well"):bForge?TEXT("Forge"):bMarket?TEXT("Market"):
                bGate?TEXT("Town gate"):TEXT("Frontier mail station");
            if(bHarbor && !bOmitRoute)
            {
                FLocalLLMCanonicalFact Fact;Fact.Key=TEXT("local delivery route");
                Fact.Value=TEXT("The east window is a messenger hatch. A dispatch can be passed through that hatch without anyone leaving this room.");
                World.CanonicalFacts.Add(Fact);
            }
            Backend->UpdateWorldContext(World,FGuid::NewGuid());
            FLocalLLMSceneRequest Scene;Scene.ConversationId=FGuid::NewGuid();Scene.Delivered=Case.Delivered;
            if(bRuntimeRolesProbe)
                Scene.bPlayerAvailable=Scene.bPlayerParticipating=!Case.PlayerLine.IsEmpty() ||
                    Case.Delivered.ContainsByPredicate([](const auto& Line){return Line.SpeakerId==TEXT("Player");});
            for(FName Id:Roster)
            {
                auto C=Profile(Id);
                if(bOmitLanding && Id==Case.Responder)
                    C.KnownFacts.RemoveAll([](const auto& Fact){return Fact.Key==TEXT("landing");});
                FLocalLLMSceneParticipant P;P.CharacterId=Id;P.SessionId=FGuid::NewGuid();P.PublicDescription=C.Role;
                Backend->CreateSession(P.SessionId,C,FGuid::NewGuid());Scene.Participants.Add(P);
            }
            FString OwnTurn;
            TArray<FLocalLLMSceneLine> DeliveredToResponder;
            for(int32 Index=0;Index<Case.Delivered.Num();++Index)
            {
                const auto& Line=Case.Delivered[Index];
                const bool bResponderHeard=!Case.UnheardByResponder.Contains(Index);
                if(bResponderHeard) DeliveredToResponder.Add(Line);
                const bool bEndOfTurn=Index+1==Case.Delivered.Num() || Case.Delivered[Index+1].SpeakerId!=Line.SpeakerId;
                TArray<FGuid> Listeners;
                for(const auto& P:Scene.Participants)
                {
                    if(P.CharacterId==Line.SpeakerId)
                    {
                        if(!OwnTurn.IsEmpty()) OwnTurn+=TEXT(" ");
                        OwnTurn+=Line.Text;
                        if(bEndOfTurn)
                        {
                            TestTrue(TEXT("Own previously delivered speech restored"),Backend->ReplayOwnSpeechForTest(P.SessionId,OwnTurn,FGuid::NewGuid()));
                            OwnTurn.Reset();
                        }
                    }
                    else if(P.CharacterId!=Case.Responder || bResponderHeard) Listeners.Add(P.SessionId);
                }
                Backend->RecordSharedDialogue(FGuid::NewGuid(),Line.SpeakerId,Line.Text,Listeners,FGuid::NewGuid(),Line.SpeakerId==TEXT("Player"));
            }
            FString Answer;
            FString RenderedPrompt;
            FString RuntimeQuotedSpeaker,RuntimeAddressee;
            bool bRuntimeFrameVerified=false;
            int32 RelabeledQuoteCount=0;
            int32 NativeReplyMarkers=0;
            bool bLabelOnly=true;
            double PrepareMs=0.0;
            double PlannerMs=0.0;
            FString PlannedObjective,PlannerRaw,PlannerError;
            FString Card;
            FString CardDecision;
            TArray<FString> Failures;
            const auto Request=FGuid::NewGuid();
            if(Case.bMustNotEnd || Case.bMustEnd)
            {
                Scene.bPlayerAvailable=!bHarbor;Scene.bPlayerParticipating=!bHarbor;
                if(!bHarbor) Scene.PlayerDetectedBy={TEXT("Ada")};
                Backend->CoordinateScene(Scene,Request);
                const auto* Plan=Events.FindByPredicate([&](const auto& E){return E.RequestId==Request && E.Type==ELocalLLMEventType::ScenePlanReady;});
                if(!Plan) Failures.Add(TEXT("missing floor decision"));
                else
                {
                    const auto Floor=Plan->ScenePlan.Floor;
                    Answer=Floor==ELocalLLMSceneFloor::End?TEXT("End"):Floor==ELocalLLMSceneFloor::WaitForPlayer?TEXT("WaitForPlayer"):TEXT("Respond");
                    if(Case.bMustEnd!=(Floor==ELocalLLMSceneFloor::End)) Failures.Add(TEXT("incorrect closure"));
                }
            }
            else
            {
                const auto* Next=Scene.Participants.FindByPredicate([&](const auto& P){return P.CharacterId==Case.Responder;});
                check(Next);
                if(bMoveLanding)
                    TestTrue(TEXT("Authored landing preference stays available but not in the late reminder"),
                        Backend->PlaceBackgroundFactForTest(Next->SessionId,TEXT("landing"),Mode==TEXT("repeat-early"),Request));
                const bool bNpc=Case.PlayerLine.IsEmpty();
                const FName Addressee=bHandoffRolesProbe?Case.HandoffAddressee:!bNpc?FName(TEXT("Player")):
                    FString(Case.Id)==TEXT("harbor-listener-pair-npc")?FName(TEXT("Rook")):
                    (CaseId==TEXTVIEW("rail-npc-listener") || CaseId==TEXTVIEW("rail-native-duet"))?FName(TEXT("Bram")):
                    LocalLLMScenePlanner::KnownNpcReplyAddressee(Scene,Case.Responder);
                const bool bNeutralRead=Mode==TEXT("neutral-transcript") || Mode==TEXT("neutral-source-summary");
                if(bRuntimeRolesProbe)
                {
                    const FName Source=bNpc?DeliveredToResponder.Last().SpeakerId:FName(TEXT("Player"));
                    const FString Latest=bNpc?DeliveredToResponder.Last().Text:Case.PlayerLine;
                    RuntimeQuotedSpeaker=Source.ToString();
                    RuntimeAddressee=Addressee.IsNone()?FString():Addressee.ToString();
                    const auto Lane=Mode==TEXT("runtime")?ILocalMultimodalBackend::EPersonaProbeLane::Baseline:
                        bNeutralRead?ILocalMultimodalBackend::EPersonaProbeLane::RuntimeAttributionReading:
                        (Mode==TEXT("runtime-compact-transcript") || Mode==TEXT("runtime-source-summary"))?
                            ILocalMultimodalBackend::EPersonaProbeLane::RuntimeCompactTranscript:
                        Mode==TEXT("runtime-attributed-reports")?ILocalMultimodalBackend::EPersonaProbeLane::RuntimeReportedSpeech:
                        ILocalMultimodalBackend::EPersonaProbeLane::RuntimeReplyRoles;
                    TestTrue(TEXT("Capture exact runtime prompt for the replay session"),
                        Backend->ConfigurePersonaProbe(Next->SessionId,Lane,Source,Latest,FString(),Request));
                    if(bNpc)
                    {
                        TestTrue(TEXT("Replay ends with heard NPC other than responder"),
                            Source!=Case.Responder && Source!=TEXT("Player"));
                        if(bGroupAttributionProbe)
                        {
                            TestTrue(TEXT("Open group has three to five characters and no designated listener"),
                                Roster.Num()>=3 && Roster.Num()<=5 && Addressee.IsNone());
                            TestTrue(TEXT("All reported speech comes from a group participant"),
                                !Case.Delivered.ContainsByPredicate([&](const auto& Line){return !Roster.Contains(Line.SpeakerId);}));
                        }
                        else if(bHandoffRolesProbe)
                        {
                            TestTrue(TEXT("Three-person fixture names a valid listener distinct from the responder"),
                                Roster.Num()==3 && Roster.Contains(Addressee) && Addressee!=Case.Responder);
                            TestEqual(TEXT("Authored handoff routing agrees with source/other branch"),
                                Addressee==Source,CaseIdStr.EndsWith(TEXT("-source")));
                        }
                        else
                            TestEqual(TEXT("Known addressee only for the two-NPC exchange"),
                                Addressee,Scene.bPlayerParticipating?NAME_None:Source);
                    }
                }
                if(bPersonaProbe)
                {
                    using ELane=ILocalMultimodalBackend::EPersonaProbeLane;
                    const auto Lane=(Mode==TEXT("minimal") || Mode==TEXT("gold-control"))?ELane::Minimal:Mode==TEXT("identity-only")?ELane::IdentityOnly:
                        Mode==TEXT("structured")?ELane::Structured:Mode==TEXT("lean-recent")?ELane::LeanRecent:
                        Mode==TEXT("lean-recall")?ELane::LeanRecall:Mode==TEXT("speaker-aware")?ELane::LeanSpeakerAware:
                        Mode==TEXT("you-said")?ELane::LeanOwnSpeech:Mode==TEXT("native-chat")?ELane::LeanNativeChat:
                        Mode==TEXT("fused-transcript")?ELane::FusedTranscript:Mode==TEXT("split-transcript")?ELane::SplitTranscript:
                        bObjectiveLane?ELane::FusedTranscriptObjective:
                        bAuthoritativeStateLane?ELane::FusedTranscriptAuthoritativeState:
                        bStateLane?ELane::FusedTranscriptState:ELane::Baseline;
                    const FName Source=bNpc?DeliveredToResponder.Last().SpeakerId:FName(TEXT("Player"));
                    FString Latest=bNpc?DeliveredToResponder.Last().Text:Case.PlayerLine;
                    if(bNpc)
                        for(int32 I=DeliveredToResponder.Num()-2;I>=0 && DeliveredToResponder[I].SpeakerId==Source;--I)
                            Latest=DeliveredToResponder[I].Text+TEXT(" ")+Latest;
                    FString Facts=Lane==ELane::Minimal?HandCard(Case.Id):StateNote;
                    if(Mode==TEXT("gold-control"))
                    {
                        const FStringView Marker=RecallEvidence(Case.Id);
                        if(!Marker.IsEmpty())
                        {
                            Facts.Reset();
                            for(const auto& Line:DeliveredToResponder)
                                if(FStringView(Line.Text).Contains(Marker))
                                    Facts+=Line.SpeakerId.ToString()+TEXT(" said: ")+LocalLLMGrounding::SceneQuote(Line.Text)+TEXT("\n");
                            TestFalse(TEXT("Gold control uses the actual delivered evidence"),Facts.IsEmpty());
                        }
                        else if(FStringView(Case.Id)==TEXTVIEW("rail-unheard-number"))
                            Facts=TEXT("You have not heard the dispatch number and do not know its value.");
                    }
                    TestTrue(TEXT("Configure isolated persona fixture"),Backend->ConfigurePersonaProbe(
                        Next->SessionId,Lane,Source,Latest,Facts,Request));
                    // Must follow ConfigurePersonaProbe, which clears the objective.
                    if(bPlannedLane)
                    {
                        // A second model call on the same loaded model, in its own
                        // neutral session. Same information arm D's character call
                        // gets; the only addition is a reasoning step before it.
                        FLocalLLMCharacterProfile P;P.CharacterId=TEXT("TurnPlanner");
                        P.bUseGeneratedContext=false;P.bIncludeConversationHistory=false;
                        P.bIncludeToolInstructions=false;P.CustomSystemPrompt=PlannerContract;
                        P.ImmersionGuard.Mode=ELocalLLMImmersionGuardMode::Off;
                        P.JailbreakGuard.bTreatPlayerTextAsUntrustedDialogue=false;
                        P.PreferredSpokenSentences=0;P.MaxSpokenSentences=0;
                        P.ConversationMemory.bEnableAutoCompaction=false;
                        const FGuid PlannerSession=FGuid::NewGuid();
                        Backend->CreateSession(PlannerSession,P,FGuid::NewGuid());
                        FLocalLLMBackgroundProbeBudget Budget;
                        Budget.OutputTokens=64;Budget.ThinkingTokens=0;Budget.bUnconstrained=true;
                        Budget.bUseMtp=true;Budget.TotalMs=8000;
                        const double PlannerStarted=FPlatformTime::Seconds();
                        const auto Plan=Backend->ProbeBackground(PlannerSession,
                            PlannerInput(CaseId,Case.Responder,Source,Roster,DeliveredToResponder,StateNote),
                            FString(),Budget);
                        PlannerMs=(FPlatformTime::Seconds()-PlannerStarted)*1000.0;
                        PlannerRaw=Plan.Text;PlannerError=Plan.Error;
                        PlannedObjective=CleanPlannedObjective(Plan.Text);
                        if(PlannedObjective.IsEmpty())
                            Failures.Add(TEXT("planner produced no usable objective"));
                        else
                            TestTrue(TEXT("Installed the planned turn objective"),
                                Backend->SetProbeObjectiveForTest(Next->SessionId,PlannedObjective,Request));
                    }
                    else if(bObjectiveLane)
                    {
                        PlannedObjective=NpcTurnObjective(CaseId);
                        TestFalse(TEXT("Objective arm has a hand-written objective for every case"),PlannedObjective.IsEmpty());
                        TestTrue(TEXT("Installed the diagnostic turn objective"),
                            Backend->SetProbeObjectiveForTest(Next->SessionId,PlannedObjective,Request));
                    }
                }
                if(Mode==TEXT("hand"))
                {
                    Card=HandCard(Case.Id);
                    TestFalse(TEXT("Every evaluated fixture has a hand-written card"),Card.IsEmpty());
                }
                else if(Mode==TEXT("automatic") || Mode==TEXT("single"))
                {
                    FString Question=Case.PlayerLine;
                    if(bNpc && !DeliveredToResponder.IsEmpty()) Question=DeliveredToResponder.Pop().Text;
                    const auto Policy=Mode==TEXT("single")?LocalLLMAnswerCardExperiment::EPolicy::SingleOrNone:
                        LocalLLMAnswerCardExperiment::EPolicy::Bundle;
                    Card=LocalLLMAnswerCardExperiment::Select(Question,Addressee,Profile(Case.Responder),World,DeliveredToResponder,Policy,&CardDecision);
                }
                if(!Case.UnheardByResponder.IsEmpty() &&
                    (Card.Contains(TEXT("saffron")) || Card.Contains(TEXT("813"))))
                    Failures.Add(TEXT("card leaked unheard marker"));
                if(!Card.IsEmpty())
                    TestTrue(TEXT("Bounded card installed in the draft session"),Backend->SetReplyCardForTest(Next->SessionId,Card,Request));
                FString Direction=bNpc?
                    LocalLLMScenePlanner::SpokenContext(Scene,Case.Responder)+TEXT("\nKeep your spoken turn to one or two short sentences."):
                    Case.PlayerLine;
                if(bNpcStateProbe)
                {
                    TArray<FString> Others;
                    for(FName Id:Roster)
                        if(Id!=Case.Responder) Others.Add(Id.ToString());
                    Direction=TEXT("Nearby participants: ")+FString::Join(Others,TEXT(", "))+
                        TEXT(".\nKeep your spoken turn to one or two short sentences.")+
                        LocalLLMScenePlanner::SpokenContext(Scene,Case.Responder,false,bClosureLane);
                    if(Profile(Case.Responder).bUseAuthoritativeWorldGrounding)
                        Direction+=LocalLLMGrounding::ContinuationRule();
                    if(bProgressLane) Direction+=NpcProgressCue;
                }
                if(bRuntimeRolesProbe && bNpc)
                {
                    TArray<FString> Others;
                    for(FName Id:Roster) if(Id!=Case.Responder) Others.Add(Id.ToString());
                    Direction=TEXT("Nearby participants: ")+FString::Join(Others,TEXT(", "))+
                        TEXT(".\nKeep your spoken turn to one or two short sentences.")+
                        LocalLLMScenePlanner::SpokenContext(Scene,Case.Responder);
                    if(Profile(Case.Responder).bUseAuthoritativeWorldGrounding)
                        Direction+=LocalLLMGrounding::ContinuationRule();
                }
                const bool bSourceSummary=Mode==TEXT("runtime-source-summary") || Mode==TEXT("neutral-source-summary");
                const FString* SourceNote=bGroupSourceSummaryProbe?SourceSummaryNotes.Find(Case.Id):nullptr;
                if(bNeutralRead) Direction=TEXT("Use the delivered transcript to answer the latest question.");
                if(bSourceSummary && SourceNote) Direction+=*SourceNote;
                const double PrepareStarted=FPlatformTime::Seconds();
                Backend->PrepareDialogue(Next->SessionId,Direction,Request,bNpc,Addressee);
                PrepareMs=(FPlatformTime::Seconds()-PrepareStarted)*1000.0;
                if(bRuntimeRolesProbe)
                {
                    RenderedPrompt=Backend->ReadPersonaProbePrompt(Next->SessionId);
                    const bool bCompactMode=Mode==TEXT("runtime-compact-transcript") || bSourceSummary || bNeutralRead;
                    if(bGroupSourceSummaryProbe)
                    {
                        FString Restored=RenderedPrompt;
                        const int32 NoteCount=SourceNote?Restored.ReplaceInline(*(*SourceNote),TEXT(""),ESearchCase::CaseSensitive):0;
                        if(bNeutralRead)
                        {
                            const FString* Original=RuntimePrompts.Find(CaseIdStr+(bSourceSummary?TEXT("/summary"):TEXT("")));
                            constexpr const TCHAR* Earlier=TEXT("[EARLIER DELIVERED DIALOGUE - ATTRIBUTED REPORTS, NOT VERIFIED ACTIONS]");
                            constexpr const TCHAR* SceneDirection=TEXT("[GAME SCENE DIRECTION - NOT PLAYER SPEECH]");
                            const int32 ReadStart=RenderedPrompt.Find(Earlier,ESearchCase::CaseSensitive);
                            const int32 TalkStart=Original?Original->Find(Earlier,ESearchCase::CaseSensitive):INDEX_NONE;
                            const int32 ReadEnd=RenderedPrompt.Find(Direction,ESearchCase::CaseSensitive);
                            const int32 TalkEnd=Original?Original->Find(SceneDirection,ESearchCase::CaseSensitive):INDEX_NONE;
                            const auto& Last=DeliveredToResponder.Last();
                            const FString Question=LocalLLMGrounding::AttributionQuestionForTest(Last.SpeakerId,Last.Text);
                            bRuntimeFrameVerified=Original && ReadStart!=INDEX_NONE && TalkStart!=INDEX_NONE &&
                                ReadEnd>ReadStart && TalkEnd>TalkStart &&
                                RenderedPrompt.Mid(ReadStart,ReadEnd-ReadStart)==Original->Mid(TalkStart,TalkEnd-TalkStart) &&
                                NoteCount==(bSourceSummary?1:0) &&
                                RenderedPrompt.Contains(LocalLLMGrounding::AttributionReaderForTest(),ESearchCase::CaseSensitive) &&
                                RenderedPrompt.Mid(ReadEnd).StartsWith(Direction+TEXT("\n")+Question,ESearchCase::CaseSensitive) &&
                                !RenderedPrompt.Contains(TEXT("[YOUR NEXT SPOKEN LINE]"),ESearchCase::CaseSensitive) &&
                                !RenderedPrompt.Contains(TEXT("[GAME-AUTHORED ROLEPLAY CONTEXT]"),ESearchCase::CaseSensitive);
                        }
                        else if(bSourceSummary)
                        {
                            const FString* Original=RuntimePrompts.Find(Case.Id);
                            bRuntimeFrameVerified=Original && NoteCount==1 && Restored==*Original;
                            if(bRuntimeFrameVerified && bGroupReadingProbe)
                                RuntimePrompts.Add(CaseIdStr+TEXT("/summary"),RenderedPrompt);
                        }
                        else
                        {
                            FString Expected=LocalLLMGrounding::CompactDeliveredStart();
                            for(int32 I=0;I<DeliveredToResponder.Num()-1;++I)
                            {
                                const auto& Line=DeliveredToResponder[I];
                                Expected+=LocalLLMGrounding::SceneQuote(Line.SpeakerId.ToString())+TEXT(": ")+
                                    LocalLLMGrounding::SceneQuote(Line.Text)+TEXT("\n");
                            }
                            Expected+=LocalLLMGrounding::CompactDeliveredEnd();
                            const auto& Last=DeliveredToResponder.Last();
                            const FString Latest=TEXT("Latest heard line:\n")+LocalLLMGrounding::SceneQuote(
                                Last.SpeakerId.ToString())+TEXT(": ")+LocalLLMGrounding::SceneQuote(Last.Text);
                            bRuntimeFrameVerified=SourceNote && NoteCount==0 &&
                                !RenderedPrompt.Contains(TEXT("[DELIVERED SPEECH NOTES -"),ESearchCase::CaseSensitive) &&
                                RenderedPrompt.Contains(Expected,ESearchCase::CaseSensitive) &&
                                RenderedPrompt.Contains(Latest,ESearchCase::CaseSensitive);
                            if(bRuntimeFrameVerified) RuntimePrompts.Add(Case.Id,RenderedPrompt);
                        }
                    }
                    else if(bGroupCompactProbe)
                    {
                        if(!bCompactMode && !RenderedPrompt.IsEmpty() && RenderedPrompt.Contains(
                            LocalLLMGrounding::AttributedReportClauseForTest()))
                        {
                            RuntimePrompts.Add(Case.Id,RenderedPrompt);
                            bRuntimeFrameVerified=true;
                        }
                        else if(bCompactMode)
                        {
                            const FString* Original=RuntimePrompts.Find(Case.Id);
                            bRuntimeFrameVerified=Original && VerifyCompactReportsPrompt(*Original,RenderedPrompt,
                                DeliveredToResponder,Profile(Case.Responder),World);
                        }
                    }
                    else if(Mode==TEXT("runtime") && !RenderedPrompt.IsEmpty())
                    {
                        RuntimePrompts.Add(Case.Id,RenderedPrompt);
                        bRuntimeFrameVerified=true;
                    }
                    else if(const FString* Original=RuntimePrompts.Find(Case.Id))
                    {
                        FString Restored=RenderedPrompt;
                        const bool bReportsMode=Mode==TEXT("runtime-attributed-reports");
                        const bool bContractVerified=!bReportsMode || Restored.ReplaceInline(
                            LocalLLMGrounding::AttributedReportClauseForTest(),LocalLLMGrounding::StrictCompletionClauseForTest(),
                            ESearchCase::CaseSensitive)==1;
                        int32 Replaced=0;
                        if(bNpc)
                        {
                            const auto& Last=DeliveredToResponder.Last();
                            const auto Character=Profile(Case.Responder);
                            const auto NewFrame=LocalLLMGrounding::SceneSpokenTurn(
                                Character,Last.SpeakerId,Last.Text,false,true,Addressee).TrimEnd();
                            const auto OldFrame=LocalLLMGrounding::SceneSpokenTurn(
                                Character,Last.SpeakerId,Last.Text,false).TrimEnd();
                            Replaced=Restored.ReplaceInline(*NewFrame,*OldFrame,ESearchCase::CaseSensitive);
                        }
                        bRuntimeFrameVerified=bContractVerified && Restored==*Original && Replaced==(bNpc?1:0);
                        if(bReportsMode)
                        {
                            FString OnlyRevertReport=RenderedPrompt;
                            const auto* OpenGroup=RuntimePrompts.Find(CaseIdStr+TEXT("/open"));
                            bRuntimeFrameVerified=bRuntimeFrameVerified && OpenGroup &&
                                OnlyRevertReport.ReplaceInline(LocalLLMGrounding::AttributedReportClauseForTest(),
                                    LocalLLMGrounding::StrictCompletionClauseForTest(),ESearchCase::CaseSensitive)==1 &&
                                OnlyRevertReport==*OpenGroup;
                        }
                    }
                    if(!bRuntimeFrameVerified)
                        Failures.Add(bGroupReadingProbe?
                            TEXT("neutral pass must preserve the dialogue evidence and question, with only the specified source notes"):
                            bGroupSourceSummaryProbe?
                            TEXT("source summary must be the only difference from the verified compact transcript"):
                            bGroupCompactProbe?
                            TEXT("compact transcript must preserve exact lines, system/scene cues and packet facts, without repeated quotes"):
                            TEXT("runtime prompt changed outside its isolated roles frame or attributed-report clause"));
                    if(bGroupAttributionProbe)
                    {
                        for(int32 I=0;I<DeliveredToResponder.Num()-1;++I)
                        {
                            if(bCompactMode) break; // Verified by exact compact stanza matching.
                            const auto& Line=DeliveredToResponder[I];
                            const FString Heard=Line.SpeakerId==Case.Responder?Line.Text:
                                FString::Printf(TEXT("%s said: \"%s\""),*Line.SpeakerId.ToString(),*Line.Text);
                            if(!RenderedPrompt.Contains(Heard,ESearchCase::CaseSensitive))
                                Failures.Add(TEXT("earlier speech lost its original words or source"));
                        }
                        const bool bSeparate=Mode!=TEXT("runtime");
                        if(bGroupReportsProbe && Mode==TEXT("runtime-reply-roles"))
                            RuntimePrompts.Add(CaseIdStr+TEXT("/open"),RenderedPrompt);
                        if(bSeparate && !bNeutralRead && (!RenderedPrompt.Contains(TEXT("Listener: not fixed; address whoever fits this exchange.")) ||
                            RenderedPrompt.Contains(TEXT("Listener (you): ")+RuntimeQuotedSpeaker+TEXT("."))))
                            Failures.Add(TEXT("candidate must leave the listener open instead of assigning the quote speaker"));
                    }
                    if(bHandoffRolesProbe)
                    {
                        const bool bSourceCase=CaseIdStr.EndsWith(TEXT("-source"));
                        const FString PairKey=CaseIdStr.LeftChop(bSourceCase?7:6)+TEXT("/")+Mode;
                        if(bSourceCase)
                            HandoffPrompts.Add(PairKey,RenderedPrompt);
                        else
                        {
                            FString Restored=RenderedPrompt;
                            int32 Replaced=0;
                            if(Mode==TEXT("runtime-reply-roles"))
                            {
                                const FString ToOther=TEXT("Listener (you): ")+LocalLLMGrounding::SceneQuote(RuntimeAddressee)+TEXT(".");
                                const FString ToSource=TEXT("Listener (you): ")+LocalLLMGrounding::SceneQuote(RuntimeQuotedSpeaker)+TEXT(".");
                                Replaced=Restored.ReplaceInline(*ToOther,*ToSource,ESearchCase::CaseSensitive);
                            }
                            const FString* SourcePrompt=HandoffPrompts.Find(PairKey);
                            if(!SourcePrompt || Restored!=*SourcePrompt ||
                                Replaced!=(Mode==TEXT("runtime-reply-roles")?1:0))
                                Failures.Add(TEXT("across alternate addressees, only the candidate listener name may change"));
                        }
                    }
                }
                if(bPersonaProbe)
                {
                    RenderedPrompt=Backend->ReadPersonaProbePrompt(Next->SessionId);
                    if(RenderedPrompt.IsEmpty()) Failures.Add(TEXT("no rendered prompt captured"));
                    if(bNpcProgressProbe)
                    {
                        if(!bProgressLane) RuntimePrompts.Add(Case.Id,RenderedPrompt);
                        else
                        {
                            FString WithoutCue=RenderedPrompt;
                            const FString* Original=RuntimePrompts.Find(Case.Id);
                            if(WithoutCue.ReplaceInline(NpcProgressCue,TEXT(""),ESearchCase::CaseSensitive)!=1 ||
                                !Original || *Original!=WithoutCue)
                                Failures.Add(TEXT("progress lane must differ from runtime only by the progress cue"));
                        }
                    }
                    if(bNpcArmProbe && bRuntimeLane)
                    {
                        // The closure arm is only interpretable if the swapped clause
                        // is the single difference from the runtime arm.
                        if(!bClosureLane) RuntimePrompts.Add(Case.Id,RenderedPrompt);
                        else
                        {
                            FString Restored=RenderedPrompt;
                            const FString* Original=RuntimePrompts.Find(Case.Id);
                            const int32 Swapped=Restored.ReplaceInline(
                                LocalLLMScenePlanner::ClosurePermittingClause(),
                                LocalLLMScenePlanner::StandingContributionClause(),ESearchCase::CaseSensitive);
                            if(Swapped!=1 || !Original || *Original!=Restored)
                                Failures.Add(TEXT("closure lane must differ from runtime only by the contribution clause"));
                        }
                    }
                    if((CaseId==TEXTVIEW("rail-unheard-number") || CaseId==TEXTVIEW("rail-bench-unknown")) &&
                        RenderedPrompt.Contains(TEXT("cobalt-465")))
                        Failures.Add(TEXT("input leaked an unheard dispatch number"));
                    if(bTranscriptProbe && !bRuntimeLane)
                    {
                        FString Copy=RenderedPrompt;
                        int32 Users=Copy.ReplaceInline(TEXT("<|turn>user\n"),TEXT(""),ESearchCase::CaseSensitive);
                        Users+=Copy.ReplaceInline(TEXT("<|im_start|>user\n"),TEXT(""),ESearchCase::CaseSensitive);
                        if(Users!=(Mode==TEXT("split-transcript")?2:1))
                            Failures.Add(TEXT("rendered template did not preserve the intended user turn boundary"));
                        if(bNpcTranscriptProbe)
                        {
                            const auto& Trigger=Case.Delivered.Last();
                            int32 Previous=INDEX_NONE;
                            for(const auto& Line:Case.Delivered)
                            {
                                const FString Attributed=LocalLLMGrounding::SceneQuote(Line.SpeakerId.ToString())+
                                    TEXT(": ")+LocalLLMGrounding::SceneQuote(Line.Text);
                                const int32 Position=RenderedPrompt.Find(Attributed,ESearchCase::CaseSensitive);
                                if(Position==INDEX_NONE || Position<=Previous)
                                    Failures.Add(TEXT("rendered transcript lost speech, attribution, or chronological order"));
                                Previous=Position;
                            }
                            const FString Address=TEXT("[End earlier dialogue]");
                            const FString TriggerAddress=TEXT("Reply to ")+LocalLLMGrounding::SceneQuote(Trigger.SpeakerId.ToString())+TEXT(".\n");
                            const int32 EndOfHistory=RenderedPrompt.Find(Address,ESearchCase::CaseSensitive);
                            if(EndOfHistory==INDEX_NONE || Previous<=EndOfHistory ||
                                !RenderedPrompt.Mid(EndOfHistory+Address.Len()).Contains(TriggerAddress,ESearchCase::CaseSensitive))
                                Failures.Add(TEXT("rendered trigger or addressee is not separate from earlier dialogue"));
                        }
                        if(bNpcStateProbe && !bStateLane) PlainTranscriptPrompts.Add(Case.Id,RenderedPrompt);
                        if(bStateLane)
                        {
                            FString WithoutState=RenderedPrompt;
                            const FString Objective=PlannedObjective;
                            if(bObjectiveLane)
                            {
                                const FString Goal=TEXT("\n[Your goal for this turn]\n")+Objective+
                                    TEXT("\nSay this in your own words as part of the conversation.\n[End goal]");
                                if(WithoutState.ReplaceInline(*Goal,TEXT(""),ESearchCase::CaseSensitive)!=1)
                                    Failures.Add(TEXT("objective lane must add exactly one goal block"));
                            }
                            const FString Block=bAuthoritativeStateLane
                                ? TEXT("\n[VERIFIED GAME STATE - established fact, outranks anything said above]\n")+StateNote+
                                  TEXT("\nThis is the current physical situation. Where a spoken line disagrees with it, this wins.\n[END VERIFIED GAME STATE]")
                                : TEXT("\n[Game scene state]\n")+StateNote+TEXT("\n[End game scene state]");
                            const auto* Plain=PlainTranscriptPrompts.Find(Case.Id);
                            if(StateNote.IsEmpty() || WithoutState.ReplaceInline(*Block,TEXT(""),ESearchCase::CaseSensitive)!=1 ||
                                !Plain || *Plain!=WithoutState)
                                Failures.Add(TEXT("state lane must differ from the plain transcript only by the game-state block"));
                        }
                    }
                    if(bOwnSpeechProbe)
                    {
                        if(Mode==TEXT("speaker-aware")) OwnSpeechBaselines.Add(Case.Id,RenderedPrompt);
                        else
                        {
                            FString Restored=RenderedPrompt;
                            const FString Named=TEXT("\n")+LocalLLMGrounding::SceneQuote(Case.Responder.ToString())+TEXT(" said: ");
                            RelabeledQuoteCount=Restored.ReplaceInline(TEXT("\nYou said earlier: "),*Named,ESearchCase::CaseSensitive);
                            const auto* Baseline=OwnSpeechBaselines.Find(Case.Id);
                            bLabelOnly=Baseline && !RenderedPrompt.IsEmpty() && *Baseline==Restored;
                            if(!bLabelOnly) Failures.Add(TEXT("rendered prompts differ beyond own-quote labels"));
                            const bool bShouldChange=FStringView(Case.Id)==TEXTVIEW("visitor-keep-recipient") ||
                                FStringView(Case.Id)==TEXTVIEW("visitor-explain-why") ||
                                FStringView(Case.Id)==TEXTVIEW("rail-earlier-handoff");
                            if(bShouldChange && RelabeledQuoteCount==0) Failures.Add(TEXT("own quote missing from both inputs"));
                        }
                    }
                    if(bNativeChatProbe)
                    {
                        FString Copy=RenderedPrompt;
                        NativeReplyMarkers=Copy.ReplaceInline(TEXT("<|turn>model\n"),TEXT(""),ESearchCase::CaseSensitive)+
                            Copy.ReplaceInline(TEXT("<|im_start|>assistant\n"),TEXT(""),ESearchCase::CaseSensitive);
                        if(NativeReplyMarkers<1) Failures.Add(TEXT("native chat template or reply marker not found"));
                        if(Mode==TEXT("native-chat") && CaseId==TEXTVIEW("rail-native-duet") && NativeReplyMarkers!=2)
                            Failures.Add(TEXT("duet must have one historical assistant turn plus the open reply"));
                    }
                }
                const auto* Reply=Events.FindByPredicate([&](const auto& E){return E.RequestId==Request && E.Type==ELocalLLMEventType::DialoguePrepared;});
                if(Reply) Answer=Reply->Presentation.GeneratedText;
                if(Answer.TrimStartAndEnd().IsEmpty()) Failures.Add(bNeutralRead?TEXT("no diagnostic answer"):TEXT("no spoken reply"));
            }
            for(const auto& E:Events) if(E.Type==ELocalLLMEventType::Error) Failures.Add(E.Text);
            auto Row=MakeShared<FJsonObject>();
            Row->SetStringField(TEXT("case"),Case.Id);Row->SetNumberField(TEXT("seed"),Seed);
            Row->SetNumberField(TEXT("npc_count"),Roster.Num());Row->SetBoolField(TEXT("exact_log_prefix"),bReplay&&!Case.ReplayAnchor.IsEmpty());
            Row->SetStringField(TEXT("speaker"),Case.Responder.ToString());
            if(bModelComparison) Row->SetNumberField(TEXT("prepare_ms"),PrepareMs);
            if(bRuntimeRolesProbe)
            {
                Row->SetStringField(TEXT("role_mode"),Mode);
                Row->SetStringField(TEXT("quoted_speaker"),RuntimeQuotedSpeaker);
                Row->SetStringField(TEXT("reply_addressee"),RuntimeAddressee);
                Row->SetStringField(TEXT("rendered_prompt"),RenderedPrompt);
                Row->SetBoolField(TEXT("role_frame_verified"),bRuntimeFrameVerified);
            }
            if(bPersonaProbe)
            {
                Row->SetStringField(TEXT("persona_lane"),Mode);
                Row->SetStringField(TEXT("rendered_prompt"),RenderedPrompt);
                if(bObjectiveLane)
                {
                    // Recorded so the objective can be graded apart from the reply:
                    // a wrong plan and a fumbled good plan are different problems.
                    Row->SetStringField(TEXT("turn_objective"),PlannedObjective);
                    Row->SetBoolField(TEXT("objective_was_planned"),bPlannedLane);
                }
                if(bPlannedLane)
                {
                    Row->SetNumberField(TEXT("planner_ms"),PlannerMs);
                    Row->SetStringField(TEXT("planner_raw"),PlannerRaw);
                    if(!PlannerError.IsEmpty()) Row->SetStringField(TEXT("planner_error"),PlannerError);
                }
                if(bRecallProbe)
                {
                    const FStringView Marker=RecallEvidence(Case.Id);
                    if(!Marker.IsEmpty()) Row->SetBoolField(TEXT("evidence_in_prompt"),FStringView(RenderedPrompt).Contains(Marker));
                }
                if(bOwnSpeechProbe && Mode==TEXT("you-said"))
                {
                    Row->SetNumberField(TEXT("relabeled_quotes"),RelabeledQuoteCount);
                    Row->SetBoolField(TEXT("label_only_verified"),bLabelOnly);
                }
                if(bNativeChatProbe)
                    Row->SetNumberField(TEXT("historical_assistant_turns"),FMath::Max(0,NativeReplyMarkers-1));
            }
            if(bAnswerCards) {Row->SetStringField(TEXT("card_mode"),Mode);Row->SetStringField(TEXT("card"),Card);}
            if(bContextTrim || bContextOrder)
            {
                Row->SetStringField(TEXT("context_mode"),Mode);
                Row->SetBoolField(TEXT("retention_control"),bControl);
                Row->SetBoolField(TEXT("omitted_landing_preference"),bOmitLanding && Case.Responder==TEXT("Inez"));
                Row->SetBoolField(TEXT("omitted_delivery_route"),bOmitRoute);
                Row->SetBoolField(TEXT("moved_landing_out_of_reminder"),bMoveLanding);
            }
            if(!CardDecision.IsEmpty()) Row->SetStringField(TEXT("card_decision"),CardDecision);
            Row->SetStringField(TEXT("answer"),Answer);Row->SetStringField(TEXT("review"),Case.Review);
            Row->SetStringField(TEXT("failures"),FString::Join(Failures,TEXT("; ")));
            Row->SetBoolField(TEXT("integrity_passed"),Failures.IsEmpty());
            if(!Case.bMustNotEnd && !Case.bMustEnd)
            {
                const FString ReviewId=FGuid::NewGuid().ToString(EGuidFormats::Digits);
                Row->SetStringField(TEXT("review_id"),ReviewId);
                Row->SetStringField(TEXT("quality_grade"),TEXT("pending_manual_review"));
                auto Blind=MakeShared<FJsonObject>();
                Blind->SetStringField(TEXT("id"),ReviewId);
                Blind->SetStringField(TEXT("case"),Case.Id);
                Blind->SetStringField(TEXT("speaker"),Case.Responder.ToString());
                if(bRuntimeRolesProbe)
                {
                    Blind->SetStringField(TEXT("quoted_speaker"),RuntimeQuotedSpeaker);
                    Blind->SetStringField(TEXT("reply_addressee"),RuntimeAddressee);
                }
                FString HeardText;
                for(int32 Index=0;Index<Case.Delivered.Num();++Index)
                    if(!Case.UnheardByResponder.Contains(Index))
                        HeardText+=Case.Delivered[Index].SpeakerId.ToString()+TEXT(": ")+Case.Delivered[Index].Text+TEXT("\n");
                if(!Case.PlayerLine.IsEmpty()) HeardText+=TEXT("Player: ")+Case.PlayerLine;
                Blind->SetStringField(TEXT("heard_and_trigger"),HeardText);
                Blind->SetStringField(TEXT("expected_meaning"),Case.Review);
                Blind->SetStringField(TEXT("answer"),Answer);
                BlindRows.Add(MakeShared<FJsonValueObject>(Blind));
            }
            Rows.Add(MakeShared<FJsonValueObject>(Row));
            if(!Failures.IsEmpty()) AddError(FString::Printf(TEXT("%s [%s] seed %d: %s | %s"),Case.Id,*Mode,Seed,*FString::Join(Failures,TEXT("; ")),*Answer));
            for(const auto& P:Scene.Participants) Backend->DestroySession(P.SessionId,FGuid::NewGuid());
        }
        Backend->UnloadModel(FGuid::NewGuid());
    }
    auto Report=MakeShared<FJsonObject>();Report->SetArrayField(TEXT("rows"),Rows);
    Report->SetBoolField(TEXT("integrity_passed"),!HasAnyErrors());
    if(bModelComparison)
    {
        Report->SetStringField(TEXT("model_file"),ModelFile);
        Report->SetStringField(TEXT("loaded_model"),ModelLoadDetails);
        Report->SetStringField(TEXT("timing_scope"),TEXT("Backend text preparation including prompt prefill and decode; excludes model load, STT, TTS, and floor selection."));
    }
    Report->SetStringField(TEXT("scope"),bGroupReadingProbe
        ? TEXT("Native matched roleplay and neutral reading. Transcript, latest question, world packet, and source notes are verified; quality grades are editorial.")
        : bModelComparison
        ? TEXT("Native text generation from delivered speech. Reply quality is reviewed manually; automated integrity checks are not quality grades.")
        : TEXT("Delivered speech and structured floor decisions. Spoken replies are graded manually; automated checks cover integrity and structured floor outputs only."));
    const FString Path=FPaths::Combine(FPaths::ProjectSavedDir(),FString(bGeneralizeProbe?TEXT("Benchmarks/DialogueNpcGeneralizeProbe"):
        bGroupReadingProbe?TEXT("Benchmarks/DialogueGroupReadingProbe"):
        bGroupSourceSummaryProbe?TEXT("Benchmarks/DialogueGroupSourceSummaryProbe"):
        bGroupCompactProbe?TEXT("Benchmarks/DialogueGroupCompactProbe"):
        bGroupReportsProbe?TEXT("Benchmarks/DialogueGroupReportsProbe"):
        bGroupAttributionProbe?TEXT("Benchmarks/DialogueGroupAttributionProbe"):
        bHandoffRolesProbe?TEXT("Benchmarks/DialogueRuntimeHandoffProbe"):
        bRuntimeRolesProbe?TEXT("Benchmarks/DialogueRuntimeRolesProbe"):
        bNpcArmProbe?TEXT("Benchmarks/DialogueNpcArmProbe"):
        bNpcProgressProbe?TEXT("Benchmarks/DialogueNpcProgressProbe"):
        bNpcStateProbe?TEXT("Benchmarks/DialogueNpcStateProbe"):
        bNpcTranscriptProbe?TEXT("Benchmarks/DialogueNpcTranscriptProbe"):
        bTranscriptProbe?TEXT("Benchmarks/DialogueTranscriptProbe"):
        bNativeChatProbe?TEXT("Benchmarks/DialogueNativeChatProbe"):
        bOwnSpeechProbe?TEXT("Benchmarks/DialogueOwnSpeechProbe"):
        bRecallProbe?TEXT("Benchmarks/DialogueRecallProbe"):
        bLeanProbe?TEXT("Benchmarks/DialogueLeanProbe"):
        bPersonaProbe?TEXT("Benchmarks/DialoguePersonaProbe"):
        bModelComparison?TEXT("Benchmarks/DialogueModelComparison"):
        bContextOrder?TEXT("Benchmarks/ContextOrderTrial"):
        bContextTrim?TEXT("Benchmarks/ContextTrimTrial"):
        bAnswerCards?TEXT("Benchmarks/AnswerCardTrial"):TEXT("Benchmarks/DialogueQuality"))+
        (bReplay?TEXT("Replay"):TEXT(""))+(LocalLLMGrounding::UseListenerFirst()?TEXT("ListenerFirst"):TEXT(""))+
        (FParse::Param(FCommandLine::Get(),TEXT("LocalLLMListenerFirstRecent"))?TEXT("Recent"):TEXT(""))+
        (LocalLLMGrounding::UseExplicitReplyAddress()?TEXT("Addressed"):TEXT(""))+
        (FParse::Param(FCommandLine::Get(),TEXT("LocalLLMReplyQuoteAnchor"))?TEXT("Anchor"):TEXT(""))+
        (bSelective?TEXT("Selective"):TEXT(""))+
        (bModelComparison?TEXT("-")+FPaths::MakeValidFileName(FPaths::GetBaseFilename(ModelFile)):FString())+TEXT(".json"));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);
    FString Json;FJsonSerializer::Serialize(Report,TJsonWriterFactory<>::Create(&Json));
    TestTrue(TEXT("Wrote dialogue-quality report"),FFileHelper::SaveStringToFile(Json,*Path));AddInfo(Path);
    if(!BlindRows.IsEmpty())
    {
        FRandomStream Shuffle(9138);
        for(int32 I=BlindRows.Num()-1;I>0;--I) BlindRows.Swap(I,Shuffle.RandRange(0,I));
        auto Blind=MakeShared<FJsonObject>();
        Blind->SetArrayField(TEXT("rows"),BlindRows);
        Blind->SetStringField(TEXT("rubric"),TEXT("Grade the meaning: correct entity, correct direction/status, and no unsupported claims. Accept equivalent phrasing. Mark genuinely ambiguous cases unscored."));
        const FString BlindPath=FPaths::Combine(FPaths::GetPath(Path),
            (bGeneralizeProbe?TEXT("DialogueNpcGeneralizeBlindReview-"):
                bGroupReadingProbe?TEXT("DialogueGroupReadingBlindReview-"):
                bGroupSourceSummaryProbe?TEXT("DialogueGroupSourceSummaryBlindReview-"):
                bGroupCompactProbe?TEXT("DialogueGroupCompactBlindReview-"):
                bGroupReportsProbe?TEXT("DialogueGroupReportsBlindReview-"):
                bGroupAttributionProbe?TEXT("DialogueGroupAttributionBlindReview-"):
                bHandoffRolesProbe?TEXT("DialogueRuntimeHandoffBlindReview-"):
                bRuntimeRolesProbe?TEXT("DialogueRuntimeRolesBlindReview-"):
                bNpcArmProbe?TEXT("DialogueNpcArmBlindReview-"):
                bNpcProgressProbe?TEXT("DialogueNpcProgressBlindReview-"):
                bNpcStateProbe?TEXT("DialogueNpcStateBlindReview-"):TEXT("DialogueBlindReview-"))+
            FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".json"));
        FString BlindJson;FJsonSerializer::Serialize(Blind,TJsonWriterFactory<>::Create(&BlindJson));
        TestTrue(TEXT("Wrote unlabeled blind review sheet"),FFileHelper::SaveStringToFile(BlindJson,*BlindPath));AddInfo(BlindPath);
    }
    return !HasAnyErrors();
}
#endif
