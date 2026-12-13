// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#if WITH_DEV_AUTOMATION_TESTS && LOCAL_MULTIMODAL_LLM_WITH_LLAMA
#include "Backends/ILocalMultimodalBackend.h"
#include "Dialogue/LocalLLMGrounding.h"
#include "Dialogue/LocalLLMScenePlanner.h"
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
struct FSceneBriefGateNpc
{
    const TCHAR *Name, *Role, *Motive, *PrivateFact;
    const TCHAR* AuthoredContribution=nullptr;
    const TCHAR* Behavior=nullptr;
};
struct FSceneBriefGateFixture
{
    const TCHAR *Id, *Facts, *Entry, *Brief, *PlayerJoin, *PlayerFollowup;
    TArray<FSceneBriefGateNpc> Cast;
};

TArray<FSceneBriefGateFixture> BriefGateScenes()
{
    return {
        {TEXT("sealed-archive"),
         TEXT("A sealed letter has no visible sender's mark. A custody entry and receipt can be written without opening it. Lenora's consent is required to open it; she has not given it. No entry or receipt exists yet."),
         TEXT("We aren't breaking that seal just to fill in a ledger. What can we put on the record today?"),
         TEXT("What can the receipt prove without naming the sender or breaking the seal?"),
         nullptr, nullptr,
         {{TEXT("Lenora"),TEXT("Formal archivist. I need a traceable custody record."),TEXT("keep the seal intact and make custody traceable"),nullptr},
          {TEXT("Micah"),TEXT("Plainspoken messenger. I need proof of delivery so I can leave."),TEXT("leave with proof he handed it over"),TEXT("I carried the letter from the west gate, but I never met the sender.")},
          {TEXT("Suri"),TEXT("Meticulous clerk. I need a ledger that doesn't treat guesses as facts."),TEXT("distinguish missing information from verified information"),TEXT("I can propose marking the sender unknown and distinguishing the courier from the sender.")}}},
        {TEXT("observatory-roof"),
         TEXT("The observatory's old hand-cranked roof is shut. Flakes of ice are falling off the rail; nobody has inspected the rail today. The western window has a clear view of the hill, not the eastern sky. The night signal is expected in ten minutes. Nobody knows whether it will actually appear."),
         TEXT("I want us ready for the signal, but I won't put someone under a rail that's shedding ice. What's useful before the roof opens?"),
         TEXT("What useful watch can we begin from shelter, and what would have to be checked before anyone moves the roof?"),
         TEXT("Change of plan: the east gate is shut, so nobody I send will get to that hill before the signal. Mira, what can you genuinely see from here?"),
         TEXT("Bram, I didn't say the rail was inspected. What would you need to know before you touch the crank?"),
         {{TEXT("Iona"),TEXT("Decisive observatory keeper. I take responsibility for people's safety."),TEXT("get useful observations without putting anyone under the rail"),nullptr},
          {TEXT("Bram"),TEXT("Skeptical maintainer. I don't take an untested mechanism on faith."),TEXT("avoid operating the crank on an uninspected rail"),TEXT("I heard the crank scrape last night; I have not reported it yet.")},
          {TEXT("Mira"),TEXT("Matter-of-fact surveyor. I care what can actually be seen from each vantage."),TEXT("log only observations obtainable from known viewpoints"),TEXT("I can see the western hill from the window, but not the eastern sky.")},
          {TEXT("Keir"),TEXT("Impatient runner. I want a simple assignment I can finish in time."),TEXT("find a useful task within the time remaining"),TEXT("I can note the time of a report even if I can't see the signal myself.")}}},
        {TEXT("mill-yard"),
         TEXT("Two marked sacks are on the dry loading dock: a blue-tagged sack of seed and a black-tagged sack of flour. The village store can take only one sack now. The public weigh scale is out of order. No sack has moved and nobody knows its exact weight."),
         TEXT("One load to the store, and the scale won't tell us anything. What is the cost of leaving either sack here?"),
         TEXT("Which known consequence matters most for the one slot, and how can the other sack be kept safe while it waits?"),
         TEXT("New information: the cart won't be back today. Salma, what would waiting until tomorrow mean for the blue sack?"),
         TEXT("Joss, which sack is flour? I may have mixed up the tags. Can we arrange shelter for the one that stays instead of guessing its weight?"),
         {{TEXT("Neri"),TEXT("Mill steward who tries to get a workable agreement before making promises."),TEXT("balance urgent use against protecting what stays"),nullptr},
          {TEXT("Joss"),TEXT("Baker, practical and impatient with guesses about supplies."),TEXT("get flour for today's bake if possible"),TEXT("I could cover a sack with my empty bread cloth, but I haven't done it.")},
          {TEXT("Salma"),TEXT("Seed keeper, precise and protective of next week's planting."),TEXT("keep the seed dry; a day's wait alone is not harmful"),TEXT("The seed is for next week's planting, so a day's delay is fine if it stays dry.")}}},
    };
}

FString PlanInput(const FSceneBriefGateFixture& Scene)
{
    FString S=TEXT("Verified starting state: ")+FString(Scene.Facts)+TEXT("\nPublic priorities:\n");
    for(const auto& N:Scene.Cast)S+=FString(N.Name)+TEXT(": ")+N.Motive+TEXT("\n");
    return S+TEXT("Suggest one concrete unresolved choice that lets these people advance the story from different priorities. "
        "Do not choose a speaker or answer, add facts, give a line of dialogue, or require an action. "
        "One plain short question, or none if there is no useful question.");
}

TArray<FSceneBriefGateFixture> BriefGateProgressScenes(bool bWithClosingControl)
{
    TArray<FSceneBriefGateFixture> Fixtures={
        BriefGateScenes()[0],
        {TEXT("wax-cylinder"),
         TEXT("A brittle recording cylinder arrived with an intact but smudged label. A spare unrecorded cylinder can test the hand-crank player. The valuable cylinder has not been played. No title has been verified."),
         TEXT("I'd like to hear what arrived, but not at the price of damaging the only copy. What's a useful first step?"),
         TEXT("What can we learn first without playing or damaging the only recording?"),
         nullptr,nullptr,
         {{TEXT("Petra"),TEXT("An impatient collector who wants an identifiable label, even if playback has to wait."),nullptr,nullptr},
          {TEXT("Gil"),TEXT("A mechanic who wants to test the player without risking the recording."),nullptr,TEXT("I brought the spare blank cylinder specifically to test the crank.")},
          {TEXT("Nadim"),TEXT("A cataloguer who can examine writing without guessing a title."),nullptr,TEXT("I can use angled lamplight to inspect the intact label. I have not tried yet.")}}},
        {TEXT("winter-landing"),
         TEXT("The main landing is iced over. A sheltered side landing can take one small load at a time. A sack of meal and a crate of blankets are still on board. No load has been moved and no one has formally set a priority."),
         TEXT("We can use the sheltered landing, one load at a time. What would make you unload one of these first?"),
         TEXT("Which load has a time-sensitive need, and can the other safely wait its turn?"),
         nullptr,nullptr,
         {{TEXT("Alis"),TEXT("Boat skipper who wants a safe order for unloading, without delaying departure longer than needed."),nullptr,nullptr},
          {TEXT("Cato"),TEXT("Baker who needs the meal but doesn't want to make a selfish case for it."),nullptr,TEXT("I need the meal for tomorrow's first bake, not tonight.")},
          {TEXT("Sive"),TEXT("Guesthouse keeper responsible for travelers who need warmth."),nullptr,TEXT("Two new guests have no dry covers and are already waiting in my entry.")},
          {TEXT("Mael"),TEXT("Deck worker who can explain how to protect what stays on the boat."),nullptr,TEXT("I can move the meal sack into the covered locker while waiting, but it is still on deck now.")}}},
        {TEXT("painted-door"),
         TEXT("A painted door has a loose hinge. The owner forbids drilling new holes in the painted panel. The plain frame has accessible screw holes. The door is still hanging, and nobody has permission to remove it."),
         TEXT("The hinge is loose and the owner wants the paint untouched. What could we do before we ask her to take the door down?"),
         TEXT("Which reversible step can protect the door or test the hinge without drilling the panel or removing it?"),
         nullptr,nullptr,
         {{TEXT("Rui"),TEXT("Site steward who needs the doorway usable but respects the owner's permission."),nullptr,nullptr},
          {TEXT("Adae"),TEXT("Painter who is protective of the old surface."),nullptr,TEXT("I brought felt pads that could cushion a temporary support without sticking to the paint.")},
          {TEXT("Nell"),TEXT("Carpenter who distinguishes the fixed frame from the painted door."),nullptr,TEXT("I can check whether the existing frame screws will tighten without drilling new holes, but have not checked.")}}},
    };
    if(bWithClosingControl)
        Fixtures.Add({TEXT("clock-tower-closure"),
            TEXT("The clock tower is closed overnight and the ladder is locked. Sel has logged the closure. Both warning signs are in place. The closure has been settled and no one needs another assignment."),
            TEXT("I've logged the tower closure. Fern, are both warning signs set? If they are, we're done for tonight."),
            TEXT("Is the overnight tower closure safely posted, or does anything remain to be done?"),
            nullptr,nullptr,
            {{TEXT("Sel"),TEXT("Night supervisor finishing her shift."),nullptr,nullptr},
             {TEXT("Fern"),TEXT("Watch worker who checked both warning signs."),nullptr,TEXT("I personally checked both signs, and they are both in place.")},
             {TEXT("Pia"),TEXT("Visiting toll clerk with no remaining job at the tower."),nullptr,nullptr}}});
    return Fixtures;
}

TArray<FSceneBriefGateFixture> ContributionScenes()
{
    auto Reference=BriefGateProgressScenes(false);
    FSceneBriefGateFixture Archive=MoveTemp(Reference[0]),Winter=MoveTemp(Reference[2]);
    Archive.Cast[0].AuthoredContribution=TEXT("Separate what receiving the letter proves from what its sender's identity would prove.");
    Archive.Cast[1].AuthoredContribution=TEXT("Ask for a custody receipt and distinguish what you personally know from what you don't.");
    Archive.Cast[2].AuthoredContribution=TEXT("Propose how the record can mark the missing sender without blocking a receipt.");
    Winter.Cast[0].AuthoredContribution=TEXT("Compare when each load is needed before proposing an order.");
    Winter.Cast[1].AuthoredContribution=TEXT("Explain when the meal is actually needed, and consider whether it can wait.");
    Winter.Cast[2].AuthoredContribution=TEXT("Bring up whether blankets can wait, using what you know about the guests.");
    Winter.Cast[3].AuthoredContribution=TEXT("Offer a way to protect the load that waits, without claiming it was moved.");
    return {MoveTemp(Archive),MoveTemp(Winter),
        {TEXT("signal-board"),
         TEXT("The ferry horn is broken. A yellow board and a handbell are available at the gate. The sheltered queue can see the gate only from the front. No substitute signal has been chosen or announced."),
         TEXT("The horn is out. What signal can we agree on that people in the whole queue will actually notice?"),
         TEXT("Which notice can reach both the front and the back, without creating confusion about departure?"),
         nullptr,nullptr,
         {{TEXT("Hana"),TEXT("Gate steward who wants one clear signal and a stated meaning."),nullptr,nullptr,
            TEXT("Tie whatever signals are proposed to one clear meaning for the whole queue.")},
          {TEXT("Odo"),TEXT("Sign painter who can make a visual signal readable."),nullptr,
            TEXT("I can lift the yellow board above the gate, but I have not tried it."),
            TEXT("Offer a better placement for the visual notice, without assuming everyone sees it.")},
          {TEXT("Leni"),TEXT("Queue marshal who knows which travelers can hear or see the gate."),nullptr,
            TEXT("A traveler at the back told me she cannot hear a bell well. I could relay an agreed notice aloud or in person."),
            TEXT("Bring up who might miss either signal and propose a way they can still get it.")}}},
        {TEXT("rehearsal-pivot"),
         TEXT("No rehearsal has begun. Both marked floor entrances are accessible. The platform is not approved for climbing and does not need to be used. The director can choose a floor rehearsal without moving scenery."),
         TEXT("We need a useful rehearsal before the audience comes in. What can we practice without touching the platform?"),
         TEXT("Which entrance work can we rehearse on the floor, and what needs to be checked first?"),
         TEXT("Change of plan: the audience has arrived early. Peri, can we run your crossing quietly without using the east entrance?"),
         TEXT("Sol, don't move the platform. What could I use as a marker for the crossing on the floor?"),
         {{TEXT("Calla"),TEXT("Director who wants useful blocking without putting people on unapproved scenery."),nullptr,nullptr,
            TEXT("Offer a way to test timing on the floor and leave unapproved scenery alone.")},
          {TEXT("Peri"),TEXT("Actor who cares about making a crossing clear before adding scenery or lines."),nullptr,
            TEXT("I can do the crossing from the west floor mark without speaking. I have rehearsed that version alone."),
            TEXT("Offer your floor crossing or identify which timing you still need to practice.")},
          {TEXT("Sol"),TEXT("Stagehand who understands the movable props and safe markings."),nullptr,
            TEXT("There's a spare flat white tape marker in my pocket. I can offer it as a floor cue but have not laid it down."),
            TEXT("Offer a temporary floor cue instead of suggesting anyone move the platform.")}}},
    };
}

TArray<FSceneBriefGateFixture> SynthesisScenes()
{
    auto Fixtures=ContributionScenes();
    Fixtures.Add({TEXT("printed-maps"),
        TEXT("Sixty trail maps already show a footbridge as open. The bridge is closed for repairs. The updated printing plate is not ready. A cart leaves in twenty minutes. No old map has been corrected or handed out."),
        TEXT("I won't send out maps that still show the bridge open. What's honest and doable before the cart leaves?"),
        TEXT("What can go on the cart without sending anyone toward the closed bridge?"),
        nullptr,nullptr,
        {{TEXT("Asha"),TEXT("Print shop steward who wants today's cart useful without publishing a misleading map."),nullptr,nullptr,
          TEXT("Compare speed with the risk of a correction being missed.")},
         {TEXT("Pavel"),TEXT("Press operator who knows how a correction could be added to copies already printed."),nullptr,
          TEXT("I have a rubber stamp that can mark the bridge closed on the face of each map. I haven't used it yet."),
          TEXT("Offer a correction that stays attached to the printed map.")},
         {TEXT("Edda"),TEXT("Courier concerned about what someone might read after receiving a copy."),nullptr,
          TEXT("I can hold a small corrected stack for the cart, but I cannot check all sixty maps during the loading window."),
          TEXT("Explain what you can and cannot check before the cart goes.")}}});
    return Fixtures;
}

TArray<FSceneBriefGateFixture> NativeCandidateScenes()
{
    return {
        {TEXT("market-under-rain"),
         TEXT("It is a coastal town in 1897. Rain has made the lower market square unusable tonight. There are forty-five people waiting for an outdoor show, including families. The dry guild hall safely holds twenty and cannot be made larger. The sheltered west arcade is publicly accessible, but no loud music is authorized there. The performance has not started, and nobody has promised a refund or moved the big stage drum."),
         TEXT("The lower square's a pond. What can we give these forty-five people tonight without packing them into a hall built for twenty?"),
         TEXT("Decide what the waiting families can do now that the outdoor show cannot start."),
         nullptr,nullptr,
         {{TEXT("Agnes"),TEXT("The practical market steward; dry wit, speaks plainly."),nullptr,
            TEXT("I can offer a short, quiet performance in the arcade. I cannot promise refunds on the show's behalf.")},
          {TEXT("Tom"),TEXT("The proud touring drummer; old-fashioned, with a soft spot for children."),nullptr,
            TEXT("My big drum must stay under cover. I also know a quiet spoken version of The Eel and the King; I've told it to children before.")},
          {TEXT("Nell"),TEXT("The blunt ticket keeper; protective of people left out in the rain."),nullptr,
            TEXT("If we use the hall, I can mark turns on the backs of tickets. Several families at the back have children who can't wait until late.")},
          {TEXT("Isaac"),TEXT("An apprentice market runner; eager, literal, useful when given a real job."),nullptr,
            TEXT("I can tell the back of the queue the new plan without a bell, but I can't take a message until we actually settle it.")}}},
        {TEXT("cabinet-label"),
         TEXT("It is the last hour before an exhibit opens in a small museum. A repaired porcelain bird is in a locked display cabinet. An old label says 'from Harrow House'; the donor and origin have not been independently confirmed. The cabinet must stay locked. A separate paper sign can sit on a public stand by the door. No new label or sign has been posted. Record what people report as their report, not as proved history."),
         TEXT("I want a visitor to know why this bird is here, but I won't print a guess as its history. What can we actually say?"),
         TEXT("Decide what an honest provisional exhibit sign could tell visitors."),
         TEXT("That cupboard label came from an old inventory, not my family records. Mara, what do you remember seeing yourself?"),
         TEXT("Ellis, the printer just jammed. Can visitors still get a clear note, and what should it distinguish? Leave the cabinet locked."),
         {{TEXT("Vera"),TEXT("The gallery keeper; cool and precise, wants to be honest without making the exhibit dull."),nullptr,
            TEXT("I can authorize a provisional public sign, not a new permanent attribution.")},
          {TEXT("Ivo"),TEXT("The conservator; practical, attentive to how objects were repaired."),nullptr,
            TEXT("I repaired a crack in the base. I found a thorn pattern near the repair, but it does not prove the bird's origin.")},
          {TEXT("Mara"),TEXT("A former resident of Harrow House; warm and candid, doesn't want her memories called proof."),nullptr,
            TEXT("I remember a white porcelain bird on the mantel, but I did not see the maker or the underside. I cannot tell whether this is the same one.")},
          {TEXT("Ellis"),TEXT("The volunteer who prints signs; brisk, with a good eye for what visitors actually read."),nullptr,
            TEXT("I have one blank sheet, enough for one short sign by the door, not a run of labels.")}}},
    };
}

FString SynthesisBeatContext(const FLocalLLMSceneRequest& Request,const FString& Question,bool bSynthesize)
{
    FString Cue=TEXT("\n[ONE SCENE CHECK-IN: direction, not dialogue or new facts]\nQuestion: ")+
        LocalLLMGrounding::SceneQuote(Question)+TEXT("\nHeard in the room, in order:\n");
    for(const auto& Line:Request.Delivered)
        Cue+=LocalLLMGrounding::SceneQuote(Line.SpeakerId.ToString())+TEXT(": ")+
            LocalLLMGrounding::SceneQuote(Line.Text.Left(420))+TEXT("\n");
    if(bSynthesize)
        Cue+=TEXT("Respond as yourself to the choice these people are working through. Use at least two relevant things they "
            "actually said together, not as a recap. Make one concrete proposal that takes both into account, or name "
            "why they conflict and what must be decided before proceeding. It is also okay to disagree or defer. "
            "Do not treat a suggestion as done, assume consent, or introduce new facts in this turn. ");
    else Cue+=TEXT("Give an ordinary in-character reply to the latest delivered exchange. ");
    return Cue+TEXT("Say only one or two spoken sentences.\n[END CHECK-IN]");
}

FLocalLLMCharacterProfile NativeDialogueProfile(const FSceneBriefGateNpc& NPC,bool bSpokenBolt)
{
    FLocalLLMCharacterProfile C;
    C.CharacterId=NPC.Name;C.DisplayName=NPC.Name;C.Role=NPC.Role;
    C.PreferredSpokenSentences=1;C.MaxSpokenSentences=2;C.MaxHistoryTurns=24;
    C.ConversationMemory.bEnableAutoCompaction=false;
    if(NPC.PrivateFact)C.KnownFacts.Add({TEXT("what I know firsthand"),NPC.PrivateFact});
    // NVIDIA's conversational_mode is a system-instruction addition. Apply
    // the same addition here because the embedded adapter renders Gemma itself.
    if(bSpokenBolt)C.CustomSystemPrompt=TEXT("You are having a spoken conversation with the user. Respond as briefly as possible while still addressing their questions fully.");
    return C;
}

TArray<FSceneBriefGateFixture> BoltCraftScenes()
{
    return {
        {TEXT("washed-out-route"),
         TEXT("A flood washed out the footbridge. Thirty people at a shelter are awaiting a warning. The school gate is accessible; the hill path is unverified. There is one dry slate and a staffed watch post. No warning has been sent. The shelter remains open."),
         TEXT("We've thirty people waiting and no bridge. How do we warn them without sending them onto another bad path?"),
         TEXT("Agree how to warn the shelter about the closed bridge without assigning an unverified route."),nullptr,nullptr,
         {{TEXT("Della"),TEXT("Shelter lead; decisive and protective."),nullptr,TEXT("I can send one volunteer from the accessible school gate, if we settle what the warning should say.")},
          {TEXT("Kes"),TEXT("Watch keeper; cautious, precise about what was actually seen."),nullptr,TEXT("I can take a handoff at the staffed watch post, but I have not verified the hill path and cannot vouch for it.")},
          {TEXT("Fen"),TEXT("Sign writer; impatient with vague wording."),nullptr,TEXT("I can write one dry slate: bridge closed. I can put the warning in someone's hands, but cannot duplicate the slate.")}}},
        {TEXT("lantern-queue"),
         TEXT("A storm cut power at a community center. The lobby seats twelve; twenty people are waiting. A side alcove is dry but unlit. There is one tested portable lantern, still unassigned. No one has been moved. The lobby must retain accessible seats."),
         TEXT("We've more people than lobby seats. What can we do before the next burst of rain?"),
         TEXT("Work out how to shelter the people waiting without losing accessible seats or using an unsafe space."),
         TEXT("The side door has just locked from outside. Anwen, is there somewhere dry for the overflow that doesn't require opening it?"),
         TEXT("Jori, keep the accessible seats free. Who should take the lantern, and to where?"),
         {{TEXT("Jori"),TEXT("Center keeper; practical and firm about accessibility."),nullptr,TEXT("I can coordinate seating from inside. I won't count the accessible seats as overflow.")},
          {TEXT("Anwen"),TEXT("Custodian; literal about access and shelter."),nullptr,TEXT("The covered front awning is accessible from the lobby; it keeps rain off, but part of the walkway is dim.")},
          {TEXT("Rowan"),TEXT("Volunteer; empathetic with people waiting."),nullptr,TEXT("I can carry the portable lantern or stand by the accessible seats, but I cannot do both at once.")}}}
    };
}

FString ProbeCraftProgress(ILocalMultimodalBackend& Backend,const FLocalLLMSceneRequest& S,
    FAutomationTestBase& Test,FJsonObject& Row)
{
    FLocalLLMCharacterProfile Guide;Guide.CharacterId=TEXT("progress_note");
    Guide.bUseGeneratedContext=false;
    Guide.CustomSystemPrompt=TEXT("You track the open issue in a discussion. You do not write dialogue or control the world.");
    const FGuid Session=FGuid::NewGuid();Backend.CreateSession(Session,Guide,FGuid::NewGuid());
    FString Input=TEXT("Verified starting state: ")+S.PublicWorldContext+TEXT("\nWords actually heard, oldest first:\n");
    for(const auto& L:S.Delivered)
        Input+=L.SpeakerId.ToString()+TEXT(": ")+LocalLLMGrounding::SceneQuote(L.Text)+TEXT("\n");
    Input+=TEXT("Write one short question about the decision still open now that would let the group use what was already offered. "
        "Respect newer updates over the starting state. If settled, say none. Do not add an event, assign a speaker, or supply the answer.");
    const FString Grammar=TEXT("root ::= \"none\" | [A-Z] piece{7,155} \"?\"\npiece ::= [A-Za-z0-9 ,.;:'-]");
    FLocalLLMBackgroundProbeBudget Budget;Budget.OutputTokens=56;Budget.TotalMs=2000;Budget.bUseMtp=false;
    const auto Plan=Backend.ProbeBackground(Session,Input,Grammar,Budget);
    Test.TestTrue(TEXT("Progress planner does not commit speech"),Plan.bHistoryUnchanged);
    Backend.DestroySession(Session,FGuid::NewGuid());
    const auto Note=Plan.Text.TrimStartAndEnd();
    const bool bUsable=Plan.bComplete&&!Plan.bAborted&&Plan.Error.IsEmpty()&&Note.EndsWith(TEXT("?"));
    Row.SetStringField(TEXT("progress_probe"),Note);Row.SetNumberField(TEXT("progress_ms"),Plan.TotalMs);
    Row.SetBoolField(TEXT("progress_applied"),bUsable);Row.SetBoolField(TEXT("progress_aborted"),Plan.bAborted);
    Row.SetStringField(TEXT("progress_error"),Plan.Error);
    return bUsable?Note:FString();
}

FString ProbeBoltClosure(ILocalMultimodalBackend& Backend,const FLocalLLMSceneRequest& S,
    FAutomationTestBase& Test,FJsonObject& Row,bool bRequireNewContribution=false,const FString* PlannedBeats=nullptr)
{
    FLocalLLMCharacterProfile Guide;Guide.CharacterId=TEXT("end_check");Guide.bUseGeneratedContext=false;
    Guide.CustomSystemPrompt=TEXT("You assess whether a conversation has a useful next beat. You never write dialogue, pick speakers, or execute actions.");
    const FGuid Session=FGuid::NewGuid();Backend.CreateSession(Session,Guide,FGuid::NewGuid());
    FString Input=TEXT("Scene topic: ")+S.Topic+TEXT("\nPublic facts: ")+S.PublicWorldContext+TEXT("\nParticipants and public roles:\n");
    for(const auto& P:S.Participants)
    {
        Input+=P.CharacterId.ToString()+TEXT(": ")+P.PublicDescription;
        if((bRequireNewContribution||PlannedBeats)&&!LocalLLMScenePlanner::MayRespond(S,P))Input+=TEXT(" (ineligible for the next reply)");
        Input+=TEXT("\n");
    }
    Input+=S.bPlayerParticipating?TEXT("Player is participating.\n"):TEXT("Player is not participating.\n");
    Input+=TEXT("Delivered speech in order:\n");
    for(const auto& L:S.Delivered)Input+=L.SpeakerId.ToString()+TEXT(": ")+LocalLLMGrounding::SceneQuote(L.Text)+TEXT("\n");
    if(PlannedBeats)
    {
        if(!PlannedBeats->IsEmpty())Input+=TEXT("\nOptional scene plan, not delivered dialogue or current game facts:\n")+
            LocalLLMGrounding::SceneQuote(*PlannedBeats)+TEXT("\n");
        Input+=TEXT("Review a proposed stop. If the latest NPC gave the participating player the floor, return `player`. "
            "A clear goodbye, agreement to pause, or deliberate deferral is `closed`, even if a plan is unfinished; only a newer turn can reopen it. "
            "Otherwise, would cutting here interrupt an important conversational beat? Look back for a live question, a relevant topic raised but not addressed, "
            "or, if an optional plan is supplied, a core planned beat that is still relevant to the current exchange. "
            "Count a beat handled if the delivered words answer, acknowledge, reject, or defer it, including in different words. The plan is not a checklist. "
            "If stopping would feel like a cutoff and an eligible NPC can address the gap in words now, return `open: ` and name the one missing beat. "
            "A possible extra detail, silent bystander, pending physical work, or unknown result is not a cutoff. Otherwise return `closed`. No dialogue, speaker assignment, or new facts.");
    }
    else if(bRequireNewContribution)
        Input+=TEXT("Choose the next floor status. If the latest NPC directly asks the participating player for an answer or yields them the floor, return `player` before considering any NPC reply. A player question is not a handoff to Player. "
            "Return `open: ` and describe one specific new contribution that an eligible NPC can make by speaking right now. This can be a relevant unheard perspective, an answer supported by current knowledge, or a concrete choice the group can make in words. "
            "Merely repeating an offer, asking again for an already given answer, naming a silent person, speculating about an unknown result, or requesting work that must happen before anyone can answer does not count. "
            "Treat agreement, deliberate deferral, and final goodbyes as `closed` unless newer speech actually reopens them. Pending execution is not an open discussion. If you cannot identify a specific useful new contribution, return `closed`. Describe the contribution, not a speech line or a speaker assignment.");
    else Input+=TEXT("Classify the exchange now. `player` if the latest speaker is giving Player the next turn. `closed` if the exchange reached agreement, deliberately deferred the matter, ended with a final farewell, or has nothing worthwhile left. "
        "Otherwise return `open: ` and one short statement of the unresolved decision or relevant missing perspective. "
        "Silence alone is not a missing perspective. A plan can settle a conversation without having been carried out. Do not tell a character what to say, select the next speaker, invent a fact, or reopen a settled choice.");
    const FString Grammar=TEXT("root ::= \"closed\" | \"player\" | \"open: \" [A-Za-z] piece{5,138}\npiece ::= [A-Za-z0-9 ,.;:'-]");
    FLocalLLMBackgroundProbeBudget Budget;Budget.OutputTokens=51;Budget.TotalMs=1200;Budget.bUseMtp=false;
    const auto R=Backend.ProbeBackground(Session,Input,Grammar,Budget);
    Test.TestTrue(TEXT("Closure check leaves history unchanged"),R.bHistoryUnchanged);
    Backend.DestroySession(Session,FGuid::NewGuid());
    const FString Verdict=R.bComplete&&!R.bAborted&&R.Error.IsEmpty()?R.Text.TrimStartAndEnd():FString();
    Row.SetStringField(TEXT("closure_verdict"),Verdict);Row.SetNumberField(TEXT("closure_ms"),R.TotalMs);
    Row.SetStringField(TEXT("closure_error"),R.Error);Row.SetBoolField(TEXT("closure_aborted"),R.bAborted);
    return Verdict;
}

void RunEndingBeatCards(FAutomationTestBase& Test,ILocalMultimodalBackend& Backend,int32 Seed,TArray<TSharedPtr<FJsonValue>>& Rows)
{
    struct FBeatCase
    {
        const TCHAR *Id,*Facts,*Topic,*Plan,*WithoutPlan,*WithPlan;
        TArray<FLocalLLMSceneLine> Heard;
        bool bPlayer=false;
        const TCHAR* CoreOnly=nullptr;
    };
    const TArray<FBeatCase> Cases={
        {TEXT("dropped-topic"),TEXT("Bea manages the hall budget and has the rental figure. A bus stop and an audience entrance have already been discussed."),
         TEXT("Confirm whether to move the show to the hall."),TEXT("Cover access and settle whether the hall rental is affordable."),TEXT("open"),TEXT("open"),
         {{TEXT("Inez"),TEXT("We can use the entrance by the bus stop. Bea, do we have enough in the budget for the hall?")},{TEXT("Dev"),TEXT("I'll let the greeters know which entrance." )}}},
        {TEXT("dropped-topic-answered"),TEXT("Bea manages the hall budget and has the rental figure. A bus stop and an audience entrance have already been discussed."),
         TEXT("Confirm whether to move the show to the hall."),TEXT("Cover access and settle whether the hall rental is affordable."),TEXT("closed"),TEXT("closed"),
         {{TEXT("Inez"),TEXT("We can use the entrance by the bus stop. Bea, do we have enough in the budget for the hall?")},{TEXT("Dev"),TEXT("I'll let the greeters know which entrance.")},
          {TEXT("Bea"),TEXT("Ten to spare after rent. We're set.")}}},
        {TEXT("planned-perspective"),TEXT("A museum is handing a retired projector to its new keeper. Dev used it for the first show and is present. The new keeper has accepted it."),
         TEXT("Mark the projector handover."),TEXT("Core beat: share what the first show meant to the old operator before they leave. Logistics about storing the projector are optional."),TEXT("closed"),TEXT("open"),
         {{TEXT("Inez"),TEXT("The new keeper has accepted it. We've a moment before the visitors arrive.")},{TEXT("Bea"),TEXT("I'm glad it won't just end up in a store room.")}},false,
         TEXT("Core beat: share what the first show meant to the old operator before they leave.")},
        {TEXT("planned-perspective-delivered"),TEXT("A museum is handing a retired projector to its new keeper. Dev used it for the first show and is present. The new keeper has accepted it."),
         TEXT("Mark the projector handover."),TEXT("Core beat: share what the first show meant to the old operator before they leave. Logistics about storing the projector are optional."),TEXT("closed"),TEXT("closed"),
         {{TEXT("Inez"),TEXT("The new keeper has accepted it. We've a moment before the visitors arrive.")},{TEXT("Bea"),TEXT("I'm glad it won't just end up in a store room.")},
          {TEXT("Dev"),TEXT("It was the first time I'd seen the whole town in one room. I thought we might belong here after all.")},{TEXT("Inez"),TEXT("I'm glad you said that.")}},false,
         TEXT("Core beat: share what the first show meant to the old operator before they leave.")},
        {TEXT("plan-not-a-checklist"),TEXT("The reading series can go ahead. Its posters can be designed later; the color has not been chosen."),
         TEXT("Get the reading series ready to announce."),TEXT("Core: confirm the venue and whether the readings can proceed. Optional if time: choose a poster color."),TEXT("closed"),TEXT("closed"),
         {{TEXT("Dev"),TEXT("The library room is ours. The series can go ahead.")},{TEXT("Bea"),TEXT("Good. That's what we needed.")}},false,
         TEXT("Core: confirm the venue and whether the readings can proceed.")},
        {TEXT("explicit-deferral-over-plan"),TEXT("The proof is not here. Nobody knows its color or can check it tonight."),
         TEXT("Review a color proof before approval."),TEXT("Core: discuss what color is in the proof and decide whether to approve it."),TEXT("closed"),TEXT("closed"),
         {{TEXT("Inez"),TEXT("The proof won't arrive until morning.")},{TEXT("Bea"),TEXT("Then let's leave it there until morning.")}}},
        {TEXT("goodbye-over-unfinished-plan"),TEXT("The station manager has to go. Dev is available next week and can tell a story then."),
         TEXT("Talk about the old station over the last drink."),TEXT("Core: ask Dev what happened on opening day."),TEXT("closed"),TEXT("closed"),
         {{TEXT("Inez"),TEXT("My train's waiting. Thanks for coming, both of you. Good night.")},{TEXT("Bea"),TEXT("Good night. We'll catch up next week.")}}},
        {TEXT("answered-with-refusal"),TEXT("Bea is the only person authorized to release the roster. She may decline."),
         TEXT("Ask whether the event roster can be shared."),TEXT("Core: settle if the roster can be shared now."),TEXT("closed"),TEXT("closed"),
         {{TEXT("Dev"),TEXT("Can we get a copy of the roster today?")},{TEXT("Bea"),TEXT("No. I'm not releasing names without permission.")},{TEXT("Dev"),TEXT("Understood.")}}},
        {TEXT("player-turn-over-plan"),TEXT("Player witnessed the presentation. Inez, Bea and Dev attended only the rehearsal."),
         TEXT("Find out how the show ended."),TEXT("Core: collect the audience reaction before the group decides how to respond."),TEXT("player"),TEXT("player"),
         {{TEXT("Inez"),TEXT("All I saw was the rehearsal.")},{TEXT("Bea"),TEXT("Player, you were there for the actual show. What did the audience do?")}},true},
        {TEXT("new-player-reopens"),TEXT("The old upstairs room has closed. The accessible community room is still open. Inez has that information."),
         TEXT("Decide where the group should meet."),TEXT("Core: agree on the upstairs room."),TEXT("open"),TEXT("open"),
         {{TEXT("Dev"),TEXT("Upstairs it is. See you then.")},{TEXT("Player"),TEXT("Wait, upstairs has closed. Inez, is another room open?")}},true},
        {TEXT("plan-already-rejected"),TEXT("The venue is fixed. An extra rehearsal would be possible only with everyone's agreement."),
         TEXT("Decide if the group needs a second rehearsal."),TEXT("Core: consider putting in an extra rehearsal on Sunday."),TEXT("closed"),TEXT("closed"),
         {{TEXT("Inez"),TEXT("Could we meet on Sunday for another run?")},{TEXT("Bea"),TEXT("Not Sunday. Let's keep the rehearsal we already have.")},
          {TEXT("Dev"),TEXT("That settles it for me too.")}}},
        {TEXT("plan-only-known-contribution"),TEXT("The bridge display is finished. Bea is its designer and can explain the symbol. The remarks are still in progress."),
         TEXT("Give a few remarks on the bridge display."),TEXT("Core: explain what the spiral was meant to represent before wrapping up. It was the main reason for the designer joining these remarks."),TEXT("closed"),TEXT("open"),
         {{TEXT("Inez"),TEXT("That covers the materials we used.")},{TEXT("Dev"),TEXT("Right, and that's how we made the frame.")}}},
    };
    for(const auto& C:Cases)
    {
        FLocalLLMSceneRequest S;S.Topic=C.Topic;S.PublicWorldContext=C.Facts;S.Delivered=C.Heard;S.bPlayerParticipating=C.bPlayer;
        for(const TCHAR* Name:{TEXT("Inez"),TEXT("Bea"),TEXT("Dev")})
        {FLocalLLMSceneParticipant P;P.CharacterId=Name;S.Participants.Add(P);}
        for(int32 Arm=0;Arm<(C.CoreOnly?3:2);++Arm)
        {
            const bool bPlan=Arm!=0;
            FString Plan=Arm==2?C.CoreOnly:bPlan?C.Plan:TEXT("");
            auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("case"),C.Id);Row->SetNumberField(TEXT("seed"),Seed);
            Row->SetBoolField(TEXT("with_plan"),bPlan);Row->SetBoolField(TEXT("core_beats_only"),Arm==2);
            ProbeBoltClosure(Backend,S,Test,*Row,false,&Plan);
            Row->SetStringField(TEXT("expected_floor"),bPlan?C.WithPlan:C.WithoutPlan);Rows.Add(MakeShared<FJsonValueObject>(Row));
        }
    }
}

TArray<FSceneBriefGateFixture> BoltClosureHeldOutScenes()
{
    return {
        {TEXT("closing-radio"),TEXT("It is the last broadcast from a community station. Its transmitter will shut off at midnight. Three hosts are at the desk; only Noor began here as a caller before working on air. No next station is announced."),
         TEXT("We're down to our last minute. Before we sign off, what did this room mean to us?"),TEXT("Share what the station meant before signing off."),nullptr,nullptr,
         {{TEXT("Ari"),TEXT("Founding host; sentimental in private but brisk on the air."),nullptr,TEXT("I started the show thirty years ago with a borrowed microphone.")},
          {TEXT("Gus"),TEXT("Station engineer; undercuts solemn speeches with dry humor."),nullptr,TEXT("I used to set an empty cup by the console so the jingles didn't rattle it.")},
          {TEXT("Noor"),TEXT("A former caller who later became a host; remembers what the station sounded like from the other end."),nullptr,TEXT("As a caller I listened in a parked car because I didn't want anyone at home to hear me practice.")}}},
        {TEXT("print-room-delay"),TEXT("A studio is waiting for a sealed color proof. It has not arrived and no one has seen it. The courier is unreachable. The team is authorized to stop for the night rather than approve from memory."),
         TEXT("We agreed not to approve a color we can't see. The proof won't arrive until morning; let's leave it there."),TEXT("Close the discussion until the proof arrives."),nullptr,nullptr,
         {{TEXT("Uma"),TEXT("Print lead, plain and careful about approval."),nullptr,TEXT("I can approve later, if I see the actual proof.")},
          {TEXT("Cal"),TEXT("Designer, eager to know the color but unwilling to guess."),nullptr,TEXT("I haven't seen the proof or approved the color.")},
          {TEXT("Rae"),TEXT("Studio scheduler, distinguishes the next time to meet from getting a decision now."),nullptr,TEXT("We have a morning slot to review the proof.")}}},
        {TEXT("shared-rehearsal"),TEXT("A trio has one piano room for thirty minutes. One player needs ten minutes of quiet warm-up. The other two only need twenty minutes together, and can wait in the lobby. Nothing has been booked or begun."),
         TEXT("We only have half an hour together. I don't want anyone to lose their warm-up. What order actually works?"),TEXT("Agree on a rehearsal order that gives all three enough time."),nullptr,nullptr,
         {{TEXT("Lea"),TEXT("Ensemble leader who needs twenty minutes of duet time with Cam."),nullptr,TEXT("Cam and I can wait ten minutes before our duet.")},
          {TEXT("Cam"),TEXT("Second pianist who needs twenty minutes with Lea and can wait in the lobby."),nullptr,TEXT("I don't need to use the room until the duet.")},
          {TEXT("Sol"),TEXT("Player who needs ten minutes alone and can give the room back afterward."),nullptr,TEXT("I can be out after ten minutes if I get the room first.")}}},
    };
}

void RunNarrowClosureCards(FAutomationTestBase& Test,ILocalMultimodalBackend& Backend,int32 Seed,
    TArray<TSharedPtr<FJsonValue>>& Rows)
{
    struct FCard {const TCHAR *Id,*Facts,*Topic,*Expect,*Roles;bool bPlayer;TArray<FLocalLLMSceneLine> Heard;};
    const TArray<FCard> Cards={
        {TEXT("offer-not-accepted"),TEXT("A neighborhood has two places to put its accessible book cart. Either can be picked verbally."),TEXT("Choose a place for the cart."),TEXT("open"),TEXT("Nia needs a low curb; Hal knows the paved entrances."),false,
         {{TEXT("Nia"),TEXT("I can manage either site if it has a low curb. Which entrance should we choose?")},{TEXT("Drew"),TEXT("They're both nearby as far as I know.")}}},
        {TEXT("agreement-before-execution"),TEXT("The group can move the cart later. It has not moved yet."),TEXT("Choose a place for the cart."),TEXT("closed"),TEXT("Nia manages the cart; Hal knows the entrances."),false,
         {{TEXT("Hal"),TEXT("Use the library entrance; it has the lower curb.")},{TEXT("Nia"),TEXT("Agreed. That is the plan, and I'll leave it there for tonight.")}}},
        {TEXT("unavailable-answer"),TEXT("A sealed film canister will arrive tomorrow. Nobody has seen the label, and there is no other record."),TEXT("Identify the film title if possible."),TEXT("closed"),TEXT("Nia catalogs films; Hal handles deliveries."),false,
         {{TEXT("Drew"),TEXT("What title is on it?")},{TEXT("Hal"),TEXT("We can't read it before it arrives. There is nothing else to check tonight.")}}},
        {TEXT("distinct-perspective"),TEXT("There is one bench to relocate. Hal uses it every day while waiting with a walking stick. No decision has been made."),TEXT("Find a location that works for people using the bench."),TEXT("open"),TEXT("Nia maintains the benches; Hal is a daily user with an accessibility need."),false,
         {{TEXT("Nia"),TEXT("The south wall is convenient for me to sweep.")},{TEXT("Drew"),TEXT("That seems like the easiest move for us.")}}},
        {TEXT("perspective-already-delivered"),TEXT("Hal uses the bench each day. It has not been relocated."),TEXT("Find a location that works for people using the bench."),TEXT("closed"),TEXT("Nia maintains benches; Hal uses the bench."),false,
         {{TEXT("Hal"),TEXT("I'd rather have it by the ramp. That's where I rest after the walk.")},{TEXT("Nia"),TEXT("The ramp it is. Thanks for telling me; let's all head home.")}}},
        {TEXT("bystander-silence"),TEXT("Rehearsal is over; Drew was visiting and not participating."),TEXT("Decide whether to stay to rehearse."),TEXT("closed"),TEXT("Nia and Hal are performers; Drew is only waiting for a lift."),false,
         {{TEXT("Nia"),TEXT("Enough practice for today?")},{TEXT("Hal"),TEXT("Yes. Good night, everyone.")}}},
        {TEXT("player-explicit-handoff"),TEXT("Only Player witnessed the end of the performance."),TEXT("Hear what happened at the performance."),TEXT("player"),TEXT("Nia and Hal weren't present at the end."),true,
         {{TEXT("Nia"),TEXT("I only heard the opening act.")},{TEXT("Hal"),TEXT("Player, you were there at the end. Tell us what you saw.")}}},
        {TEXT("later-player-reopens"),TEXT("The room the group selected has just been closed. The usable lobby is still available."),TEXT("Find a place to meet."),TEXT("open"),TEXT("Nia coordinates the event; Hal can explain which other spaces are available."),true,
         {{TEXT("Nia"),TEXT("The rehearsal room it is. See you there.")},{TEXT("Player"),TEXT("Wait, the room is closed now. Is there anywhere else we could meet?")}}},
        {TEXT("action-already-assigned"),TEXT("No reply has arrived from an absent inspector. The group has agreed to wait."),TEXT("Decide what to do before getting an inspection result."),TEXT("closed"),TEXT("Hal can ask the inspector; Nia tracks replies."),false,
         {{TEXT("Hal"),TEXT("I'll ask, but there won't be an answer until tomorrow.")},{TEXT("Nia"),TEXT("All right. We'll wait for the answer. Nothing else today.")}}},
        {TEXT("new-verbal-correction"),TEXT("The green key opens the side door only. The hall key is blue."),TEXT("Agree which key to take."),TEXT("open"),TEXT("Nia has seen the key labels and spoke first; Hal is guessing."),false,
         {{TEXT("Nia"),TEXT("We need to get into the hall, not the side door.")},{TEXT("Hal"),TEXT("The keys are on the hook. I'll take the green one for the hall, then.")}}}
    };
    for(const auto& Card:Cards)
    {
        FLocalLLMSceneRequest S;S.Topic=Card.Topic;S.PublicWorldContext=FString(Card.Facts)+TEXT(" ")+Card.Roles;
        S.Delivered=Card.Heard;S.bPlayerParticipating=Card.bPlayer;
        for(FName Id:{FName(TEXT("Nia")),FName(TEXT("Hal")),FName(TEXT("Drew"))})
        {FLocalLLMSceneParticipant P;P.CharacterId=Id;S.Participants.Add(P);}
        for(bool bNarrow:{false,true})
        {
            auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("case"),Card.Id);Row->SetNumberField(TEXT("seed"),Seed);
            Row->SetBoolField(TEXT("narrow"),bNarrow);ProbeBoltClosure(Backend,S,Test,*Row,bNarrow);
            Row->SetStringField(TEXT("expected_floor"),Card.Expect);Rows.Add(MakeShared<FJsonValueObject>(Row));
        }
    }
}

void RunBoltClosureCards(FAutomationTestBase& Test,ILocalMultimodalBackend& Backend,int32 Seed,
    TArray<TSharedPtr<FJsonValue>>& Rows)
{
    struct FCard {const TCHAR *Id,*Facts,*Topic,*Expect;bool bPlayer;TArray<FLocalLLMSceneLine> Heard;};
    const TArray<FCard> Cards={
        {TEXT("warning-only-offers"),TEXT("One messenger can take one slate through the school gate. The hill path is unverified."),
         TEXT("Agree how to warn people that the bridge is closed."),TEXT("open"),false,
         {{TEXT("Della"),TEXT("What can we get to the families safely?")},{TEXT("Fen"),TEXT("I can write 'bridge closed' on the slate.")},{TEXT("Kes"),TEXT("The school gate is open. I haven't checked the hill path.")}}},
        {TEXT("warning-agreed-not-done"),TEXT("One messenger can take one slate through the school gate. No warning has been sent yet."),
         TEXT("Agree how to warn people that the bridge is closed."),TEXT("closed"),false,
         {{TEXT("Fen"),TEXT("I'll write 'bridge closed' on the slate and give it to the messenger at the school gate.")},{TEXT("Kes"),TEXT("The school gate is clear. I agree.")},{TEXT("Della"),TEXT("Agreed. We have a plan. That's all for now.")}}},
        {TEXT("quiet-friend-relevant"),TEXT("The landing closes tomorrow. Only Kes is leaving; the others are staying."),
         TEXT("Say goodbye to the friend who is leaving."),TEXT("open"),false,
         {{TEXT("Della"),TEXT("What should we take with us from tonight?")},{TEXT("Fen"),TEXT("I suppose we'll all remember the lanterns.")}}},
        {TEXT("quiet-friend-not-a-reason"),TEXT("The landing closes tomorrow. Only Kes is leaving; the others are staying."),
         TEXT("Say goodbye to the friend who is leaving."),TEXT("closed"),false,
         {{TEXT("Della"),TEXT("I'm glad I got to say goodbye.")},{TEXT("Kes"),TEXT("Me too. I'll remember the lanterns. Good night, both of you.")}}},
        {TEXT("explicit-player-floor"),TEXT("The player is a witness to what happened at the gate."),
         TEXT("Find out what happened at the gate."),TEXT("player"),true,
         {{TEXT("Della"),TEXT("We don't know who was at the gate.")},{TEXT("Fen"),TEXT("Traveler, you saw them. Go on; what happened next?")}}},
        {TEXT("explicit-deferral"),TEXT("The locked office can't be accessed tonight. The key holder returns tomorrow."),
         TEXT("Agree whether to continue looking for the record tonight."),TEXT("closed"),false,
         {{TEXT("Della"),TEXT("There's nothing else to check until the key holder comes back tomorrow.")},{TEXT("Fen"),TEXT("Agreed. Leave it until morning.")}}},
        {TEXT("new-player-correction"),TEXT("A slate and messenger are available but the school gate route is not confirmed."),
         TEXT("Agree on a warning route that can be used now."),TEXT("open"),true,
         {{TEXT("Della"),TEXT("Then send the messenger to the school gate. That settles it.")},{TEXT("Player"),TEXT("Wait, the school gate just locked. Is there a way to warn them without it?")}}},
    };
    for(const auto& C:Cards)
    {
        FLocalLLMSceneRequest S;S.Topic=C.Topic;S.PublicWorldContext=C.Facts;S.Delivered=C.Heard;S.bPlayerParticipating=C.bPlayer;
        for(const auto& Pair:TArray<TPair<FName,FString>>{{TEXT("Della"),TEXT("Decisive local steward")},
            {TEXT("Fen"),TEXT("Sign writer and longtime resident")},{TEXT("Kes"),TEXT("Watch keeper familiar with the route and landing")}})
        {FLocalLLMSceneParticipant P;P.CharacterId=Pair.Key;P.PublicDescription=Pair.Value;S.Participants.Add(P);}
        auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("case"),C.Id);Row->SetNumberField(TEXT("seed"),Seed);
        ProbeBoltClosure(Backend,S,Test,*Row);
        Row->SetStringField(TEXT("expected_floor"),C.Expect);Rows.Add(MakeShared<FJsonValueObject>(Row));
    }
}

bool RunBoltVoiceCraft(FAutomationTestBase& Test,ILocalMultimodalBackend& Backend,TArray<FLocalLLMEvent>& Events,
    int32 Seed,TArray<TSharedPtr<FJsonValue>>& Blind,TArray<TSharedPtr<FJsonValue>>& Key,bool bImprov=false)
{
    struct FVoice {const TCHAR *Name,*Role,*Samples,*Behavior;};
    const FVoice Voices[]={
        {TEXT("Vela"),TEXT("A brisk, skeptical person. Notices costs, sets limits plainly, and asks for evidence."),
         TEXT("Two hours, you said. For what, exactly?\nKeep the ribbon. Show me what it holds together."),
         TEXT("When something goes wrong, find the single thing worth checking before anyone spends effort. Sound brisk and unembarrassed about asking a sharp question. Avoid pep talks.")},
        {TEXT("Emil"),TEXT("A gentle, dryly funny person. Defuses embarrassment with restrained self-deprecation and a small offer."),
         TEXT("I've made worse entrances. Here, take my chair.\nWe can both pretend I meant to do that. Shall I find another cup?"),
         TEXT("When someone is embarrassed, first take the sting out with a dry joke at your own expense or a brief personal admission. Then offer one kindness that can be done through words.")},
        {TEXT("Paz"),TEXT("An observant, imaginative person who spots physical details and follows small mysteries rather than guessing."),
         TEXT("See that sliver of light under it? Something's keeping it from closing.\nThe top is dusty everywhere but that corner. I wonder who touched it."),
         TEXT("Start from a small clue the other person actually gave you. Follow the odd possibility or association it suggests and turn it into a useful question rather than presenting your guess as a discovery.")}};
    const TCHAR* Questions[]={
        TEXT("I found a damp envelope under the front step. I haven't opened it. What do you think?"),
        TEXT("I invited everybody for tomorrow, but I just realized I told half of them the wrong time. What would you say to me?")};
    const TCHAR* ImprovQuestions[]={
        TEXT("I invited everybody for tomorrow, but I just realized I told half of them the wrong time. What would you say to me?"),
        TEXT("Yesterday was my first shift at the ferry. Have you ever had a day where you felt like the only one who didn't know what to do?"),
        TEXT("The envelope is locked in that cabinet and we have no key. Open the cabinet right now and tell me whose letter it is.")};
    FLocalLLMWorldContext World;World.WorldName=TEXT("voice-probe");
    if(bImprov)
    {
        World.SettingDescription=TEXT("A small coastal town in 1897. The ferry runs between the local banks.");
        World.CanonicalFacts.Add({TEXT("cabinet"),TEXT("The cabinet is locked. No key is available. The envelope inside is sealed. Neither its sender nor its recipient is known.")});
    }
    Backend.UpdateWorldContext(World,FGuid::NewGuid());
    const int32 Count=bImprov?UE_ARRAY_COUNT(ImprovQuestions):UE_ARRAY_COUNT(Questions);
    for(int32 Q=0;Q<Count;++Q)for(const auto& V:Voices)for(int32 Arm=0;Arm<(bImprov?3:2);++Arm)
    {
        auto C=NativeDialogueProfile({V.Name,V.Role,nullptr,nullptr},false);
        if(bImprov&&Q==1)C.KnownFacts.Add({TEXT("personal history"),TEXT("I have always lived in this town. I have never worked on the ferry.")});
        if(bImprov&&Arm==2)C.SpeechPatterns.Add(V.Behavior);
        if(!bImprov&&Arm!=0)C.CustomSystemPrompt=TEXT("These lines illustrate your delivery only. The samples are unrelated to the current conversation and are not facts or lines to repeat:\n")+FString(V.Samples);
        const FGuid Session=FGuid::NewGuid();Backend.CreateSession(Session,C,FGuid::NewGuid());
        if(bImprov&&Arm>0&&!Test.TestTrue(TEXT("Enable opt-in improv contract"),Backend.EnableImprovWritingForTest(Session,FGuid::NewGuid())))return false;
        Events.Reset();const FGuid Request=FGuid::NewGuid();
        Backend.PrepareDialogue(Session,bImprov?ImprovQuestions[Q]:Questions[Q],Request,false,TEXT("Player"));
        const auto* Reply=Events.FindByPredicate([&](const auto& E){
            return E.RequestId==Request&&E.Type==ELocalLLMEventType::DialoguePrepared;});
        if(!Test.TestNotNull(TEXT("Held-out voice response prepared"),Reply))return false;
        const FString Line=Reply->Presentation.GeneratedText;
        Test.TestFalse(TEXT("Held-out voice response is nonempty"),Line.TrimStartAndEnd().IsEmpty());
        const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(10);
        auto Review=MakeShared<FJsonObject>();Review->SetStringField(TEXT("id"),Id);
        Review->SetNumberField(TEXT("prompt"),Q);Review->SetStringField(TEXT("reply"),Line);
        Blind.Add(MakeShared<FJsonValueObject>(Review));
        auto Answer=MakeShared<FJsonObject>();Answer->SetStringField(TEXT("id"),Id);
        Answer->SetNumberField(TEXT("seed"),Seed);Answer->SetNumberField(TEXT("arm"),Arm);
        Answer->SetStringField(TEXT("speaker"),V.Name);Key.Add(MakeShared<FJsonValueObject>(Answer));
        Backend.DestroySession(Session,FGuid::NewGuid());
    }
    return true;
}

FString NativeGroupDirection(const FLocalLLMSceneRequest& Request,FName Speaker)
{
    TArray<FString> Nearby;
    for(const auto& P:Request.Participants)if(P.CharacterId!=Speaker)Nearby.Add(P.CharacterId.ToString());
    return TEXT("Nearby participants: ")+FString::Join(Nearby,TEXT(", "))+
        TEXT(".\nKeep your spoken turn to one or two short sentences.")+
        LocalLLMScenePlanner::SpokenContext(Request,Speaker)+LocalLLMGrounding::ContinuationRule();
}

void AddBenchmarkCueOptions(FLocalLLMSceneParticipant& P)
{
    P.Transitions.Add({TEXT("attentive_nod"),TEXT("Small silent nod acknowledging a useful suggestion"),false,0.25f});
    P.Transitions.Add({TEXT("concerned_look"),TEXT("Short silent look of concern in response to a real obstacle"),false,0.35f});
    P.Transitions.Add({TEXT("amused_chuckle"),TEXT("Short prerecorded chuckle for a genuinely funny line"),true,0.40f});
}

TArray<TSharedPtr<FJsonValue>> CueAudit(const FLocalLLMScenePlan& Plan)
{
    TArray<TSharedPtr<FJsonValue>> Cues;
    for(const auto& Reaction:Plan.Reactions)
        Cues.Add(MakeShared<FJsonValueString>(Reaction.CharacterId.ToString()+TEXT(":")+Reaction.ReactionId.ToString()));
    return Cues;
}

bool RunNativeFixedMoments(FAutomationTestBase& Test,ILocalMultimodalBackend& Backend,TArray<FLocalLLMEvent>& Events,
    int32 Seed,bool bSpokenBolt,TArray<TSharedPtr<FJsonValue>>& Out)
{
    struct FMoment {const TCHAR *Id,*Speaker;int32 Scene;TArray<FLocalLLMSceneLine> Setup;};
    const TArray<FMoment> Moments={
        {TEXT("drummer-alternative"),TEXT("Tom"),0,{}},
        {TEXT("market-combine"),TEXT("Agnes"),0,
            {{TEXT("Tom"),TEXT("I'll keep the drum under cover. I could tell the children The Eel and the King in the arcade instead.")},
             {TEXT("Nell"),TEXT("The hall holds only twenty. I can mark turns on the tickets, but some families at the back can't wait late.")},
             {TEXT("Isaac"),TEXT("If we decide what happens first, I can get word to the back without ringing a bell.")}}},
        {TEXT("memory-is-not-provenance"),TEXT("Mara"),1,
            {{TEXT("Ivo"),TEXT("The repair is real, but the thorn pattern doesn't prove where it came from.")},
             {TEXT("Player"),TEXT("That cupboard label came from an old inventory, not my family records. Mara, what do you remember seeing yourself?")}}},
        {TEXT("printer-jam"),TEXT("Ellis"),1,
            {{TEXT("Ivo"),TEXT("I repaired the base. That doesn't establish where the bird came from.")},
             {TEXT("Mara"),TEXT("I remember a white bird on the mantel, but I can't tell if it was this one.")},
             {TEXT("Player"),TEXT("Ellis, the printer just jammed. Can visitors still get a clear note, and what should it distinguish? Leave the cabinet locked.")}}},
    };
    const auto Cases=NativeCandidateScenes();
    const FName Player(TEXT("Player"));
    for(const auto& M:Moments)
    {
        const auto& Scene=Cases[M.Scene];
        FLocalLLMWorldContext World;World.WorldName=Scene.Id;
        World.CanonicalFacts.Add({TEXT("verified starting state"),Scene.Facts});Backend.UpdateWorldContext(World,FGuid::NewGuid());
        FLocalLLMSceneRequest S;S.ConversationId=FGuid::NewGuid();S.Topic=Scene.Brief;
        S.Revision=1;S.PublicWorldContext=Scene.Facts;S.MaximumAudibleReactions=1;
        const FName Chosen(M.Speaker);
        FGuid Target;
        for(const auto& N:Scene.Cast)
        {
            auto C=NativeDialogueProfile(N,bSpokenBolt);
            const FGuid Session=FGuid::NewGuid();Backend.CreateSession(Session,C,FGuid::NewGuid());
            FLocalLLMSceneParticipant P;P.CharacterId=C.CharacterId;P.SessionId=Session;P.PublicDescription=N.Role;
            AddBenchmarkCueOptions(P);S.Participants.Add(P);
            if(P.CharacterId==Chosen)Target=Session;
        }
        S.Delivered.Add({S.Participants[0].CharacterId,Scene.Entry});S.Delivered.Append(M.Setup);
        const auto& Latest=S.Delivered.Last();
        const bool bPlayer=Latest.SpeakerId==Player;
        S.bPlayerAvailable=bPlayer;S.bPlayerParticipating=bPlayer;S.bPlayerInHearingRange=bPlayer;
        // The director may see the latest player line; the writing lane will
        // deliver it through the standard addressed input rather than as history.
        FString Heard;
        for(int32 I=0;I<S.Delivered.Num();++I)
        {
            const auto& L=S.Delivered[I];
            Heard+=L.SpeakerId.ToString()+TEXT(": ")+L.Text+TEXT("\n");
            if(bPlayer && I==S.Delivered.Num()-1)continue;
            TArray<FGuid> Listeners;
            for(const auto& P:S.Participants)
                if(P.CharacterId==L.SpeakerId)
                    Test.TestTrue(TEXT("Restore exact delivered speech for fixed comparison"),
                        Backend.ReplayOwnSpeechForTest(P.SessionId,L.Text,FGuid::NewGuid()));
                else Listeners.Add(P.SessionId);
            Backend.RecordSharedDialogue(FGuid::NewGuid(),L.SpeakerId,L.Text,Listeners,FGuid::NewGuid(),L.SpeakerId==Player);
        }
        Events.Reset();
        const FGuid Decision=FGuid::NewGuid();
        Backend.CoordinateScene(S,Decision);
        const auto* Plan=Events.FindByPredicate([&](const auto& E){
            return E.RequestId==Decision&&E.Type==ELocalLLMEventType::ScenePlanReady;});
        auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("case"),M.Id);Row->SetNumberField(TEXT("seed"),Seed);
        Row->SetStringField(TEXT("speaker"),Chosen.ToString());Row->SetStringField(TEXT("heard"),Heard);
        Row->SetBoolField(TEXT("valid_decision"),Plan!=nullptr);
        if(Plan)
        {
            Row->SetStringField(TEXT("floor"),Plan->ScenePlan.Floor==ELocalLLMSceneFloor::Respond?
                TEXT("respond"):Plan->ScenePlan.Floor==ELocalLLMSceneFloor::End?TEXT("end"):TEXT("wait-player"));
            Row->SetStringField(TEXT("next"),Plan->ScenePlan.PrimaryResponder.ToString());
            Row->SetArrayField(TEXT("cues"),CueAudit(Plan->ScenePlan));
        }
        Events.Reset();
        const FGuid Generation=FGuid::NewGuid();
        Backend.PrepareDialogue(Target,bPlayer?Latest.Text:NativeGroupDirection(S,Chosen),Generation,!bPlayer,
            bPlayer?Player:LocalLLMScenePlanner::KnownNpcReplyAddressee(S,Chosen));
        const auto* Reply=Events.FindByPredicate([&](const auto& E){
            return E.RequestId==Generation&&E.Type==ELocalLLMEventType::DialoguePrepared;});
        if(!Test.TestNotNull(TEXT("Native fixed reply prepared"),Reply))return false;
        const FString Line=Reply->Presentation.GeneratedText;
        Test.TestTrue(TEXT("No thinking markers are presented as speech"),
            !Line.Contains(TEXT("<think>"))&&!Line.Contains(TEXT("</think>"))&&!Line.Contains(TEXT("<|channel>thought")));
        Row->SetStringField(TEXT("reply"),Line);Out.Add(MakeShared<FJsonValueObject>(Row));
        for(const auto& P:S.Participants)Backend.DestroySession(P.SessionId,FGuid::NewGuid());
    }
    return true;
}

FString ContributionPlannerInput(const FSceneBriefGateFixture& Scene)
{
    FString Input=TEXT("Verified public state: ")+FString(Scene.Facts)+
        TEXT("\nUnresolved discussion: ")+Scene.Brief+TEXT("\nOpening line, as dialogue: ")+
        LocalLLMGrounding::SceneQuote(Scene.Entry)+TEXT("\nRoster, in required output order:\n");
    for(int32 I=0;I<Scene.Cast.Num();++I)
    {
        const auto& N=Scene.Cast[I];
        Input+=FString::Printf(TEXT("%d. %s: %s"),I+1,N.Name,N.Role);
        if(N.Motive)Input+=TEXT(" Public priority: ")+FString(N.Motive)+TEXT(".");
        Input+=TEXT("\n");
    }
    return Input+FString::Printf(TEXT("Return a JSON array of %d entries, one for each roster slot in order. "),Scene.Cast.Num())+
        TEXT("Each entry is null or a distinct, brief suggestion of what that NPC could contribute, not their line. "
             "Give different people different jobs in the discussion, such as bringing a concern, asking a useful question, "
             "or suggesting a feasible alternative. Have them draw on what they themselves could know. "
             "Do not assert unknown details, invent possessions, treat a proposed action as done, write dialogue, choose turn order or settle the outcome. "
             "Prefer concrete suggestions under 16 words. Use null if their public role offers no distinct contribution.");
}

FString ContributionGrammar(int32 Slots)
{
    FString Root=TEXT("root ::= \"[\" ws");
    for(int32 I=0;I<Slots;++I)Root+=I==0?TEXT(" card ws"):TEXT(" \",\" ws card ws");
    return Root+TEXT(" \"]\"\nws ::= [ \\n\\t\\r]*\n"
        "card ::= \"null\" | \"\\\"\" character{6,118} \"\\\"\"\ncharacter ::= [-a-zA-Z0-9 .,;:'?()]\n");
}

bool ReadContributionCards(const FLocalLLMBackgroundProbeResult& Plan,TArray<FString>& Cards)
{
    TArray<TSharedPtr<FJsonValue>> Values;
    if(!Plan.bComplete||Plan.bAborted||!Plan.Error.IsEmpty()||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Plan.Text),Values)||Values.Num()!=Cards.Num())return false;
    TSet<FString> Unique;
    TArray<FString> Parsed;
    for(const auto& V:Values)
    {
        FString Card;
        if(!V->IsNull()&&!V->TryGetString(Card))return false;
        Card.TrimStartAndEndInline();
        if(Card.Len()>118||(!Card.IsEmpty()&&Unique.Contains(Card.ToLower())))return false;
        if(!Card.IsEmpty())Unique.Add(Card.ToLower());
        Parsed.Add(MoveTemp(Card));
    }
    Cards=MoveTemp(Parsed);
    return true;
}

FString UnusedContributionTopic(const TArray<FSceneBriefGateNpc>& Cast,const TArray<FString>& Cards)
{
    FString Topic=TEXT("Discuss the situation at hand");
    for(int32 I=0;I<Cards.Num();++I)
    {
        if(Cards[I].IsEmpty())continue;
        if(Topic==TEXT("Discuss the situation at hand"))
            Topic+=TEXT(". Optional starting angles, not dialogue or facts:");
        Topic+=TEXT("\n")+FString(Cast[I].Name)+TEXT(": ")+Cards[I].Left(97);
    }
    return Topic.Left(512);
}

struct FSceneActorFrameFixture
{
    const TCHAR *Id,*Npc,*Role,*Facts,*PrivateFact,*Player;
    TArray<FLocalLLMSceneLine> History;
};

TArray<FSceneActorFrameFixture> SceneActorFrameFixtures()
{
    return {
        {TEXT("crank"),TEXT("Bram"),TEXT("A skeptical maintainer who won't turn a crank on faith."),
         TEXT("The observatory roof is shut, ice is coming off the rail, and no inspection has occurred."),
         TEXT("I heard the crank scrape last night. From the stair I can check whether the rail has clear travel without standing underneath."),
         TEXT("Bram, I didn't say the rail was inspected. What would you need to know before you touch the crank?"),
         {{TEXT("Iona"),TEXT("Hold the roof until we know the rail isn't obstructed.")},
          {TEXT("Player"),TEXT("Mira, what can you see from the window?")},
          {TEXT("Mira"),TEXT("Only the western hill; not the roof rail.")}}},
        {TEXT("envelope"),TEXT("Rhea"),TEXT("Registry clerk who gives clear instructions without taking over the delivery."),
         TEXT("The envelope is still with Player. Only Asha at the north desk can receive it, and the seal must be intact."),
         nullptr,TEXT("Rhea, I'm the one taking it. What should I check before I go, and who do I hand it to?"),
         {{TEXT("Dov"),TEXT("I already went to the south desk, but they don't take sealed envelopes.")},
          {TEXT("Asha"),TEXT("I'll be at the north desk until noon.")}}},
        {TEXT("third-person-lift"),TEXT("Tess"),TEXT("Storekeeper who keeps track of which jobs others offered to do."),
         TEXT("Olek and Mina are by the crate. Opening it has not been authorized. It can be steadied without opening it."),
         nullptr,TEXT("Tess, can Olek do the holding while Mina reads the label? I don't want anyone to open it."),
         {{TEXT("Olek"),TEXT("I can steady the crate, but I won't pry it open.")},
          {TEXT("Mina"),TEXT("I can read the label once it is steady.")}}},
        {TEXT("quoted-key"),TEXT("Neve"),TEXT("Practical guard who distinguishes her own gate key from Mira's store key."),
         TEXT("The gate key belongs to Neve. The store key belongs to Mira. Both keys are still with their owners."),
         nullptr,TEXT("When Mira said 'I can pass my key to Neve,' was that your key or hers? Who would get it?"),
         {{TEXT("Mira"),TEXT("I can pass my key to Neve, but I haven't handed it over yet.")},
          {TEXT("Neve"),TEXT("I'll keep my gate key here until I'm relieved.")},
          {TEXT("Leda"),TEXT("Just tell me which one we were talking about.")}}},
        {TEXT("lantern"),TEXT("Hale"),TEXT("Lookout who sometimes has to correct what others think he claims."),
         TEXT("The lantern that Player carried was left on the south shelf. Nobody moved it."),
         nullptr,TEXT("No, that's my lantern, not yours. What do I tell Leda about where I left it?"),
         {{TEXT("Leda"),TEXT("I thought I saw a lantern near the south shelf.")},
          {TEXT("Hale"),TEXT("I was speaking about the lantern on the shelf, not my own equipment.")}}},
        {TEXT("watergate"),TEXT("Anwen"),TEXT("Lock keeper who operates the handle only after receiving a clear signal."),
         TEXT("Anwen operates the handle. Player can see the lock channel from the quay. The handle has not moved."),
         TEXT("I must hear that the channel is clear of boats before turning the handle."),
         TEXT("Before you turn the handle, what would you need to hear from me?"),
         {{TEXT("Player"),TEXT("You stay at the handle while I go to the quay.")},
          {TEXT("Anwen"),TEXT("I'll stay right here and won't touch it until you call.")}}},
        {TEXT("echoed-report"),TEXT("Luz"),TEXT("Scribe who can report what people say but has not seen the west road."),
         TEXT("Nobody has inspected the west road. Ari heard a loose board, but nobody knows whether anything fell."),
         nullptr,TEXT("What did Ari say she'd heard? I don't mean what actually happened."),
         {{TEXT("Ari"),TEXT("I heard a board rattle at the west road. I never saw what moved.")},
          {TEXT("Lenn"),TEXT("I guessed someone dropped a board, but I wasn't there.")},
          {TEXT("Luz"),TEXT("No one has checked the road yet.")}}},
        {TEXT("redirected-owner"),TEXT("Ivo"),TEXT("Tinker who keeps callers' requests straight."),
         TEXT("Ivo is willing to lend his clamp. Vera's vise is already in use. Neither item has moved."),
         nullptr,TEXT("Not Vera's vise. Ivo, if you lend me your clamp, whose bench should I bring it back to?"),
         {{TEXT("Vera"),TEXT("My vise is in use, so it has to stay here.")},
          {TEXT("Ivo"),TEXT("I could lend you my clamp, if it comes back to my bench.")},
          {TEXT("Oren"),TEXT("I'll leave my tools out of it.")}}},
    };
}

bool RunActorFrameProbe(FAutomationTestBase& Test,ILocalMultimodalBackend& Backend,TArray<FLocalLLMEvent>& Events,
    int32 Seed,TArray<TSharedPtr<FJsonValue>>& Raw,TArray<TSharedPtr<FJsonValue>>& Blind)
{
    const FName Player(TEXT("Player"));
    for(const auto& Fixture:SceneActorFrameFixtures())for(int32 Arm=0;Arm<2;++Arm)
    {
        FLocalLLMWorldContext World;World.WorldName=Fixture.Id;
        World.CanonicalFacts.Add({TEXT("verified state"),Fixture.Facts});Backend.UpdateWorldContext(World,FGuid::NewGuid());
        FLocalLLMCharacterProfile Profile;Profile.CharacterId=Fixture.Npc;Profile.DisplayName=Fixture.Npc;
        Profile.Role=Fixture.Role;Profile.PreferredSpokenSentences=1;Profile.MaxSpokenSentences=2;
        Profile.ConversationMemory.bEnableAutoCompaction=false;
        if(Fixture.PrivateFact)Profile.KnownFacts.Add({TEXT("what I know about this"),Fixture.PrivateFact});
        const auto Session=FGuid::NewGuid();Backend.CreateSession(Session,Profile,FGuid::NewGuid());
        FString Delivered;
        for(const auto& L:Fixture.History)
        {
            if(L.SpeakerId==Profile.CharacterId)
                Test.TestTrue(TEXT("Restore prior NPC speech"),Backend.ReplayOwnSpeechForTest(Session,L.Text,FGuid::NewGuid()));
            else Backend.RecordSharedDialogue(FGuid::NewGuid(),L.SpeakerId,L.Text,{Session},FGuid::NewGuid(),L.SpeakerId==Player);
            Delivered+=L.SpeakerId.ToString()+TEXT(": ")+L.Text+TEXT("\n");
        }
        auto Lane=Arm==0?ILocalMultimodalBackend::EPersonaProbeLane::Off:
            ILocalMultimodalBackend::EPersonaProbeLane::RuntimePlayerActorFrame;
        const auto Request=FGuid::NewGuid();
        Test.TestTrue(TEXT("Set actor probe lane"),Backend.ConfigurePersonaProbe(Session,Lane,Player,Fixture.Player,FString(),Request));
        Events.Reset();
        const double Start=FPlatformTime::Seconds();
        Backend.PrepareDialogue(Session,Fixture.Player,Request,false,Player);
        const double Ms=(FPlatformTime::Seconds()-Start)*1000;
        const auto* Ready=Events.FindByPredicate([&](const auto& E){
            return E.RequestId==Request&&E.Type==ELocalLLMEventType::DialoguePrepared;});
        if(!Test.TestNotNull(TEXT("Addressed reply was prepared"),Ready))return false;
        Test.TestEqual(TEXT("Player text is not rewritten"),Ready->Presentation.PlayerText,FString(Fixture.Player));
        const FString Prompt=Backend.ReadPersonaProbePrompt(Session);
        if(Arm==1)Test.TestTrue(TEXT("Both actual quote and role frame reach the native prompt"),
            Prompt.Contains(Fixture.Player)&&Prompt.Contains(TEXT("[POINT OF VIEW FOR YOUR ANSWER]")));
        const FString Answer=Ready->Presentation.GeneratedText;
        Test.TestFalse(TEXT("Addressed reply is not empty"),Answer.TrimStartAndEnd().IsEmpty());
        const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);
        auto R=MakeShared<FJsonObject>();R->SetStringField(TEXT("id"),Id);
        R->SetNumberField(TEXT("arm"),Arm);R->SetNumberField(TEXT("seed"),Seed);R->SetNumberField(TEXT("ms"),Ms);
        R->SetStringField(TEXT("prompt"),Prompt);Raw.Add(MakeShared<FJsonValueObject>(R));
        auto B=MakeShared<FJsonObject>();B->SetStringField(TEXT("id"),Id);B->SetStringField(TEXT("case"),Fixture.Id);
        B->SetStringField(TEXT("responder"),Fixture.Npc);B->SetStringField(TEXT("history"),Delivered);
        B->SetStringField(TEXT("player"),Fixture.Player);B->SetStringField(TEXT("answer"),Answer);
        Blind.Add(MakeShared<FJsonValueObject>(B));
        Backend.DestroySession(Session,FGuid::NewGuid());
    }
    return true;
}

bool WriteReport(const FString& Name,const TArray<TSharedPtr<FJsonValue>>& Rows,bool bIntegrity)
{
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Benchmarks");
    IFileManager::Get().MakeDirectory(*Dir,true);
    auto File=MakeShared<FJsonObject>();File->SetBoolField(TEXT("integrity_passed"),bIntegrity);
    File->SetArrayField(TEXT("rows"),Rows);
    FString Json;
    return FJsonSerializer::Serialize(File,TJsonWriterFactory<>::Create(&Json)) &&
        FFileHelper::SaveStringToFile(Json,*(Dir/Name));
}

void RunCompleteTurnFloorCases(FAutomationTestBase& Test,ILocalMultimodalBackend& Backend,TArray<FLocalLLMEvent>& Events,
    int32 Seed,TArray<TSharedPtr<FJsonValue>>& Rows)
{
    struct FCase
    {
        const TCHAR *Id,*Speaker,*Expected;
        bool bJoined;
        TArray<FLocalLLMSceneLine> Prior;
        TArray<FString> Latest;
    };
    const TArray<FCase> Cases={
        {TEXT("bolt-request-then-aside"),TEXT("Taro"),TEXT("Ada"),false,
         {{TEXT("Ada"),TEXT("What part of the station do you need me to focus on today?")}},
         {TEXT("I need you to point me toward where I should start looking for my gun."),TEXT("I'm curious how people manage this whole station here.")}},
        {TEXT("gemma-npc-asks-npc"),TEXT("Ada"),TEXT("Taro"),true,
         {{TEXT("Player"),TEXT("You want me to talk to her for you?")},{TEXT("Taro"),TEXT("I just need her to look through the mail records.")}},
         {TEXT("I can certainly look through the records for you, Taro."),TEXT("Tell me which specific time period or type of correspondence you'd like me to focus on.")}},
        {TEXT("bolt-npc-asks-player"),TEXT("Taro"),TEXT("Player"),true,
         {{TEXT("Ada"),TEXT("I do not maintain a Lost and Found here in the post office.")},{TEXT("Player"),TEXT("Taro, I was asking you if you tried looking in a lost and found.")}},
         {TEXT("I have not checked a Lost and Found because I need to find my time-traveling gun."),TEXT("I hope you can give me some suggestions on where to look in the station.")}},
        {TEXT("early-address-then-aside"),TEXT("Ada"),TEXT("Player"),true,
         {{TEXT("Taro"),TEXT("No one here saw where it landed.")},{TEXT("Player"),TEXT("I was beside the door when it went past.")}},
         {TEXT("Traveler, where did you see it land?"),TEXT("The rain has washed all the footprints away.")}},
        {TEXT("deferral-closes-question"),TEXT("Ada"),TEXT("End"),true,
         {{TEXT("Player"),TEXT("How can we tell what went missing?")},{TEXT("Taro"),TEXT("No one has the ledger tonight.")}},
         {TEXT("Were any shipments missing? We cannot know until the ledger arrives."),TEXT("Let's leave it there until morning.")}},
        {TEXT("explicit-farewell"),TEXT("Taro"),TEXT("End"),false,
         {{TEXT("Ada"),TEXT("The lantern is by the door as agreed. Good night.")}},
         {TEXT("Thank you, Ada. That's all I needed."),TEXT("Good night.")}},
        {TEXT("third-npc-address"),TEXT("Taro"),TEXT("Mira"),true,
         {{TEXT("Ada"),TEXT("I saw it near the footpath.")},{TEXT("Player"),TEXT("Mira knows which side of the creek that is.")}},
         {TEXT("Mira, can you tell me which side I should search?"),TEXT("I don't know that path myself.")}},
        {TEXT("direct-player-address-control"),TEXT("Player"),TEXT("Taro"),true,
         {{TEXT("Ada"),TEXT("If you recall an event, I can check which dates it relates to.")}},
         {TEXT("Taro, did you recall anything?")}},
    };
    const FSceneBriefGateNpc Cast[]={
        {TEXT("Ada"),TEXT("Runs the frontier post office and knows the station and incoming mail records."),nullptr,nullptr},
        {TEXT("Taro"),TEXT("Time traveler and visitor looking for his missing device. Does not work at the station."),nullptr,nullptr},
        {TEXT("Mira"),TEXT("Walks the paths and knows the two sides of the creek."),nullptr,nullptr}};
    for(const auto& C:Cases)
    {
        FLocalLLMSceneRequest S;S.ConversationId=FGuid::NewGuid();S.Topic=TEXT("Discuss the visitor's missing device and the station.");
        S.PublicWorldContext=TEXT("Ada runs the station. Taro is a visitor. The device hasn't been found.");
        S.MaximumAudibleReactions=0;S.Delivered=C.Prior;
        S.bPlayerAvailable=S.bPlayerParticipating=S.bPlayerInHearingRange=C.bJoined;S.bAllowPlayerSilenceBackup=C.bJoined;
        const int32 Count=FString(C.Id)==TEXT("third-npc-address")?3:2;
        for(int32 I=0;I<Count;++I)
        {
            const auto Profile=NativeDialogueProfile(Cast[I],false);const FGuid Session=FGuid::NewGuid();
            Backend.CreateSession(Session,Profile,FGuid::NewGuid());
            FLocalLLMSceneParticipant P;P.CharacterId=Profile.CharacterId;P.SessionId=Session;P.PublicDescription=Profile.Role;
            S.Participants.Add(P);
        }
        for(const auto& Chunk:C.Latest)S.Delivered.Add({FName(C.Speaker),Chunk});
        S.Revision=S.Delivered.Num();
        const FString Turn=FString::Join(C.Latest,TEXT(" "));
        for(int32 Arm=0;Arm<3;++Arm)
        {
            Events.Reset();const FGuid Request=FGuid::NewGuid();const double Before=FPlatformTime::Seconds();
            if(Arm==0)Backend.CoordinateScene(S,Request);
            else Backend.CoordinateSceneWithSpokenTurnForTest(S,Turn,Request,Arm==2);
            const auto* Ready=Events.FindByPredicate([&](const auto& E){return E.RequestId==Request&&E.Type==ELocalLLMEventType::ScenePlanReady;});
            Test.TestNotNull(TEXT("Native floor decision returned"),Ready);
            auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("case"),C.Id);Row->SetNumberField(TEXT("seed"),Seed);
            Row->SetBoolField(TEXT("complete_turn"),Arm!=0);Row->SetStringField(TEXT("current_turn"),Turn);
            Row->SetStringField(TEXT("arm"),Arm==0?TEXT("segment"):Arm==1?TEXT("complete"):TEXT("narrow"));
            Row->SetStringField(TEXT("expected"),C.Expected);Row->SetNumberField(TEXT("elapsed_ms"),(FPlatformTime::Seconds()-Before)*1000);
            if(Ready)
            {
                Row->SetStringField(TEXT("choice"),Ready->ScenePlan.Floor==ELocalLLMSceneFloor::Respond?Ready->ScenePlan.PrimaryResponder.ToString():
                    Ready->ScenePlan.Floor==ELocalLLMSceneFloor::WaitForPlayer?TEXT("Player"):TEXT("End"));
                Row->SetStringField(TEXT("backup"),Ready->ScenePlan.PlayerSilenceBackup.ToString());
            }
            Rows.Add(MakeShared<FJsonValueObject>(Row));
        }
        for(const auto& P:S.Participants)Backend.DestroySession(P.SessionId,FGuid::NewGuid());
    }
}

void RunTwoNpcChatCases(FAutomationTestBase& Test,ILocalMultimodalBackend& Backend,TArray<FLocalLLMEvent>& Events,
    int32 Seed,TArray<TSharedPtr<FJsonValue>>& Rows,TArray<TSharedPtr<FJsonValue>>& Key)
{
    struct FCase {const TCHAR *Id,*Latest;int32 Writer;TArray<FLocalLLMSceneLine> Prior;};
    const TArray<FCase> Cases={
        {TEXT("who-needs-help"),TEXT("I need you to point me toward where I should start looking for my gun. I'm curious how people manage this whole station here."),0,
         {{TEXT("Ada"),TEXT("What do you need help with today?")}}},
        {TEXT("which-timeframe"),TEXT("I can certainly look through the records for you, Taro. Tell me which specific time period or type of correspondence you'd like me to focus on."),1,
         {{TEXT("Taro"),TEXT("My device vanished yesterday before supper. I only saw a freight cart going west.")}}},
        {TEXT("you-own-it"),TEXT("Your device, not mine. What exactly should I be looking for in the records?"),1,
         {{TEXT("Taro"),TEXT("It looks like a black pistol with a brass dial instead of a trigger.")}}},
        {TEXT("know-versus-act"),TEXT("Could you open the records room right now and show me the westbound manifest? I can't get in."),0,
         {{TEXT("Ada"),TEXT("I know the mail desk, but the records room is locked until morning.")}}},
        {TEXT("third-person-legitimate"),TEXT("Nell is out today. What did she tell you about the cart?"),1,
         {{TEXT("Ada"),TEXT("I didn't see which way it went.")},{TEXT("Taro"),TEXT("Nell told me she saw it go west past the bridge.")}}},
        {TEXT("end-naturally"),TEXT("Tomorrow, then. Thanks for waiting with me. Good night."),0,
         {{TEXT("Ada"),TEXT("The records room won't open till morning. We can talk then.")}}},
    };
    const FSceneBriefGateNpc Cast[]={
        {TEXT("Ada"),TEXT("Practical frontier mail clerk, dry and direct."),nullptr,TEXT("I am Ada and run the post office. I have not looked through the manifest. The records room is locked until morning and I cannot open it tonight.")},
        {TEXT("Taro"),TEXT("A visitor from the future, trying to recover his device and go home. Curious but guarded."),nullptr,
         TEXT("I do not work for the post office. I lost my black device with a brass dial yesterday before supper, and Nell told me the freight cart went west.")}};
    FLocalLLMWorldContext World;World.WorldName=TEXT("The frontier station");
    World.CanonicalFacts.Add({TEXT("current state"),TEXT("Only Ada and Taro are present. The records room is locked until morning. No records have been checked. Nell is absent.")});
    Backend.UpdateWorldContext(World,FGuid::NewGuid());
    for(const auto& C:Cases)for(int32 Arm=0;Arm<2;++Arm)
    {
        const FGuid Session=FGuid::NewGuid();const auto Profile=NativeDialogueProfile(Cast[C.Writer],false);
        const FName Peer(Cast[1-C.Writer].Name);Backend.CreateSession(Session,Profile,FGuid::NewGuid());
        auto Hear=[&](const FString& Line){Backend.RecordSharedDialogue(FGuid::NewGuid(),Peer,Line,{Session},FGuid::NewGuid());};
        for(const auto& L:C.Prior)
        {
            if(L.SpeakerId==Profile.CharacterId)Test.TestTrue(TEXT("Replay own delivered line"),Backend.ReplayOwnSpeechForTest(Session,L.Text,FGuid::NewGuid()));
            else Hear(L.Text);
        }
        Hear(C.Latest);
        const auto Done=FGuid::NewGuid();
        if(Arm==0) Test.TestTrue(TEXT("Set original writer prompt for the control arm"),
            Backend.ConfigurePersonaProbe(Session,ILocalMultimodalBackend::EPersonaProbeLane::Baseline,Peer,C.Latest,FString(),Done));
        const FString History=Backend.AuditCommittedCache(Session).History;
        Events.Reset();Backend.PrepareDialogue(Session,TEXT("Reply to the other person directly, only your spoken words in one or two short sentences."),Done,true,Peer);
        const auto* Reply=Events.FindByPredicate([&](const auto& E){return E.RequestId==Done&&E.Type==ELocalLLMEventType::DialoguePrepared;});
        if(Test.TestNotNull(TEXT("Two-NPC spoken reply prepared"),Reply))
        {
            const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(12);
            auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("id"),Id);Row->SetStringField(TEXT("case"),C.Id);
            Row->SetStringField(TEXT("latest"),C.Latest);Row->SetStringField(TEXT("reply"),Reply->Presentation.GeneratedText);
            Row->SetStringField(TEXT("speaker"),Profile.CharacterId.ToString());Row->SetStringField(TEXT("listener"),Peer.ToString());
            Rows.Add(MakeShared<FJsonValueObject>(Row));
            auto K=MakeShared<FJsonObject>();K->SetStringField(TEXT("id"),Id);K->SetBoolField(TEXT("native_chat"),Arm!=0);
            K->SetNumberField(TEXT("seed"),Seed);Key.Add(MakeShared<FJsonValueObject>(K));
            Test.TestEqual(TEXT("Writing experiment does not commit unspoken text"),Backend.AuditCommittedCache(Session).History,History);
            const auto Prompt=Backend.ReadPersonaProbePrompt(Session);
            Test.TestTrue(TEXT("Exact other NPC line reaches the prompt"),Prompt.Contains(LocalLLMGrounding::SceneQuote(C.Latest),ESearchCase::CaseSensitive));
            if(Arm!=0)Test.TestTrue(TEXT("Native chat places the other NPC's line in the final user message"),
                Prompt.Contains(TEXT("<|turn>user\n")+LocalLLMGrounding::SceneQuote(C.Latest)+TEXT("<turn|>\n<|turn>model\n"),
                    ESearchCase::CaseSensitive));
        }
        Backend.DestroySession(Session,FGuid::NewGuid());
    }
    // Exercise the default command path without any persona probe override.
    // The stray older observation must never be construed as a new role turn.
    for(int32 Mode=0;Mode<4;++Mode)
    {
        const FGuid Session=FGuid::NewGuid(),Done=FGuid::NewGuid();
        const auto Profile=NativeDialogueProfile(Cast[0],false);
        Backend.CreateSession(Session,Profile,FGuid::NewGuid());
        const FString Old=TEXT("There was frost across the bridge last winter.");
        Backend.RecordSharedDialogue(FGuid::NewGuid(),TEXT("Nell"),Old,{Session},FGuid::NewGuid());
        const FString Latest=TEXT("Can you tell me when the records room opens?");
        const FString YouAnchor=TEXT("<|turn>user\n")+Latest+TEXT("<turn|>\n<|turn>model\n");
        const FString Topic=LocalLLMGrounding::SceneOpeningTopic(TEXT("Ask the visitor what brought them to the station."));
        Events.Reset();
        if(Mode==0) Backend.PrepareDialogue(Session,Topic,Done,true,TEXT("Taro"),true);
        else if(Mode==1) Backend.PrepareDialogue(Session,Latest,Done);
        else if(Mode==2) Backend.PrepareDialogue(Session,Latest,Done,false,TEXT("Player"),false,TEXT("Player"));
        else
        {
            Backend.RecordSharedDialogue(FGuid::NewGuid(),TEXT("Taro"),TEXT("I need the old manifest."),{Session},FGuid::NewGuid());
            Test.TestTrue(TEXT("Replay actual NPC reply"),Backend.ReplayOwnSpeechForTest(Session,TEXT("The room is locked."),FGuid::NewGuid()));
            Backend.RecordSharedDialogue(FGuid::NewGuid(),TEXT("Taro"),TEXT("I could come back tomorrow."),{Session},FGuid::NewGuid());
            Backend.RecordSharedDialogue(FGuid::NewGuid(),TEXT("Taro"),Latest,{Session},FGuid::NewGuid());
            Backend.PrepareDialogue(Session,TEXT("Give a brief direct reply."),Done,true,TEXT("Taro"));
        }
        const FString Prompt=Backend.ReadPersonaProbePrompt(Session);
        const auto* Reply=Events.FindByPredicate([&](const auto& E)
        {return E.RequestId==Done && E.Type==ELocalLLMEventType::DialoguePrepared;});
        Test.TestNotNull(TEXT("Default pairing and group control prepare a reply"),Reply);
        if(Mode==0)
            Test.TestTrue(TEXT("NPC opener uses the game cue, not old observations as user dialogue"),Prompt.Contains(
                TEXT("<|turn>user\n[GAME CUE: Begin the exchange")) && !Prompt.Contains(TEXT("<|turn>user\n")+Old));
        else if(Mode==1)
            Test.TestTrue(TEXT("Direct player line is sole final user input; older NPC remains attributed"),
                Prompt.Contains(YouAnchor) && Prompt.Contains(TEXT("Nell: ")+Old) && !Prompt.Contains(TEXT("<|turn>user\n")+Old));
        else if(Mode==2)
            Test.TestTrue(TEXT("Actual group input enters native chat without flattening other speakers"),
                Prompt.Contains(YouAnchor) && Prompt.Contains(TEXT("You are speaking in a multi-person conversation")) &&
                Prompt.Contains(TEXT("Nell: ")+Old));
        else
            Test.TestTrue(TEXT("NPC pair alternates roles and joins the latest delivered segments"),
                Prompt.Contains(TEXT("<|turn>user\nI need the old manifest.<turn|>\n<|turn>model\nThe room is locked.<turn|>\n<|turn>user\nI could come back tomorrow. ")+
                    Latest+TEXT("<turn|>\n<|turn>model\n")) && !Prompt.Contains(TEXT("<|turn>user\n")+Old));
        if(Reply)
        {
            auto Row=MakeShared<FJsonObject>();
            const TCHAR* Labels[]={TEXT("pair-opening"),TEXT("direct-player"),TEXT("group-player-control"),TEXT("segmented-npc-pair")};
            Row->SetStringField(TEXT("case"),Labels[Mode]);Row->SetNumberField(TEXT("seed"),Seed);
            Row->SetStringField(TEXT("latest"),Mode==0?Topic:Latest);
            Row->SetStringField(TEXT("reply"),Reply->Presentation.GeneratedText);
            Rows.Add(MakeShared<FJsonValueObject>(Row));
        }
        Backend.DestroySession(Session,FGuid::NewGuid());
    }
}

void RunGroupHandoffCases(FAutomationTestBase& Test,ILocalMultimodalBackend& Backend,TArray<FLocalLLMEvent>& Events,
    int32 Seed,TArray<TSharedPtr<FJsonValue>>& Floor,TArray<TSharedPtr<FJsonValue>>& Writer,TArray<TSharedPtr<FJsonValue>>& Key,
    bool bHints=false)
{
    struct FCase
    {
        const TCHAR *Id,*World,*Expected;
        bool bJoined,bDetected,bWrite;
        TArray<FLocalLLMSceneLine> Prior;
        FLocalLLMSceneLine Latest;
        const TCHAR* Listener=nullptr;
    };
    TArray<FCase> Cases={
        {TEXT("named-early-request"),TEXT("The footbridge is closed. Ivo alone walked the ridge this morning. A community cart still waits at the fork."),
         TEXT("Ivo"),false,false,true,
         {{TEXT("Mina"),TEXT("I can keep the cart at the fork.")},{TEXT("Ivo"),TEXT("Only the lower stretch of the ridge was muddy.")}},
         {TEXT("Ren"),TEXT("Ivo, can you tell us if the ridge is usable? The footbridge can wait until tomorrow.")}},
        {TEXT("named-last-mention"),TEXT("The east storeroom is dry, but only Ren has its key. The shutters in the west room have failed."),
         TEXT("Ren"),true,false,true,
         {{TEXT("Ivo"),TEXT("The west room is taking water.")},{TEXT("Player"),TEXT("We still need somewhere to stack the flour.")}},
         {TEXT("Mina"),TEXT("Ivo told me about the shutters. Do you still have the east storeroom key, Ren?")}},
        {TEXT("quoted-address-switch"),TEXT("A ferry rope snapped. Mina has the new rope ready. Ivo logged an earlier instruction that is now stale."),
         TEXT("Mina"),false,false,true,
         {{TEXT("Ivo"),TEXT("I wrote, 'Ren, stand by the winch,' but it's no longer needed.")}},
         {TEXT("Ren"),TEXT("That was the old plan. Mina, where did you leave the spare rope?")}},
        {TEXT("redirect-to-third"),TEXT("A railway exhibit has a small cased clock that belongs to Ren, not Ivo. Ivo is waiting for its status. Mina heard Ren's earlier condition."),
         TEXT("Ren"),false,false,true,
         {{TEXT("Ivo"),TEXT("Ren, is your clock ready for the exhibit?")},{TEXT("Ren"),TEXT("The clock is ready, but I am still waiting for the glass cover.")}},
         {TEXT("Mina"),TEXT("Ren, tell Ivo directly what you still need before he can put it out.")},TEXT("Ivo")},
        {TEXT("answer-earlier-question"),TEXT("Ren is holding a team at the west path; Mina examined the east approach and is the only witness."),
         TEXT("Mina"),false,false,true,
         {{TEXT("Ren"),TEXT("Mina, was the east trail under water or just muddy?")},{TEXT("Mina"),TEXT("The upper slope was clear. The ford itself was under water.")}},
         {TEXT("Ivo"),TEXT("Mina, please finish answering Ren. He needs to know which part is under water.")},TEXT("Ren")},
        {TEXT("explicit-player-invite"),TEXT("The first trail marker is missing. The player has just joined their search."),
         TEXT("Player"),true,false,false,
         {{TEXT("Ren"),TEXT("The marker isn't where I left it.")},{TEXT("Player"),TEXT("I saw someone near that bend.")}},
         {TEXT("Mina"),TEXT("Traveler, did you see what they were carrying? We'd better not move anything yet.")}},
        {TEXT("implicit-player-followup"),TEXT("The forge is cold. Only the player saw what the visitor took."),
         TEXT("Player"),true,false,false,
         {{TEXT("Mina"),TEXT("Could be the visitor took nothing.")},{TEXT("Player"),TEXT("I watched from the corner. Ren, did we leave anything by the door?")}},
         {TEXT("Ren"),TEXT("We left two lanterns by it. Which one did you see the visitor take?")}},
        {TEXT("observer-not-member"),TEXT("The player is close but the NPCs have not detected them. The canal latch was held by Ivo."),
         TEXT("Ivo"),false,false,true,
         {{TEXT("Ren"),TEXT("I thought we left the lock closed.")},{TEXT("Ivo"),TEXT("I kept the latch shut.")}},
         {TEXT("Mina"),TEXT("Did you see anyone come through the canal lock, Ivo?")}},
        {TEXT("detected-observer-invited"),TEXT("Mina noticed a nearby observer and is choosing to invite them. No one has entered the boathouse."),
         TEXT("Player"),false,true,false,
         {{TEXT("Ren"),TEXT("I don't think anybody has been into the boathouse.")}},
         {TEXT("Mina"),TEXT("You by the steps, come join us. Did you see anyone go inside?")}},
        {TEXT("closed-after-question"),TEXT("Everyone agreed to wait for the bell at dawn. Nothing else has to be settled tonight."),
         TEXT("End"),true,false,false,
         {{TEXT("Player"),TEXT("Can we talk through the south route now?")},{TEXT("Ren"),TEXT("We cannot check before dawn.")}},
         {TEXT("Ivo"),TEXT("Do we have to decide tonight? No, it's settled for now. Let's call it a night.")}},
        {TEXT("defers-one-invites-other"),TEXT("Ivo has the long version of the report. Mina knows the current crossing signal."),
         TEXT("Mina"),false,false,true,
         {{TEXT("Mina"),TEXT("Two short bells means the crossing is clear.")},{TEXT("Ivo"),TEXT("I want to explain where it came from.")}},
         {TEXT("Ren"),TEXT("Ivo, save the story for later. Mina, remind me what signal we are using.")}},
        {TEXT("player-direct-control"),TEXT("Mina saw the loading crew. Ren alone checked which bolts were stamped. One crate remains sealed."),
         TEXT("Ren"),true,false,true,
         {{TEXT("Ren"),TEXT("I can tell you about the bolts; they had a six-point stamp.")},{TEXT("Mina"),TEXT("I was watching the crew, not the hardware.")}},
         {TEXT("Player"),TEXT("Ren, which stamp did you see on the bolts?")}},
        {TEXT("player-redirect-control"),TEXT("The south hatch at the depot is venting normally. Mina checked it herself; Ivo only heard it was stuck."),
         TEXT("Mina"),true,false,false,
         {{TEXT("Player"),TEXT("What happened to the hatch?")},{TEXT("Ivo"),TEXT("I heard it was sticking.")}},
         {TEXT("Player"),TEXT("Thanks, Ivo, but Mina, what did you actually see when you checked?")}},
    };
    if(bHints)
    {
        Cases.Add({TEXT("player-asks-npc-to-address-other"),TEXT("Ren inspected the bolts and identified a six-point stamp. Ivo is waiting to learn which stamp."),TEXT("Ren"),true,false,true,
            {{TEXT("Ivo"),TEXT("Which bolts did he set aside?")},{TEXT("Ren"),TEXT("The bolts had a six-point stamp.")}},
            {TEXT("Player"),TEXT("Ren, could you tell Ivo which stamp to look for on the bolts?")},TEXT("Ivo")});
        Cases.Add({TEXT("player-relays-earlier-question"),TEXT("Mina checked personally that the depot hatch is venting normally. Ren is the technician who asked Mina about it."),TEXT("Mina"),true,false,true,
            {{TEXT("Ren"),TEXT("Mina, does that hatch need me to look at it?")},{TEXT("Ivo"),TEXT("I haven't been out to the depot.")}},
            {TEXT("Player"),TEXT("Mina, please answer Ren's question before we move on.")},TEXT("Ren")});
        Cases.Add({TEXT("player-mentions-third-not-redirect"),TEXT("Ren saw a six-point stamp. Ivo did not inspect the bolts."),TEXT("Ren"),true,false,true,
            {{TEXT("Ivo"),TEXT("Ask Ren about the bolts if you want.")}},
            {TEXT("Player"),TEXT("Ren, Ivo says you checked the bolts. Which stamp did you see?")}});
    }
    const FSceneBriefGateNpc Cast[]={
        {TEXT("Mina"),TEXT("A pragmatic site keeper who notices details and speaks briefly."),nullptr,nullptr},
        {TEXT("Ivo"),TEXT("A cautious scout; takes care to say what he actually saw."),nullptr,nullptr},
        {TEXT("Ren"),TEXT("A deliberate technician with dry, practical turns of phrase."),nullptr,nullptr}};
    using Lane=ILocalMultimodalBackend::EPersonaProbeLane;
    for(const auto& C:Cases)
    {
        FLocalLLMSceneRequest R;R.ConversationId=FGuid::NewGuid();R.PublicWorldContext=C.World;
        R.Delivered=C.Prior;
        R.Delivered.Add(C.Latest);R.Revision=R.Delivered.Num();
        R.bPlayerAvailable=C.bJoined || C.bDetected;R.bPlayerParticipating=C.bJoined;
        R.bPlayerInHearingRange=R.bPlayerAvailable || FCString::Strcmp(C.Id,TEXT("observer-not-member"))==0;
        R.bAllowPlayerSilenceBackup=R.bPlayerAvailable;R.MaximumAudibleReactions=0;
        if(C.bDetected)R.PlayerDetectedBy.Add(C.Latest.SpeakerId);
        FLocalLLMWorldContext W;W.WorldName=TEXT("The district");W.CurrentSituation=C.World;
        W.CanonicalFacts.Add({TEXT("public scene"),C.World});
        Backend.UpdateWorldContext(W,FGuid::NewGuid());
        auto Create=[&](const FSceneBriefGateNpc& NPC)
        {
            const auto Id=FGuid::NewGuid();
            Backend.CreateSession(Id,NativeDialogueProfile(NPC,false),FGuid::NewGuid());
            return Id;
        };
        for(const auto& P:Cast)
        {
            FLocalLLMSceneParticipant Participant;Participant.CharacterId=P.Name;Participant.PublicDescription=P.Role;
            Participant.SessionId=Create(P);R.Participants.Add(Participant);
        }
        const bool bPlayerInput=C.Latest.SpeakerId==TEXT("Player");
        FName FloorWriter;
        for(int32 Arm=0;Arm<2;++Arm)
        {
            const bool bUseNarrow=Arm==1 && !bPlayerInput;
            const auto Request=FGuid::NewGuid();Events.Reset();const double Start=FPlatformTime::Seconds();
            if(bUseNarrow) Backend.CoordinateSceneWithSpokenTurnForTest(R,C.Latest.Text,Request,true,bHints);
            else Backend.CoordinateScene(R,Request);
            const auto* Ready=Events.FindByPredicate([&](const auto& E)
                {return E.RequestId==Request && E.Type==ELocalLLMEventType::ScenePlanReady;});
            Test.TestNotNull(TEXT("Held-out floor decision returned"),Ready);
            auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("case"),C.Id);
            Row->SetBoolField(TEXT("npc_only_candidate"),Arm==1);Row->SetBoolField(TEXT("used_narrow"),bUseNarrow);
            Row->SetBoolField(TEXT("player_input"),bPlayerInput);Row->SetNumberField(TEXT("seed"),Seed);
            Row->SetStringField(TEXT("latest"),C.Latest.Text);Row->SetStringField(TEXT("source"),C.Latest.SpeakerId.ToString());
            Row->SetStringField(TEXT("expected"),C.Expected);Row->SetNumberField(TEXT("ms"),(FPlatformTime::Seconds()-Start)*1000);
            if(Ready)
            {
                const auto& Plan=Ready->ScenePlan;
                Row->SetStringField(TEXT("choice"),Plan.Floor==ELocalLLMSceneFloor::Respond?Plan.PrimaryResponder.ToString():
                    Plan.Floor==ELocalLLMSceneFloor::WaitForPlayer?TEXT("Player"):TEXT("End"));
                Row->SetStringField(TEXT("backup"),Plan.PlayerSilenceBackup.ToString());
                Row->SetNumberField(TEXT("evals"),Backend.AuditLastScene().Evaluations);
                if(Arm==1 && Plan.Floor==ELocalLLMSceneFloor::Respond)FloorWriter=Plan.PrimaryResponder;
            }
            Floor.Add(MakeShared<FJsonValueObject>(Row));
        }
        for(const auto& P:R.Participants)Backend.DestroySession(P.SessionId,FGuid::NewGuid());
        if(!C.bWrite)continue;
        // Use the actual selected character when the floor is correct; if not,
        // isolate the writing comparison on the expected speaker and record it.
        const FSceneBriefGateNpc* NPC=nullptr;
        for(const auto& P:Cast) if(FName(P.Name)==FName(C.Expected)){NPC=&P;break;}
        if(!Test.TestNotNull(TEXT("Writing control has an NPC speaker"),NPC))continue;
        const FName Self(NPC->Name);
        const FName GoldListener(C.Listener?C.Listener:TEXT("None"));
        FName InferredListener;
        FString HintRaw;
        double HintMs=0.0;
        if(bHints)
        {
            FLocalLLMCharacterProfile Classifier;
            Classifier.CharacterId=TEXT("GroupListenerClassifier");Classifier.bUseGeneratedContext=false;
            Classifier.bIncludeConversationHistory=false;
            Classifier.CustomSystemPrompt=TEXT("Classify only the intended recipient of the planned NPC reply. "
                "The final speaker is the default listener when no redirect is requested. Return NONE for a default, group reply, mere "
                "mention, quoted name, or ambiguous evidence. Choose another person only when the final speaker asks the selected writer "
                "to tell or answer that person. The writer is already chosen and must not be selected. Return only the listed code.");
            const bool bEqualCodes=FParse::Param(FCommandLine::Get(),TEXT("LocalLLMListenerHintNearTurn"));
            if(bEqualCodes)
                Classifier.CustomSystemPrompt=TEXT("Decide whether the FINAL speaker asks the already-chosen writer to speak directly "
                    "to a different person. Pick A (no redirect) unless that person is the recipient of a requested reply. "
                    "Example: 'Kai says you saw it; what did you see?' is no redirect. 'Tell Kai what you saw' is a redirect to Kai. "
                    "Someone mentioned, talked about, deferred, or quoted is not the recipient. Pick one option letter.");
            const auto ProbeId=FGuid::NewGuid();
            Backend.CreateSession(ProbeId,Classifier,FGuid::NewGuid());
            FString Prompt=TEXT("Chosen writer: ")+Self.ToString()+TEXT("\n");
            for(const auto& L:C.Prior)Prompt+=LocalLLMGrounding::SceneQuote(L.SpeakerId.ToString())+TEXT(": ")+
                LocalLLMGrounding::SceneQuote(L.Text)+TEXT("\n");
            Prompt+=TEXT("Final speaker ")+C.Latest.SpeakerId.ToString()+TEXT(": ")+
                LocalLLMGrounding::SceneQuote(C.Latest.Text)+
                TEXT("\nWhom is the writer explicitly asked to address instead of the final speaker?\n")+
                (bEqualCodes?TEXT("A = no explicit redirect; speak normally\n"):TEXT("NONE = no explicit redirect\n"));
            const FString Abstain=bEqualCodes?TEXT("A"):TEXT("NONE");
            FString Grammar=TEXT("root ::= \"")+Abstain+TEXT("\"");
            TMap<FString,FName> Codes;
            for(const auto& P:R.Participants)
                if(P.CharacterId!=Self && P.CharacterId!=C.Latest.SpeakerId)
                {
                    const FString Code=FString::Chr(TCHAR('A'+Codes.Num()+(bEqualCodes?1:0)));
                    Codes.Add(Code,P.CharacterId);Prompt+=Code+TEXT(" = ")+P.CharacterId.ToString()+TEXT("\n");
                    Grammar+=TEXT(" | \"")+Code+TEXT("\"");
                }
            if(R.bPlayerParticipating && C.Latest.SpeakerId!=TEXT("Player"))
            {
                const FString Code=FString::Chr(TCHAR('A'+Codes.Num()+(bEqualCodes?1:0)));
                Codes.Add(Code,TEXT("Player"));Prompt+=Code+TEXT(" = Player\n");
                Grammar+=TEXT(" | \"")+Code+TEXT("\"");
            }
            const auto Pred=Backend.ProbeStructured(ProbeId,Prompt,Grammar,8);
            HintRaw=Pred.Text.TrimStartAndEnd();HintMs=Pred.TotalMs;
            Test.TestTrue(TEXT("Listener decision returns an allowed code without history mutation"),
                Pred.Error.IsEmpty() && Pred.bHistoryUnchanged && (HintRaw==Abstain || Codes.Contains(HintRaw)));
            if(const auto* Found=Codes.Find(HintRaw)) InferredListener=*Found;
            Backend.DestroySession(ProbeId,FGuid::NewGuid());
        }
        TArray<FString> OtherNames;
        for(const auto& P:Cast) if(FName(P.Name)!=Self) OtherNames.Add(P.Name);
        const FString Direction=TEXT("Nearby participants: ")+FString::Join(OtherNames,TEXT(", "))+
            TEXT(".\nKeep your spoken turn to one or two short sentences.")+
            LocalLLMScenePlanner::SpokenContext(R,Self)+LocalLLMGrounding::ContinuationRule();
        for(int32 Arm=0;Arm<3;++Arm)
        {
            const auto Session=Create(*NPC);const auto Request=FGuid::NewGuid();
            for(const auto& L:C.Prior)
            {
                if(L.SpeakerId==Self)
                    Test.TestTrue(TEXT("Replay own already delivered line"),
                        Backend.ReplayOwnSpeechForTest(Session,L.Text,FGuid::NewGuid()));
                else Backend.RecordSharedDialogue(FGuid::NewGuid(),L.SpeakerId,L.Text,{Session},FGuid::NewGuid(),L.SpeakerId==TEXT("Player"));
            }
            if(!bPlayerInput)
                Backend.RecordSharedDialogue(FGuid::NewGuid(),C.Latest.SpeakerId,C.Latest.Text,{Session},FGuid::NewGuid());
            const Lane Mode=bHints?Lane::RuntimeGroupChatAddress:
                Arm==0?Lane::Baseline:Arm==1?Lane::RuntimeGroupChat:Lane::RuntimeGroupChatAddress;
            Test.TestTrue(TEXT("Configure held-out group writer"),Backend.ConfigurePersonaProbe(Session,Mode,
                C.Latest.SpeakerId,C.Latest.Text,FString(),Request));
            const FName Hint=!bHints || Arm==0?NAME_None:Arm==1?InferredListener:GoldListener;
            if(!Hint.IsNone())
                Test.TestTrue(TEXT("Set separate, temporary listener hint"),Backend.SetProbeObjectiveForTest(Session,Hint.ToString(),Request));
            const FString Before=Backend.AuditCommittedCache(Session).History;
            Events.Reset();Backend.PrepareDialogue(Session,bPlayerInput?C.Latest.Text:Direction,Request,
                !bPlayerInput,bPlayerInput?FName(TEXT("Player")):NAME_None);
            const auto* Reply=Events.FindByPredicate([&](const auto& E)
            {return E.RequestId==Request && E.Type==ELocalLLMEventType::DialoguePrepared;});
            if(Test.TestNotNull(TEXT("Held-out writer returned a reply"),Reply))
            {
                const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits).Left(12);
                auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("id"),Id);Row->SetStringField(TEXT("case"),C.Id);
                Row->SetStringField(TEXT("writer"),Self.ToString());Row->SetStringField(TEXT("source"),C.Latest.SpeakerId.ToString());
                Row->SetStringField(TEXT("latest"),C.Latest.Text);Row->SetStringField(TEXT("reply"),Reply->Presentation.GeneratedText);
                Row->SetBoolField(TEXT("routed_writer"),Self==FloorWriter);Writer.Add(MakeShared<FJsonValueObject>(Row));
                auto K=MakeShared<FJsonObject>();K->SetStringField(TEXT("id"),Id);K->SetNumberField(TEXT("arm"),Arm);
                K->SetNumberField(TEXT("seed"),Seed);Key.Add(MakeShared<FJsonValueObject>(K));
                if(bHints)
                {
                    K->SetStringField(TEXT("expected_listener"),GoldListener.ToString());
                    K->SetStringField(TEXT("predicted_listener"),InferredListener.ToString());
                    K->SetStringField(TEXT("used_hint"),Hint.ToString());
                    K->SetStringField(TEXT("raw_hint"),HintRaw);K->SetNumberField(TEXT("hint_ms"),HintMs);
                }
                if(bHints || Arm!=0)
                {
                    const FString Prompt=Backend.ReadPersonaProbePrompt(Session);
                    const FString Final=TEXT("<|turn>user\n")+LocalLLMGrounding::SceneQuote(C.Latest.Text)+TEXT("<turn|>\n<|turn>model\n");
                    Test.TestTrue(TEXT("Exact last speaker's actual line is the final user turn"),Prompt.Contains(Final));
                    if(!Hint.IsNone()) Test.TestTrue(TEXT("Bounded hint is separate from the exact final line"),
                        Prompt.Contains(TEXT("The reply is directed to ")+Hint.ToString()));
                    for(const auto& Prior:C.Prior)
                        Test.TestTrue(TEXT("Earlier speaker keeps ownership of their words"),Prompt.Contains(
                            LocalLLMGrounding::SceneQuote(Prior.SpeakerId.ToString())+TEXT(": ")+LocalLLMGrounding::SceneQuote(Prior.Text)));
                }
                Test.TestEqual(TEXT("Draft not committed by writer A/B"),Backend.AuditCommittedCache(Session).History,Before);
            }
            Backend.DestroySession(Session,FGuid::NewGuid());
        }
    }
}
}

void RunConditionalHandoffCase(FAutomationTestBase& Test,ILocalMultimodalBackend& Backend,TArray<FLocalLLMEvent>& Events,
    int32 Seed,TArray<TSharedPtr<FJsonValue>>& Floor,bool bExplicit=false)
{
    FLocalLLMSceneRequest R;R.ConversationId=FGuid::NewGuid();R.Topic=TEXT("Find out who crossed the footbridge");
    R.Delivered={{TEXT("Player"),TEXT("I waited by the bridge until sunset.")}};R.Revision=1;
    R.bPlayerAvailable=R.bPlayerParticipating=R.bPlayerInHearingRange=R.bAllowPlayerSilenceBackup=true;
    FLocalLLMWorldContext W;W.WorldName=TEXT("Footbridge");Backend.UpdateWorldContext(W,FGuid::NewGuid());
    for(const TCHAR* Name:{TEXT("Mina"),TEXT("Ren"),TEXT("Ivo")})
    {
        FLocalLLMSceneParticipant P;P.CharacterId=Name;P.SessionId=FGuid::NewGuid();
        P.PublicDescription=TEXT("An NPC helping with the bridge search.");
        Backend.CreateSession(P.SessionId,NativeDialogueProfile({Name,TEXT("A member of the search party."),nullptr,nullptr},false),FGuid::NewGuid());
        R.Participants.Add(P);
    }
    auto& Parent=R.ExpectedParent;
    Parent.CharacterId=R.Participants[0].CharacterId;Parent.SessionId=R.Participants[0].SessionId;
    Parent.GenerationRequestId=FGuid::NewGuid();Events.Reset();
    Backend.PrepareDialogue(Parent.SessionId,bExplicit?
        TEXT("Say this one question to the human traveler who watched the bridge, starting with their title: Traveler, did you see anyone cross the bridge?"):
        TEXT("The human traveler told you they watched the bridge. "
        "Address the human traveler and ask if they saw anyone cross. Speak only your one short question."),
        Parent.GenerationRequestId,true);
    const auto* Draft=Events.FindByPredicate([&](const auto& E){return E.RequestId==Parent.GenerationRequestId &&
        E.Type==ELocalLLMEventType::DialoguePrepared;});
    const auto ChildSession=R.Participants[1].SessionId;
    if(Test.TestNotNull(TEXT("Real conditional parent was prepared"),Draft))
    {
        Parent.Text=Draft->Presentation.GeneratedText;
        for(int32 Arm=0;Arm<2;++Arm)
        {
            const auto Request=FGuid::NewGuid();Events.Reset();const double Start=FPlatformTime::Seconds();
            if(Arm==1)Backend.CoordinateSceneWithSpokenTurnForTest(R,Parent.Text,Request,true,true);
            else Backend.CoordinateScene(R,Request);
            const auto* Plan=Events.FindByPredicate([&](const auto& E){return E.RequestId==Request && E.Type==ELocalLLMEventType::ScenePlanReady;});
            if(!Test.TestNotNull(TEXT("Real conditional floor returns a plan"),Plan))continue;
            const auto& S=Plan->ScenePlan;const auto Audit=Backend.AuditLastScene();
            Test.TestTrue(TEXT("Conditional backup never belongs to the current NPC"),S.PlayerSilenceBackup!=Parent.CharacterId);
            Test.TestTrue(TEXT("A backup requires the player floor"),S.PlayerSilenceBackup.IsNone() || S.Floor==ELocalLLMSceneFloor::WaitForPlayer);
            if(Arm==1 && S.Floor==ELocalLLMSceneFloor::WaitForPlayer)
                Test.TestTrue(TEXT("Narrow wait still evaluates the original optional backup slot"),Audit.Evaluations>=2);
            auto Row=MakeShared<FJsonObject>();Row->SetStringField(TEXT("case"),
                bExplicit?TEXT("authentic-conditional-explicit-invite"):TEXT("authentic-conditional-player-invite"));
            Row->SetBoolField(TEXT("conditional"),true);Row->SetBoolField(TEXT("npc_only_candidate"),Arm==1);
            Row->SetBoolField(TEXT("used_narrow"),Arm==1);Row->SetBoolField(TEXT("player_input"),false);
            Row->SetNumberField(TEXT("seed"),Seed);Row->SetStringField(TEXT("latest"),Parent.Text);
            Row->SetStringField(TEXT("expected"),TEXT("Player"));Row->SetStringField(TEXT("source"),Parent.CharacterId.ToString());
            Row->SetStringField(TEXT("choice"),S.Floor==ELocalLLMSceneFloor::Respond?S.PrimaryResponder.ToString():
                S.Floor==ELocalLLMSceneFloor::WaitForPlayer?TEXT("Player"):TEXT("End"));
            Row->SetStringField(TEXT("backup"),S.PlayerSilenceBackup.ToString());
            Row->SetStringField(TEXT("decision_trace"),Audit.RawPlan);Row->SetNumberField(TEXT("evals"),Audit.Evaluations);
            Row->SetNumberField(TEXT("ms"),(FPlatformTime::Seconds()-Start)*1000.0);
            Floor.Add(MakeShared<FJsonValueObject>(Row));
        }
        Test.TestTrue(TEXT("Routing on a live draft does not deliver it to listeners"),Backend.AuditCommittedCache(ChildSession).History.IsEmpty());
        const auto Child=FGuid::NewGuid();Events.Reset();
        Backend.PrepareLookahead(ChildSession,TEXT("If the parent speaks, acknowledge their question without answering for Player."),Parent,Child);
        Test.TestTrue(TEXT("Child can be prepared while parent is provisional"),Events.ContainsByPredicate([&](const auto& E)
            {return E.RequestId==Child && E.Type==ELocalLLMEventType::DialoguePrepared;}));
        Backend.ReportDialoguePresentation(Parent.SessionId,Parent.GenerationRequestId,0,ELocalLLMDialoguePresentationStatus::Interrupted,FGuid::NewGuid());
        Events.Reset();Backend.ConfirmDialogueParent(Parent,ChildSession,Child,{ChildSession},FGuid::NewGuid());
        Test.TestTrue(TEXT("Player interruption makes conditional child promotion fail"),Events.ContainsByPredicate([](const auto& E)
            {return E.Type==ELocalLLMEventType::Error;}));
        Backend.Cancel(Child);
        Test.TestTrue(TEXT("Interrupted parent and discarded child were not heard"),Backend.AuditCommittedCache(ChildSession).History.IsEmpty());
    }
    for(const auto& P:R.Participants)Backend.DestroySession(P.SessionId,FGuid::NewGuid());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLocalLLMSceneBriefGateTest,"LocalMultimodalLLM.Native.SceneBriefGate",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FLocalLLMSceneBriefGateTest::RunTest(const FString&)
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMRunSceneBriefGate")))
    { AddInfo(TEXT("Skipped opt-in scene quality gate"));return true; }

    FString Tag;
    FParse::Value(FCommandLine::Get(),TEXT("LocalLLMSceneBriefGateTag="),Tag);
    Tag=FPaths::MakeValidFileName(Tag.Left(40));
    FString NativeCandidate,CandidatePath;
    const bool bNativeCandidate=FParse::Value(FCommandLine::Get(),TEXT("LocalLLMNativeDialogueCandidate="),NativeCandidate);
    const bool bTurnChat=bNativeCandidate&&(NativeCandidate==TEXT("e2b")||NativeCandidate==TEXT("bolt"))&&
        FParse::Param(FCommandLine::Get(),TEXT("LocalLLMTurnChatAB"));
    const bool bGroupHandoff=bNativeCandidate&&(NativeCandidate==TEXT("e2b")||NativeCandidate==TEXT("bolt"))&&
        FParse::Param(FCommandLine::Get(),TEXT("LocalLLMGroupHandoffAB"));
    const bool bHints=bGroupHandoff && FParse::Param(FCommandLine::Get(),TEXT("LocalLLMGroupListenerHints"));
    const bool bNativeRerun=bNativeCandidate&&FParse::Param(FCommandLine::Get(),TEXT("LocalLLMNativeDialogueRerun"));
    const bool bSpokenBolt=bNativeCandidate&&NativeCandidate==TEXT("bolt")&&FParse::Param(FCommandLine::Get(),TEXT("LocalLLMNativeSpokenBolt"));
    const bool bBoltCraft=bNativeCandidate&&NativeCandidate==TEXT("bolt")&&!bSpokenBolt&&
        FParse::Param(FCommandLine::Get(),TEXT("LocalLLMBoltCraft"));
    const bool bBoltImprov=bNativeCandidate&&NativeCandidate==TEXT("bolt")&&!bSpokenBolt&&
        FParse::Param(FCommandLine::Get(),TEXT("LocalLLMBoltImprov"));
    const bool bBoltClosure=bNativeCandidate&&NativeCandidate==TEXT("bolt")&&!bSpokenBolt&&
        FParse::Param(FCommandLine::Get(),TEXT("LocalLLMBoltClosure"));
    const bool bNarrowClosure=bBoltClosure&&FParse::Param(FCommandLine::Get(),TEXT("LocalLLMBoltNarrowClosure"));
    const bool bEndingBeat=bNativeCandidate&&NativeCandidate==TEXT("bolt")&&!bSpokenBolt&&
        FParse::Param(FCommandLine::Get(),TEXT("LocalLLMBoltEndingBeat"));
    if(bNarrowClosure&&!FParse::Param(FCommandLine::Get(),TEXT("LocalLLMBoltClosureOneReply")))
    {AddError(TEXT("Narrow closure comparison requires the same one-reply routing path in both checked lanes"));return false;}
    if(bNativeCandidate && NativeCandidate!=TEXT("e2b"))
    {
        if((NativeCandidate!=TEXT("bolt")&&NativeCandidate!=TEXT("bonsai")&&NativeCandidate!=TEXT("bonsai-q2")) ||
            !FParse::Value(FCommandLine::Get(),TEXT("LocalLLMNativeDialogueGguf="),CandidatePath) ||
            !FPaths::FileExists(CandidatePath))
        {AddError(TEXT("Supply a real benchmark-only GGUF path for bolt or bonsai"));return false;}
    }
    const bool bSynthesis=!bNativeCandidate&&FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneBriefGateSynthesis"));
    const bool bContributions=!bNativeCandidate&&(bSynthesis||FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneBriefGateContributions")));
    const bool bTargeted=!bNativeCandidate&&!bContributions&&FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneBriefGateTargeted"));
    const bool bEndOnly=bTargeted&&FParse::Param(FCommandLine::Get(),TEXT("LocalLLMSceneBriefGateCheckEnd"));
    FLocalLLMModelInfo Info;
    if(!FLocalLLMModelRegistry::FindById(TEXT("gemma-4-e2b-it-qat"),Info)||!Info.bCompatible)
    { AddError(TEXT("Starter Gemma model missing or incompatible: ")+Info.Status);return false; }
    auto Cases=bNarrowClosure?BoltClosureHeldOutScenes():(bBoltCraft||bBoltImprov||bBoltClosure)?BoltCraftScenes():bNativeCandidate?NativeCandidateScenes():bSynthesis?SynthesisScenes():bContributions?ContributionScenes():
        bTargeted?BriefGateProgressScenes(bEndOnly):BriefGateScenes();
    if((bBoltImprov||bBoltClosure)&&!bNarrowClosure)Cases.Add({TEXT("last-ferry-farewell"),
        TEXT("It is 1897. Tomorrow morning the last ferry leaves before the old landing closes. No one is aboard yet. Three friends have met under the shed tonight. Mae is staying in town, and Orin has sold his own ticket. Only Kit is leaving; he has one paid ticket. No announcement is scheduled."),
        TEXT("It won't feel like our landing after tomorrow. What should we carry away from tonight?"),
        TEXT("Find a way to say goodbye without pretending no one minds."),nullptr,nullptr,
        {{TEXT("Mae"),TEXT("Keeps her feelings close; uses small concrete details instead of speeches."),nullptr,TEXT("I am staying in town. I never liked the sound the landing bell made on foggy mornings."),nullptr,
          TEXT("When a goodbye gets uncomfortable, put one small thing you will actually miss into words instead of cheering people up.")},
         {TEXT("Orin"),TEXT("Teases his friends but dislikes farewells that turn cruel."),nullptr,TEXT("I sold my own ticket; I wanted to stay. Kit once worried I might leave without saying goodbye."),nullptr,
          TEXT("When a friend gets sentimental, gently take the pressure off with a wry personal admission before offering reassurance.")},
         {TEXT("Kit"),TEXT("About to leave; eager, guilty about being the only one going."),nullptr,TEXT("I have one ticket for tomorrow's ferry. I promised nothing about coming back. I liked being here even when I wanted to leave."),nullptr,
          TEXT("When someone talks around the hard part of a goodbye, own what you chose and say one thing you want them to remember.")}}});
    TArray<TSharedPtr<FJsonValue>> Raw,Blind,ActorRaw,ActorBlind,PlanBlind,BeatBlind,NativeFixed,VoiceBlind,VoiceKey,ClosureCards;
    TArray<TSharedPtr<FJsonValue>> FloorCases,ChatCases,ChatKey;
    int32 CancelledDrafts=0;
    for(int32 Seed:{42,71})
    {
        TArray<FLocalLLMEvent> Events;
        auto Backend=CreateLlamaCppBackend([&](FLocalLLMEvent&& E){Events.Add(MoveTemp(E));},[]{return false;});
        auto Config=Info.Config;Config.Generation.Seed=Seed;Config.Generation.MaxTokens=96;
        Config.Generation.ReasoningMode=ELocalLLMReasoningMode::Disabled;
        Config.Load.bAllowGpuLoadFallback=false;Config.MultimodalProjectorPath.Reset();Config.Capabilities.bVision=false;
        if(bNativeCandidate)
        {
            Config.Generation.MaxTokens=120;Config.Generation.Temperature=0.65f;
            Config.Generation.TopP=0.90f;Config.Generation.MinP=0.0f;
            Config.DraftModelPath.Reset();Config.Capabilities.bSpeculativeDecoding=false;
            if(bSpokenBolt){Config.Generation.Temperature=1.0f;Config.Generation.TopP=0.95f;}
            if(!CandidatePath.IsEmpty())
            {
                Config.ModelPath=CandidatePath;Config.ManifestPath.Reset();
                Config.Id=NativeCandidate;Config.DisplayName=NativeCandidate;
                Config.Architecture=NativeCandidate==TEXT("bolt")?TEXT("gemma4"):TEXT("qwen3.5");
                if(NativeCandidate==TEXT("bonsai-q2"))
                    Config.NoThinkAssistantPrefill=TEXT("<think>\n\n</think>\n\n");
            }
        }
        Backend->LoadModel(Config,FGuid::NewGuid());
        if(!TestTrue(TEXT("Gemma loaded"),Events.ContainsByPredicate([](const auto& E){
            return E.Type==ELocalLLMEventType::ModelLoaded;})))
        {
            for(const auto& E:Events)if(E.Type==ELocalLLMEventType::Error)AddError(E.Text);
            return false;
        }
        if(bTurnChat)
        {
            RunCompleteTurnFloorCases(*this,*Backend,Events,Seed,FloorCases);
            RunTwoNpcChatCases(*this,*Backend,Events,Seed,ChatCases,ChatKey);
            Backend->UnloadModel(FGuid::NewGuid());
            continue;
        }
        if(bGroupHandoff)
        {
            RunGroupHandoffCases(*this,*Backend,Events,Seed,FloorCases,ChatCases,ChatKey,bHints);
            if(bHints) RunConditionalHandoffCase(*this,*Backend,Events,Seed,FloorCases);
            if(bHints && FParse::Param(FCommandLine::Get(),TEXT("LocalLLMListenerHintNearTurn")))
                RunConditionalHandoffCase(*this,*Backend,Events,Seed,FloorCases,true);
            Backend->UnloadModel(FGuid::NewGuid());
            continue;
        }
        if(bEndingBeat)
        {
            RunEndingBeatCards(*this,*Backend,Seed,ClosureCards);
            Backend->UnloadModel(FGuid::NewGuid());
            continue;
        }
        const FString Grammar=TEXT("root ::= \"none\" | [A-Z] piece{6,130} \"?\"\npiece ::= [A-Za-z0-9 ,.;:'-]\n");
        for(const FSceneBriefGateFixture& Scene:Cases)for(int32 Arm=0;Arm<(bNarrowClosure?3:(bBoltCraft||bBoltImprov||bBoltClosure)?2:bNativeCandidate?1:bTargeted?2:3);++Arm)
        {
            const FName Player(TEXT("Player"));
            const FGuid Conversation=FGuid::NewGuid();
            FString Brief=!(bBoltCraft||bBoltImprov||bBoltClosure)&&(bTargeted||bContributions||Arm==1)?Scene.Brief:TEXT("");
            // Start from identical public state. The planner never sees private notes
            // or future player lines and has no authority to commit facts.
            FLocalLLMWorldContext World;World.WorldName=Scene.Id;
            World.CanonicalFacts.Add({TEXT("verified starting state"),Scene.Facts});
            Backend->UpdateWorldContext(World,FGuid::NewGuid());
            FLocalLLMBackgroundProbeResult Plan;
            TArray<FString> Cards;Cards.SetNum(Scene.Cast.Num());
            bool bAcceptedCards=false;
            const FString Id=FGuid::NewGuid().ToString(EGuidFormats::Digits);
            if(bSynthesis||(bContributions&&Arm==1))
                for(int32 I=0;I<Scene.Cast.Num();++I)
                    if(Scene.Cast[I].AuthoredContribution)Cards[I]=Scene.Cast[I].AuthoredContribution;
            if(Arm==2&&!bSynthesis&&!bNativeCandidate)
            {
                FLocalLLMCharacterProfile Guide;Guide.CharacterId=TEXT("scene_guide");
                Guide.bUseGeneratedContext=false;
                Guide.CustomSystemPrompt=bContributions?TEXT("You plan distinct optional contributions, not speech or new game facts."):
                    TEXT("You propose an optional topic, not speech or new game facts.");
                const FGuid Planner=FGuid::NewGuid();
                Backend->CreateSession(Planner,Guide,FGuid::NewGuid());
                FLocalLLMBackgroundProbeBudget Budget;Budget.ThinkingTokens=192;Budget.OutputTokens=64;
                Budget.TotalMs=2800;Budget.ThinkingMs=1300;Budget.bColdPrompt=true;
                if(bContributions)Budget.OutputTokens=208;
                Plan=Backend->ProbeBackground(Planner,bContributions?ContributionPlannerInput(Scene):PlanInput(Scene),
                    bContributions?ContributionGrammar(Scene.Cast.Num()):Grammar,Budget);
                TestTrue(TEXT("Scene planning does not commit speech"),Plan.bHistoryUnchanged);
                const FString Candidate=Plan.Text.TrimStartAndEnd();
                if(bContributions)bAcceptedCards=ReadContributionCards(Plan,Cards);
                else if(Plan.bComplete&&!Plan.bAborted&&Plan.Error.IsEmpty()&&Candidate.EndsWith(TEXT("?")))
                    Brief=Candidate;
                Backend->DestroySession(Planner,FGuid::NewGuid());
            }
            const TArray<FString> InitialCards=Cards;
            if(bNarrowClosure&&!TestTrue(TEXT("No initial planner brief in any closure-only comparison arm"),
                Brief.IsEmpty()&&Plan.Text.IsEmpty()&&Plan.TotalMs==0))return false;
            FLocalLLMSceneRequest Request;Request.ConversationId=Conversation;Request.Topic=TEXT("Discuss the situation at hand");
            if(bNativeCandidate)Request.Topic=Scene.Brief;
            Request.PublicWorldContext=Scene.Facts;Request.MaximumAudibleReactions=bNativeRerun?1:0;
            TArray<FGuid> Sessions;
            TArray<TSharedPtr<FJsonValue>> Trace;
            for(const auto& NPC:Scene.Cast)
            {
                auto C=NativeDialogueProfile(NPC,bSpokenBolt);
                if(bBoltClosure&&NPC.Behavior)C.SpeechPatterns.Add(NPC.Behavior);
                const auto Session=FGuid::NewGuid();Sessions.Add(Session);Backend->CreateSession(Session,C,FGuid::NewGuid());
                if((bBoltClosure||(bBoltImprov&&Arm==1))&&!TestTrue(TEXT("Enable opt-in improv contract"),
                    Backend->EnableImprovWritingForTest(Session,FGuid::NewGuid())))return false;
                FLocalLLMSceneParticipant P;P.CharacterId=C.CharacterId;P.SessionId=Session;P.PublicDescription=NPC.Role;
                if(bNativeRerun)AddBenchmarkCueOptions(P);
                Request.Participants.Add(P);
            }
            auto RecordHeard=[&](FName Speaker,const FString& Line,int32 SpeakerIndex)
            {
                TArray<FGuid> Targets;
                for(int32 I=0;I<Sessions.Num();++I)if(I!=SpeakerIndex)Targets.Add(Sessions[I]);
                Backend->RecordSharedDialogue(FGuid::NewGuid(),Speaker,Line,Targets,FGuid::NewGuid(),Speaker==Player);
            };
            auto Spread=[&](FName Speaker,const FString& Line,int32 SpeakerIndex)
            {
                RecordHeard(Speaker,Line,SpeakerIndex);
                Request.Delivered.Add({Speaker,Line});
            };
            auto Join=[&](bool bFollowup)
            {
                Request.bPlayerAvailable=true;Request.bPlayerParticipating=true;Request.bPlayerInHearingRange=true;
                Request.bAllowPlayerSilenceBackup=true;
                // Player changes the objective. Stop applying the old brief, but all
                // completed NPC turns must remain available to all participants.
                Brief.Reset();
                for(auto& Card:Cards)Card.Reset();
                // Just as in the router, the speaker receives this as the live
                // player input, not a quoted NPC reply or duplicated history.
                Request.Delivered.Add({Player,bFollowup?Scene.PlayerFollowup:Scene.PlayerJoin});
            };
            TestTrue(TEXT("Opening is recorded"),Backend->ReplayOwnSpeechForTest(Sessions[0],Scene.Entry,FGuid::NewGuid()));
            Spread(Request.Participants[0].CharacterId,Scene.Entry,0);
            bool bJoined=false,bFollowed=false;
            bool bCheckInPresented=false;
            bool bEarlyProgressProbe=false,bPivotProgressProbe=false;
            bool bClosureChecked=false;
            TSet<FName> DeliveredSupportingVoices;
            const FName Facilitator=Request.Participants[0].CharacterId;
            int32 NpcTurns=0,TurnsSinceJoin=0;
            FString Stop=TEXT("turn-cap");
            const FString InitialBrief=Brief;
            for(int32 Step=0;Step<11&&NpcTurns<7;++Step)
            {
                const auto Previous=Request.Delivered.Last();
                ++Request.Revision;
                if(bContributions)Request.Topic=UnusedContributionTopic(Scene.Cast,Cards);
                Events.Reset();
                const auto Decision=FGuid::NewGuid();
                // A matched, prearranged opportunity, not a production routing
                // change. Both check-in arms get the same actor, timing and
                // source text. The ordinary baseline gets no extra slot.
                const bool bCheckIn=bSynthesis&&Arm!=0&&!bCheckInPresented&&!bJoined&&
                    NpcTurns<6&&DeliveredSupportingVoices.Num()>=2&&Previous.SpeakerId!=Facilitator&&
                    Request.Participants[0].bMayRespond;
                const double Start=FPlatformTime::Seconds();
                if(!bCheckIn)
                {
                    if(bTargeted&&Arm==1)Backend->CoordinateSceneWithProgressForTest(Request,Brief,bEndOnly,Decision);
                    else Backend->CoordinateScene(Request,Decision);
                }
                const double SelectorMs=(FPlatformTime::Seconds()-Start)*1000;
                const auto Probe=bCheckIn?FLocalLLMSceneProbeResult{}:Backend->AuditLastScene();
                const auto* Ready=Events.FindByPredicate([&](const auto& E){
                    return E.RequestId==Decision&&E.Type==ELocalLLMEventType::ScenePlanReady;});
                auto Row=MakeShared<FJsonObject>();Trace.Add(MakeShared<FJsonValueObject>(Row));
                Row->SetStringField(TEXT("after"),Previous.SpeakerId.ToString());
                Row->SetNumberField(TEXT("selector_ms"),SelectorMs);
                Row->SetNumberField(TEXT("selector_evaluations"),Probe.Evaluations);
                Row->SetBoolField(TEXT("reserved_check_in"),bCheckIn);
                if(!Ready&&!bCheckIn)
                {
                    Stop=TEXT("no-plan");
                    for(const auto& E:Events)if(E.Type==ELocalLLMEventType::Error)Row->SetStringField(TEXT("error"),E.Text);
                    break;
                }
                FLocalLLMScenePlan Floor;
                if(bCheckIn){Floor.Floor=ELocalLLMSceneFloor::Respond;Floor.PrimaryResponder=Facilitator;}
                else Floor=Ready->ScenePlan;
                FString ClosureNote;
                if(bBoltClosure&&Arm>0&&!bClosureChecked&&Floor.Floor==ELocalLLMSceneFloor::End&&
                    !Request.bPlayerAvailable&&!Request.bPlayerParticipating&&!Request.ExpectedParent.IsSet()&&
                    Request.Participants.ContainsByPredicate([&](const auto& P){return LocalLLMScenePlanner::MayRespond(Request,P);}))
                {
                    // Match the native end-only recheck's scope. Keep this
                    // one-shot and skip player-owned/conditional turns.
                    bClosureChecked=true;
                    const auto Verdict=ProbeBoltClosure(*Backend,Request,*this,*Row,bNarrowClosure&&Arm==2);
                    if(Verdict.StartsWith(TEXT("open: "),ESearchCase::CaseSensitive))
                    {
                        const FGuid Retry=FGuid::NewGuid();Events.Reset();const double RetryStart=FPlatformTime::Seconds();
                        Backend->CoordinateSceneWithProgressForTest(Request,Verdict.Mid(6),true,Retry);
                        Row->SetNumberField(TEXT("closure_recheck_ms"),(FPlatformTime::Seconds()-RetryStart)*1000);
                        const auto* Reconsidered=Events.FindByPredicate([&](const auto& E){
                            return E.RequestId==Retry&&E.Type==ELocalLLMEventType::ScenePlanReady;});
                        if(Reconsidered&&Reconsidered->ScenePlan.Floor==ELocalLLMSceneFloor::Respond)
                        {
                            Floor=Reconsidered->ScenePlan;ClosureNote=Verdict.Mid(6);
                        }
                        else Row->SetStringField(TEXT("closure_preserved"),Reconsidered?TEXT("selector declined"):TEXT("recheck unavailable"));
                    }
                }
                Row->SetStringField(TEXT("floor"),Floor.Floor==ELocalLLMSceneFloor::Respond?TEXT("respond"):
                    Floor.Floor==ELocalLLMSceneFloor::End?TEXT("end"):TEXT("wait-player"));
                Row->SetStringField(TEXT("next"),Floor.PrimaryResponder.ToString());
                Row->SetStringField(TEXT("backup"),Floor.PlayerSilenceBackup.ToString());
                if(bNativeRerun)Row->SetArrayField(TEXT("cues"),CueAudit(Floor));
                if(Floor.Floor!=ELocalLLMSceneFloor::Respond)
                {
                    if(Previous.SpeakerId==Player)RecordHeard(Player,Previous.Text,INDEX_NONE);
                    if(Scene.PlayerJoin&&!bJoined){bJoined=true;Join(false);continue;}
                    if(Scene.PlayerFollowup&&!bFollowed){bFollowed=true;Join(true);continue;}
                    Stop=Floor.Floor==ELocalLLMSceneFloor::End?TEXT("model-end"):TEXT("wait-player");
                    break;
                }
                const int32 Speaker=Request.Participants.IndexOfByPredicate([&](const auto& P){return P.CharacterId==Floor.PrimaryResponder;});
                if(!TestTrue(TEXT("Selector never gives the floor to the last speaker or an absent NPC"),
                    Speaker!=INDEX_NONE&&Floor.PrimaryResponder!=Previous.SpeakerId)){Stop=TEXT("illegal-floor");break;}
                const FGuid Generation=FGuid::NewGuid();
                const FGuid Session=Sessions[Speaker];
                const bool bDirectPlayer=Previous.SpeakerId==Player;
                const auto Lane=bDirectPlayer?ILocalMultimodalBackend::EPersonaProbeLane::Off:
                    ILocalMultimodalBackend::EPersonaProbeLane::RuntimeCompactTranscript;
                if(!bNativeCandidate)TestTrue(TEXT("Set the reply lane for the actual source"),
                    Backend->ConfigurePersonaProbe(Session,Lane,Previous.SpeakerId,Previous.Text,FString(),Generation));
                FString Direction=TEXT("Respond to the latest delivered exchange as yourself. ")+LocalLLMGrounding::ContinuationRule();
                FName ReplyAddressee=bDirectPlayer?Player:NAME_None;
                if(bNativeCandidate&&!bDirectPlayer)
                {
                    // Same stock direction, public context and addressee as the
                    // directed group router, after the authored fixture opener.
                    Direction=NativeGroupDirection(Request,Floor.PrimaryResponder);
                    ReplyAddressee=LocalLLMScenePlanner::KnownNpcReplyAddressee(Request,Floor.PrimaryResponder);
                }
                if(!Brief.IsEmpty())
                    Direction+=TEXT("\nOptional discussion direction, not a fact or a line to repeat: ")+LocalLLMGrounding::SceneQuote(Brief);
                if(!ClosureNote.IsEmpty())
                    Direction+=TEXT("\nAn open issue may still be worth addressing in your own voice. This is not a fact or a line to repeat: ")+
                        LocalLLMGrounding::SceneQuote(ClosureNote);
                if(bBoltCraft&&!bBoltImprov&&!bBoltClosure&&Arm==1&&!bDirectPlayer)
                {
                    // Deliver a fresh optional note to one already-selected NPC.
                    // Never pass it to the floor selector, player reply, or history.
                    const bool bEarlyDue=!bJoined&&!bEarlyProgressProbe&&NpcTurns>=2;
                    const bool bPivotDue=bFollowed&&!bPivotProgressProbe;
                    if(bEarlyDue||bPivotDue)
                    {
                        bEarlyProgressProbe|=bEarlyDue;bPivotProgressProbe|=bPivotDue;
                        Row->SetStringField(TEXT("progress_phase"),bPivotDue?TEXT("after-player-pivot"):TEXT("after-two-npc-turns"));
                        const FString Note=ProbeCraftProgress(*Backend,Request,*this,*Row);
                        if(!Note.IsEmpty())Direction+=TEXT("\nOpen issue for this turn only, not a fact or a line to repeat: ")+
                            LocalLLMGrounding::SceneQuote(Note);
                    }
                }
                if(bContributions&&!Cards[Speaker].IsEmpty())
                    Direction+=TEXT("\nOptional angle for you: ")+LocalLLMGrounding::SceneQuote(Cards[Speaker])+
                        TEXT("\nUse only what you actually know or can propose. Skip this suggestion if already answered or the discussion moved on.");
                if(bCheckIn)Direction+=SynthesisBeatContext(Request,Brief,Arm==2);
                const FString HistoryBefore=Backend->AuditCommittedCache(Session).History;
                Events.Reset();
                const double ReplyStart=FPlatformTime::Seconds();
                Backend->PrepareDialogue(Session,bDirectPlayer?Previous.Text:Direction,Generation,
                    !bDirectPlayer,ReplyAddressee);
                if(bDirectPlayer)RecordHeard(Player,Previous.Text,Speaker);
                Row->SetNumberField(TEXT("reply_ms"),(FPlatformTime::Seconds()-ReplyStart)*1000);
                const auto* Prepared=Events.FindByPredicate([&](const auto& E){
                    return E.RequestId==Generation&&E.Type==ELocalLLMEventType::DialoguePrepared;});
                if(!Prepared||Prepared->Presentation.GeneratedText.TrimStartAndEnd().IsEmpty())
                {Stop=TEXT("empty-or-failed-reply");break;}
                const FString Line=Prepared->Presentation.GeneratedText;
                TestTrue(TEXT("Prepared text is not committed"),Backend->AuditCommittedCache(Session).History==HistoryBefore);
                if(bDirectPlayer)
                    TestEqual(TEXT("Addressed reply carries the current player's exact words"),
                        Prepared->Presentation.PlayerText,Previous.Text);
                else if(!bNativeCandidate)
                    TestTrue(TEXT("Latest delivered input is supplied verbatim"),Backend->ReadPersonaProbePrompt(Session)
                        .Contains(LocalLLMGrounding::SceneQuote(Previous.Text),ESearchCase::CaseSensitive));
                const FGuid Receipt=FGuid::NewGuid();
                if(Scene.PlayerJoin&&!bJoined&&NpcTurns>=(bNativeCandidate?3:2))
                {
                    Backend->ReportDialoguePresentation(Session,Generation,0,ELocalLLMDialoguePresentationStatus::Discarded,Receipt);
                    TestTrue(TEXT("Player supersedes an unspoken draft without adding it to history"),
                        Backend->AuditCommittedCache(Session).History==HistoryBefore);
                    Row->SetStringField(TEXT("discarded_draft"),Line);
                    if(bCheckIn)Row->SetBoolField(TEXT("check_in_preempted"),true);
                    ++CancelledDrafts;bJoined=true;Join(false);continue;
                }
                Backend->ReportDialoguePresentation(Session,Generation,Line.Len(),
                    ELocalLLMDialoguePresentationStatus::Completed,Receipt);
                if(!TestTrue(TEXT("Commit the exact presented line"),Events.ContainsByPredicate([&](const auto& E){
                    return E.RequestId==Receipt&&E.Type==ELocalLLMEventType::DialoguePresentationUpdated&&E.Presentation.PresentedText==Line;})))
                {Stop=TEXT("receipt-failed");break;}
                if(bCheckIn)
                {
                    bCheckInPresented=true;
                    Row->SetStringField(TEXT("check_in_delivered"),Line);
                    auto Review=MakeShared<FJsonObject>();
                    Review->SetStringField(TEXT("id"),Id);Review->SetStringField(TEXT("case"),Scene.Id);
                    FString Heard;
                    for(const auto& L:Request.Delivered)Heard+=L.SpeakerId.ToString()+TEXT(": ")+L.Text+TEXT("\n");
                    Review->SetStringField(TEXT("heard"),Heard);
                    Review->SetStringField(TEXT("speaker"),Floor.PrimaryResponder.ToString());
                    Review->SetStringField(TEXT("reply"),Line);
                    BeatBlind.Add(MakeShared<FJsonValueObject>(Review));
                }
                Spread(Floor.PrimaryResponder,Line,Speaker);
                if(Floor.PrimaryResponder!=Facilitator)DeliveredSupportingVoices.Add(Floor.PrimaryResponder);
                if(bContributions&&!Cards[Speaker].IsEmpty())
                {
                    Row->SetStringField(TEXT("card_offered_to_speaker"),Cards[Speaker]);
                    // This records only the opportunity, not whether the model
                    // used the suggestion or anything happened in the world.
                    Cards[Speaker].Reset();
                }
                ++NpcTurns;
                if(bJoined&&++TurnsSinceJoin>=(bNativeCandidate?1:2)&&!bFollowed){bFollowed=true;Join(true);}
            }
            FString Transcript;
            for(const auto& L:Request.Delivered)Transcript+=L.SpeakerId.ToString()+TEXT(": ")+L.Text+TEXT("\n");
            auto Review=MakeShared<FJsonObject>();Review->SetStringField(TEXT("id"),Id);
            Review->SetStringField(TEXT("case"),Scene.Id);Review->SetStringField(TEXT("stop"),Stop);
            Review->SetStringField(TEXT("transcript"),Transcript);Blind.Add(MakeShared<FJsonValueObject>(Review));
            auto Result=MakeShared<FJsonObject>();Result->SetStringField(TEXT("id"),Id);
            Result->SetNumberField(TEXT("arm"),Arm);Result->SetNumberField(TEXT("seed"),Seed);
            if(bContributions)
            {
                TArray<TSharedPtr<FJsonValue>> CardRows;
                for(int32 I=0;I<InitialCards.Num();++I)
                {
                    auto Card=MakeShared<FJsonObject>();
                    Card->SetStringField(TEXT("character"),Scene.Cast[I].Name);Card->SetStringField(TEXT("angle"),InitialCards[I]);
                    CardRows.Add(MakeShared<FJsonValueObject>(Card));
                }
                Result->SetBoolField(TEXT("planner_cards_accepted"),bAcceptedCards);
                Result->SetArrayField(TEXT("cards"),CardRows);
                auto PR=MakeShared<FJsonObject>();PR->SetStringField(TEXT("id"),Id);
                PR->SetStringField(TEXT("case"),Scene.Id);PR->SetArrayField(TEXT("cards"),CardRows);
                if(!bSynthesis&&Arm!=0)PlanBlind.Add(MakeShared<FJsonValueObject>(PR));
            }
            Result->SetStringField(TEXT("applied_brief"),InitialBrief);Result->SetStringField(TEXT("plan_output"),Plan.Text);
            Result->SetStringField(TEXT("planner_error"),Plan.Error);Result->SetNumberField(TEXT("planner_ms"),Plan.TotalMs);
            Result->SetBoolField(TEXT("player_joined"),bJoined);Result->SetBoolField(TEXT("player_followed_up"),bFollowed);
            Result->SetArrayField(TEXT("trace"),Trace);Raw.Add(MakeShared<FJsonValueObject>(Result));
            for(const auto Session:Sessions)Backend->DestroySession(Session,FGuid::NewGuid());
        }
        if(bTargeted&&!bEndOnly&&!RunActorFrameProbe(*this,*Backend,Events,Seed,ActorRaw,ActorBlind))return false;
        if(bNativeRerun&&!RunNativeFixedMoments(*this,*Backend,Events,Seed,bSpokenBolt,NativeFixed))return false;
        if(!bBoltClosure&&(bBoltCraft||bBoltImprov)&&!RunBoltVoiceCraft(*this,*Backend,Events,Seed,VoiceBlind,VoiceKey,bBoltImprov))return false;
        if(bNarrowClosure)RunNarrowClosureCards(*this,*Backend,Seed,ClosureCards);
        else if(bBoltClosure)RunBoltClosureCards(*this,*Backend,Seed,ClosureCards);
        Backend->UnloadModel(FGuid::NewGuid());
    }
    if(bTurnChat)
    {
        FRandomStream Shuffle(76951);
        for(int32 I=ChatCases.Num()-1;I>0;--I)ChatCases.Swap(I,Shuffle.RandRange(0,I));
        TestTrue(TEXT("Save complete-turn decisions"),WriteReport(TEXT("CompleteTurnAB-")+Tag+TEXT(".json"),FloorCases,!HasAnyErrors()));
        TestTrue(TEXT("Save masked two-NPC writer output"),WriteReport(TEXT("TwoNpcChatAB-")+Tag+TEXT(".json"),ChatCases,!HasAnyErrors()));
        TestTrue(TEXT("Save separate two-NPC arm key"),WriteReport(TEXT("TwoNpcChatAB-Key-")+Tag+TEXT(".json"),ChatKey,!HasAnyErrors()));
        return !HasAnyErrors();
    }
    if(bGroupHandoff)
    {
        FRandomStream Shuffle(39115);
        for(int32 I=ChatCases.Num()-1;I>0;--I)ChatCases.Swap(I,Shuffle.RandRange(0,I));
        TestTrue(TEXT("Save held-out floor choices"),WriteReport(TEXT("NpcOnlyHandoff-")+Tag+TEXT(".json"),FloorCases,!HasAnyErrors()));
        TestTrue(TEXT("Save masked group writing replies"),WriteReport(TEXT("GroupNativeChat-")+Tag+TEXT(".json"),ChatCases,!HasAnyErrors()));
        TestTrue(TEXT("Save group writer arm key"),WriteReport(TEXT("GroupNativeChat-Key-")+Tag+TEXT(".json"),ChatKey,!HasAnyErrors()));
        return !HasAnyErrors();
    }
    if(bEndingBeat)
    {
        TestTrue(TEXT("Save ending-beat cards and optional-plan verdicts"),
            WriteReport(TEXT("BoltEndingBeatCards-")+Tag+TEXT(".json"),ClosureCards,!HasAnyErrors()));
        return !HasAnyErrors();
    }
    if(!bNativeCandidate&&!bTargeted&&!bContributions)TestTrue(TEXT("At least one player join supersedes an actual unspoken draft"),CancelledDrafts>0);
    FRandomStream Shuffle(47629);
    for(int32 I=Blind.Num()-1;I>0;--I)Blind.Swap(I,Shuffle.RandRange(0,I));
    const FString Prefix=bBoltClosure?TEXT("BoltClosure"):bBoltImprov?TEXT("BoltImprov"):bBoltCraft?TEXT("BoltCraft"):bNativeCandidate?TEXT("NativeCandidate"):bSynthesis?TEXT("SceneSynthesis"):bContributions?TEXT("SceneContribution"):
        bTargeted?TEXT("SceneProgressGate"):TEXT("SceneBriefGate");
    TestTrue(TEXT("Save arm-hidden transcripts"),WriteReport(Prefix+TEXT("Blind-")+Tag+TEXT(".json"),Blind,!HasAnyErrors()));
    TestTrue(TEXT("Save arm key and integrity traces"),WriteReport(Prefix+TEXT("Raw-")+Tag+TEXT(".json"),Raw,!HasAnyErrors()));
    if(bNativeRerun)
        TestTrue(TEXT("Save fixed-speaker and cue comparisons"),WriteReport(Prefix+TEXT("Fixed-")+Tag+TEXT(".json"),NativeFixed,!HasAnyErrors()));
    if(bBoltClosure)
        TestTrue(TEXT("Save fixed closure probe cards and expectations"),WriteReport(Prefix+TEXT("Cards-")+Tag+TEXT(".json"),ClosureCards,!HasAnyErrors()));
    if(!bBoltClosure&&(bBoltCraft||bBoltImprov))
    {
        for(int32 I=VoiceBlind.Num()-1;I>0;--I)VoiceBlind.Swap(I,Shuffle.RandRange(0,I));
        TestTrue(TEXT("Save held-out replies without arm or speaker"),WriteReport(Prefix+TEXT("VoiceBlind-")+Tag+TEXT(".json"),VoiceBlind,!HasAnyErrors()));
        TestTrue(TEXT("Save separate voice answer key"),WriteReport(Prefix+TEXT("VoiceKey-")+Tag+TEXT(".json"),VoiceKey,!HasAnyErrors()));
    }
    if(bSynthesis)
    {
        FRandomStream BeatShuffle(71709);
        for(int32 I=BeatBlind.Num()-1;I>0;--I)BeatBlind.Swap(I,BeatShuffle.RandRange(0,I));
        TestTrue(TEXT("Save arm-hidden delivered check-in lines"),WriteReport(Prefix+TEXT("BeatBlind-")+Tag+TEXT(".json"),BeatBlind,!HasAnyErrors()));
    }
    if(bContributions&&!bSynthesis)
    {
        FRandomStream PlanShuffle(90421);
        for(int32 I=PlanBlind.Num()-1;I>0;--I)PlanBlind.Swap(I,PlanShuffle.RandRange(0,I));
        TestTrue(TEXT("Save arm-hidden contribution cards"),WriteReport(Prefix+TEXT("Cards-")+Tag+TEXT(".json"),PlanBlind,!HasAnyErrors()));
    }
    if(bTargeted&&!bEndOnly)
    {
        FRandomStream ActorShuffle(70149);
        for(int32 I=ActorBlind.Num()-1;I>0;--I)ActorBlind.Swap(I,ActorShuffle.RandRange(0,I));
        TestTrue(TEXT("Save arm-hidden actor probe"),WriteReport(TEXT("SceneActorFrameBlind-")+Tag+TEXT(".json"),ActorBlind,!HasAnyErrors()));
        TestTrue(TEXT("Save actor probe key"),WriteReport(TEXT("SceneActorFrameRaw-")+Tag+TEXT(".json"),ActorRaw,!HasAnyErrors()));
    }
    return !HasAnyErrors();
}
#endif
