# Experimental model-owned scene coordination

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Included as an opt-in feature in v0.5 Beta.
This is a bounded next-turn director, not a whole-scene writer or a release-qualified
semantic policy. The same loaded LLM chooses the floor and listener reactions;
the selected NPC's private character session then writes its own reply.
Spoken turns reuse that session's attributed history rather than copying the
director's roster, reactions, spatial data and transcript into the reply
direction. Internal direction has a separate bounded token allowance; player
speech keeps its original limit. Rehearsal keeps the latest conditional line
and a bounded set of preceding conditional lines, never as delivered speech.

## Headless dialogue-quality regression

Run `LocalMultimodalLLM.Native.DialogueQuality` with
`-LocalLLMRunDialogueQuality` and the installed Starter Gemma. This opt-in
suite regenerates the next reply in two- and three-NPC text fixtures at three
fixed sampling seeds. It writes `Saved/Benchmarks/DialogueQuality.json` and a
shuffled `DialogueBlindReview-*.json` with no model, lane, or seed labels.
Read the scenario, expected meaning, and full reply; grade entity,
direction/status, and unsupported additions separately. Do not use substring
or regex matches to grade dialogue. Automation still verifies mechanical
properties and typed floor decisions; its pass flag is not a quality grade.

Use `-LocalLLMDialogueQualityReplay="<local PIE log>"` with the matching
maintainer-demo log to replay the captured delivery prefixes instead of the
curated station excerpts. That path uses matching dialogue anchors, not
arbitrary log discovery, and writes `DialogueQualityReplay.json`. This is a
text reconstruction with test profiles and confirmed lines, not a snapshot of
the editor world, microphone, playback, or speculative lookahead.

For a maintainer A/B run, add `-LocalLLMListenerFirst` to the development
editor command line. It formats older spoken lines as one attributed transcript
and ends the prompt with the current speaker/listener exchange. It does not
change the floor decision or add another inference call. Before/after quality
reports use the same seeds and fixtures; the experiment adds `ListenerFirst`
to its report filename. The suite includes a paired question whose answer
should change when the listener is an NPC versus the player.
Add `-LocalLLMListenerFirstRecent` as well to test putting the attributed
transcript after the world-evidence reminder. Both layouts are opt-in.

For the explicit-target experiment, add `-LocalLLMExplicitReplyAddress` along
with `-LocalLLMListenerFirst`. The router marks a reply to actual player input
or to the only other member of a two-NPC exchange. In a larger exchange it
does not treat the most recent speaker as a known target. The prompt prints
the outbound target separately from the source of the quoted line. This flag
does not rewrite earlier speaker attribution, alter floor selection, or
require another Blueprint pin. Results add `Addressed` to the filename.
Add `-LocalLLMReplyQuoteAnchor` to test repeating at most one recent line
from the responder and one from another NPC immediately before a player's
question. These remain attributed quotes, not world facts. This variant adds
`Anchor` to the filename and does not apply to NPC-to-NPC replies.

Add `-LocalLLMAnswerCardTrial` with `-LocalLLMListenerFirst` and
`-LocalLLMExplicitReplyAddress` to compare no card, a fixture-written card,
and an automatically selected card in fresh sessions at matched seeds. The
automatic baseline ranks whole lines by wording overlap and recency. It uses
only public game facts, the replying character's authored profile, and speech
that character actually heard or said. It does not infer new facts or have
access to other characters' private sheets. The correction and unheard-marker
cases distinguish relevance from permission to know a detail. The report
starts with `AnswerCardTrial` and records the selected evidence and full
response for each lane. These cards are dev-test inputs, not a runtime feature.
Add `-LocalLLMSelectiveAnswerCard` to run a fourth lane on the same cases.
It sends one whole attributed line only when that line has a unique,
substantial wording match. It abstains on vague questions, partial matches,
and ties instead of using recency to choose between them. The report records
the selection or abstention reason and ends in `Selective.json`.

Use `-LocalLLMContextTrimTrial` instead of the answer-card flags to compare
full context, omission of an unrelated personal preference, and omission of
that preference plus an unrelated world fact. The harbor fixtures retain
both facts in control turns where one directly answers the question. The
trial uses curated relevance labels, does not remove delivered dialogue or
character identity, and writes a `ContextTrimTrial` report with a separate
countable flag for unsolicited mentions of the landing preference.

Use `-LocalLLMContextOrderTrial` to test placement without deleting any
authored fact. It compares the usual late reminder, retaining the preference
only in the authored profile prompt, and repeating it early before the
dialogue. All three keep the same delivered speech and game facts. A direct
question about the preference checks that it remains usable; a question about
the messenger hatch is unchanged. The report starts with
`ContextOrderTrial`. This is a headless development experiment only.

Use `-LocalLLMDialogueModelComparison` with the usual dialogue-quality
flags to compare model replies without running the model-specific floor
scorer. Select an installed manifest using `-LocalLLMDialogueModelId=<id>`.
For a local text GGUF using the same Qwen chat family, the Qwen 3.5 reference
profile also accepts `-LocalLLMDialogueModelPath="<existing .gguf>"` in this
test. No weights are imported or copied. Reports record the exact weight
filename and time to prepare the full reply (not first-token or audio
latency), using matched sampling settings and a disabled projector.

Add `-LocalLLMDialoguePersonaProbe` to that comparison with the explicit
address flags above. It holds the model and seeds fixed and compares the
existing reply, a minimal first-person control with fixture-supplied evidence,
the existing prompt with listener-neutral identity instructions, and that
identity change plus a compact current-turn block. Only the minimal control
receives hand-written evidence; the other lanes keep the same session history
and game facts. This probe does not run the scene coordinator or change the
shipped prompt. The report in `Saved/Benchmarks` includes the rendered model
inputs and may contain replayed dialogue; keep it local when using private logs.

Add `-LocalLLMDialogueLeanProbe` to the persona probe to compare the current
reply with a compact first-person prompt. Both compact lanes keep three recent
attributed lines and select relevant authored facts; one also restores up to
two older delivered lines on word overlap with the current line. They do not
change or shorten the stored character history, and neither receives fixture
answers. Four new scenes cover older recall, a correction, NPC-to-NPC address,
and missing information. The local report starts with `DialogueLeanProbe`.

Add `-LocalLLMDialogueRecallProbe` to compare word-overlap recall with
speaker-aware recall. Questions directed at the responder favor that
character's relevant earlier lines and can use one overlapping topic to
find a related older line. Other questions use the unchanged selector.
The gold control uses the fixture's actual delivered evidence when available
or an explicit knowledge boundary, without running either selector. The
`DialogueRecallProbe` report checks evidence presence separately from reply
wording: these checks do not replace reading the replies.

Add `-LocalLLMDialogueOwnSpeechProbe` to the recall probe for a narrower
paired comparison. It uses the same speaker-aware evidence but replaces the
speaking character's quoted-line label with `You said earlier:`. The test
reverses the label change in each rendered prompt and checks exact equality
against its paired baseline. The local report starts with `DialogueOwnSpeechProbe`.

Alternatively, add `-LocalLLMDialogueNativeChatProbe` to the recall probe.
It compares the named transcript against real native chat messages using
the same selected history. Previously delivered replies from the responder
are assistant messages; incoming speech is user messages, with names only
where needed to distinguish multiple voices. In the clean two-person check,
the model sees the character as system, then user, assistant, and user.
The local report starts with `DialogueNativeChatProbe`.

Use `-LocalLLMDialogueTranscriptProbe` with the model comparison, persona,
listener-first, and explicit reply-address flags (without a replay). It runs
four clean fixtures at two matched seeds. The fused lane puts the attributed
transcript and latest question in one user message. The split lane uses the
same transcript and question, but puts the question in its own final user
message. Both leave the transcript outside the system prompt. The report
verifies the actual native user-message boundary and absence of the unheard
test value in the input, and links reviews only through opaque IDs.

Add `-LocalLLMDialogueNpcTranscriptProbe` to replace the player-question cases
with four NPC exchanges: a visitor asking for help, a corrected route,
an instruction relayed to a third party, and a pending handoff. The runner
checks speaker labels, order, and the intended addressee in the rendered
input; it does not grade dialogue by keywords. Review the anonymized replies
for direct address, grounding, and useful progress. The raw report begins
with `DialogueNpcTranscriptProbe`.

For a runtime comparison, use `-LocalLLMDialogueNpcStateProbe` alongside
`-LocalLLMRunDialogueQuality -LocalLLMDialogueModelComparison -LocalLLMDialoguePersonaProbe -LocalLLMDialogueTranscriptProbe -LocalLLMDialogueNpcTranscriptProbe`.
Do **not** set listener-first, explicit reply address, or quote-anchor flags.
This compares the directed-group runtime prompt against fused transcript with
and without a short, fixture-authored game-state note. Two holdouts change
whether the key still needs delivery and whether the hatch is available.
The note restates established scene facts, not suggested dialogue. The
runner verifies that removing the note gives the exact plain prompt back.
No runtime state extraction or extra model call is implemented by this test.

Add `-LocalLLMDialogueNpcProgressProbe` to the runtime comparison flags,
including `-LocalLLMDialogueNpcStateProbe`, to compare the runtime prompt
with and without a short answer-and-next-step instruction. This uses no
state notes. It adds a genuine farewell and a wait-for-signal holdout, so
the manual review can penalize unnecessary continuation as well as stalling.
The prompts must be byte-identical after removing the cue.

Add `-LocalLLMDialogueNpcArmProbe` to the same runtime comparison flags
(including `-LocalLLMDialogueNpcStateProbe`, and not with the progress probe)
to run six arms over all eight NPC cases at five seeds: the runtime prompt, the
runtime prompt with a closure-permitting clause, the lean fused transcript, the
lean transcript with a plain game-state block, the same block framed as
authoritative, and a diagnostic arm that also hands the model a hand-written
objective for the turn, and one that asks a second model call on the same
loaded model to produce that objective instead. The hand-written objective arm
is an upper bound for review only; no runtime path produces objectives. The
planner arm records its objective text and its own latency per row, so a wrong
plan can be told apart from a badly executed one. A further arm replaces the
state block with an affordance block: the same facts widened to what is
physically possible for anyone right now, listing at least three options per
scene including waiting, so the block describes the world without choosing the
character's move. Pass `-LocalLLMDialogueModelId=<id>` to run the same arms on
another installed model.

Use `-LocalLLMDialogueNpcGeneralizeProbe` instead of the arm probe to test
whether a state or affordance block survives mechanical generation. It
transcribes each scenario into a structured fact record and renders both blocks
from that record with fixed rules that name no case, character or object, then
runs lean, generated-state and generated-affordance lanes over the eight NPC
cases plus four held-out scenarios in unfamiliar shapes. Hand-authored blocks
that were written after seeing failures will score well on the seen cases and
not on the held-out ones; that gap is the point of the probe. The runner verifies that each arm differs
from its baseline by exactly one clause or block. Five seeds are used because
two seeds flipped most matched cells in the progress probe. The raw report
begins with `DialogueNpcArmProbe`.

## Smallest test

Keep one Conversation Router, one Local LLM Character component per NPC,
assigned sheets/voices, and the walkthrough's routed V press/release calls.
Wait for model/session readiness.

1. For a reproducible authored test, turn off **Auto Start Nearby
   Conversations** on the router and enable **Use Scene Coordinator**.
2. Call **Start Group Conversation** with your character IDs (`Ada`, `Taro`,
   `Mira`), a topic, and an autonomous reply-burst turn limit. With automatic
   starts enabled instead, a ready nearby pair that lingers together can
   start without this node. Passing pairs can greet without starting a
   group. The optional **Use Model Ambient Encounter Decisions** setting
   lets the model decline or pick an eligible outcome.
3. Optionally fill each character's **Scene Public Description**, e.g.
   `Bridge engineer; practical and reserved.` This is an explicitly public cue,
   not a copy of the private sheet.
4. Test selection first with an empty **Scene Reactions** array. No animation
   assets or extra speech-request nodes are needed for this test.
5. Add authored reactions when the basic exchange works. Inspect **On Scene
   Plan Applied** and **Get Group Conversation State** for responder, wait/end,
   reactions, and stop reason.

NPCs must be registered, ready, and in mutual hearing range. `Player` is reserved
for scene transcript identity, not an NPC ID in this mode. The legacy round-robin
scheduler remains available with the checkbox off. The setting is captured at
group start; change it between exchanges.

## What the model decides

"Speaker decision" timing can refer to only the next-floor choice or the whole
scene plan; always label which was measured. This coordinator already supports
optional authored animation/recorded-audio bundles as separate presentation
choices, followed by the next-speaker choice. A test with an empty **Scene
Reactions** catalog skips that presentation-selection work and does not measure
its asset playback cost. Speech recognition/optional speaker verification are
different stages; see [speech input](SpeechToText.md#optional-player-speaker-profile).

For Gemma 4 with at most 25 distinct available bundles, one worker request now
uses the selected presentation-first hybrid: choose an intact animation/cue
bundle and its eligible owner, for at most two sparse slots, then independently
choose the next NPC / Player / End. Player-floor backup remains a separate
optional choice. No-assets scenes skip presentation selection. The current input
NPC is not offered its own listener reaction; a later responder may own a cue.
Starter Gemma E2B uses a compact latest-delivered-turn question for confirmed
NPC handoffs. It still runs the same reaction selection and full-scene
optional Player-silence backup. Player-led and conditional lookahead turns
keep the established floor path; no unspoken suffix counts as delivered.
See
[live hybrid integration](LiveHybrid.md) for bounds, handoff timing and results.

Other architectures or larger catalogs retain the general model-owned tree,
selected before any semantic choice rather than dropping assets. That tree uses
floor/identity, listener nominations and audio arbitration with bounded order
checks. Codes and internal scores are not calibrated confidence or NPC memories.
Neither path is one transformer forward pass, parallel models, or generated
JSON dialogue.

### Reopening and conversational perspective (v0.5 development)

For actual Player input, the Gemma runtime resolves the latest contribution's
intent first with a bounded model choice: reply versus explicit closure/pause.
Disagreement, corrections and requests to be heard can invite a reply without
a question mark. Earlier agreement or an earlier quiet exchange is not treated
as dismissal of new input. If a reply is selected, a separate constrained-name
choice identifies its addressee, including trailing direct address. Both choices
remain semantic model decisions; Unreal does not parse names/keywords to pick
the responder or forbid a legitimate farewell. With no eligible NPC, the group
can only stay quiet and now logs an actionable availability warning.

NPC handoffs retain the existing route. A proposed non-NPC floor is checked
from a fresh temporary decision prefix, without feeding its own provisional
`End`/`Player` answer back as evidence. The reply identity check uses constrained
names too. These are short decisions on the existing loaded model, not a new
director model, thinking pass or setting.

Sequential NPC turns, lookahead drafts and conditional rehearsals include a
current-role frame: who is speaking and who made the latest contribution.
The speaker is no longer listed among its own conversation partners. Replies
are encouraged to address the other person directly, preserve who originally
proposed an idea (agreement does not transfer credit), and move beyond repeated
restatements without inventing task progress. This is prompt guidance, not a
guarantee against attribution errors or repetitive prose.

Normal diagnostics now list each requested plan's NPC responder eligibility and
presentation state. This distinguishes model-selected quiet from an exchange
with no available responders. Full Debug remains optional; private profiles
and speculative dialogue are not dumped by these diagnostics.

November 5 local qualification: the targeted native Gemma test now passes
32 decision cases, including both roster orders, the November 4 delivered
conversation followed by its three unanswered player contributions, direct
Ada/Taro addresses, deferred addressees and a genuine farewell. Two generated
roleplay samples address the other NPC without the observed false credit to
Taro; narrow phrase assertions and manual sample inspection are not a general
attribution verifier. The baseline replay reproduced wrong addressee selection,
but did not reproduce every live `End`; live KV, geometry and authored state
are not identical, so availability diagnostics and another PIE run still matter.

The 18 focused automation checks pass. A broader previously inspected five-NPC
fixture set scores 28/32 with 24/24 required NPC identities correct: two NPC
floor cases in both roster orders still miss an invitation to continue Player's
story or an explicit NPC farewell. Those semantic limitations remain. Editor
and Shipping compile gates plus clean Full distribution validation are required
for this revision. Local evidence: `Saved/Logs/reopening-final.log`,
`Saved/Benchmarks/SceneDemoRegression.json`, the retained
`SceneDemoRegression-before-reopening.json`, and
`Saved/Benchmarks/SceneReliability/20261105-055728.json`. These are development
checks, not proof of live game latency, all dialogue quality, or broad blind accuracy.

Inputs include attributed **delivered** speech, public world facts, participant
cues, current presentation states, and executable transitions. Opt-in live
lookahead also supplies the verified current NPC line as a separately labeled
conditional parent, never as already delivered speech. Private sheet facts and
unrelated future drafts are excluded. The selected NPC resumes
its own profile and heard history for roleplay. Speech is fallible observation,
not new authoritative world truth or fake player relationship evidence.

Unreal supplies eligibility and execution limits, not semantic replacements.
It rejects stale choices and asks the model again for changed availability
(at most two stale retries). Errors stop the group; no silent round-robin fallback
occurs. The model may wait or end naturally. Turn budget, player priority,
hearing checks, and stalled-turn timeout remain game-owned safety rules.

### Quiet exchange versus group membership

In directed mode, model **End** means stop autonomous contributions, not erase
the conversational group. Reaching the autonomous turn ceiling has the same
effect. `Get Group Conversation State` retains `bActive=true` and sets
`bExchangeIdle=true`; no speculative follow-up or silence backup remains
scheduled. The original NPC IDs, conversation ID, joined Player status and
delivered scene transcript survive. Quiet membership is not a generation stall
and does not receive the 120-second in-flight-request timeout.

Accepted new player speech wakes that same group, appends to its shared
transcript, and gives it a fresh bounded reply burst. `CompletedTurns` resets
for that burst and `MaximumTurns` returns to the configured budget.

For directed budgets of 2–11, if the last **delivered** turn ends in a
question mark, the router offers one final decision. The usual speaker
eligibility rules still apply. The model may end, yield to the player
without a silence backup, or select an NPC for a brief closing answer.
The state shows the extra slot (e.g. 4/5). A second question cannot extend
it again. This is a punctuation cue, not a guarantee that a question needs
or gets an answer. One-turn exchanges, round-robin and the hard cap of 12
are unchanged.
Joining Ada and Taro therefore yields a three-person conversation, not a
permanent one-NPC focus lock. The STT carrier session is not the addressee; the
director still chooses among both NPCs from the actual utterance and context.

Explicit **Stop Group Conversation**, NPC unregister/actor loss or invalidated
shared hearing/context still end membership. A joined player leaving the idle
group's shared hearing range ends that encounter. Starting PTT outside group
hearing releases the old group and uses ordinary view-based routing instead of
trapping the microphone in an inaudible encounter. Merely looking away does not
remove an in-range joined participant. There is no automatic idle-expiry timer.
Legacy round-robin mode still has its original finite-exchange behavior.

Local November 1 follow-up qualification: `Scene.PersistentMembership` covers
model End, the actual final turn-cap receipt, retained NPC/Player membership and
transcript, quiet timeout exemption, player-input wake/reset, and player exit.
The focused scene/group suite passes 16/16 in `Saved/Logs/membership-final.log`.
A recorded-input Parakeet/Gemma/Pocket/audio-renderer run also passes four trials,
including a Taro question followed by an Ada question across the same group's
idle boundary. Its first transcription takes about 132 ms after automatic
startup preload; startup preload itself takes about 1.64 seconds, including a
101 ms private silent decode. These are small headless checks, not interactive
PIE or hardware microphone latency promises. Evidence is under
`Saved/Benchmarks/PipelineLatency/gemma-4-e2b-it-qat-20261101-212047`.

The director uses a neutral internal cached session in the existing runtime;
model weights are not loaded twice. Session snapshots still cost RAM. This is
not globally shared GPU KV pages. Delivered transcript precedes volatile state
in the scene prompt for prefix reuse.

### Next-speaker eligibility and spatial cues

Ordinary next turns and Player-silence backups exclude the NPC who just spoke.
During lookahead this means the conditional current speaker, not the older last
delivered line. This is an option mask, not a prompt suggestion or a deterministic
choice of a replacement. `Ada -> Player -> Ada` is valid: only the immediately
preceding NPC is excluded. Continuing one thought belongs to the current reply.

An NPC group starts **without Player enrolled**. Hearing distance alone never
joins or reveals a snooping listener. Player must still have a real local view
or explicit **Attention Source Actor**, and every group member must hear their
position before shared player speech is accepted. A manager fallback does not
invent Player.

Default observer detection uses each NPC's forward 120-degree cone (60-degree
half-angle), bounded by its existing hearing radius, and an `ECC_Visibility`
occlusion ray from its eye/upper-body location to the player viewpoint. Only
NPCs that detect the observer are listed in `player_detected_by`. Hidden-player
geometry is withheld from both director and unaware character prompts. An NPC
that notices Player may naturally invite them through dialogue; an ordinary
question to another NPC is not an invitation. An unjoined observer may receive
a Player floor only after speech by a detecting NPC. Detection alone does not
enroll them and invitations are model-owned, not guaranteed proximity greetings.

This is lightweight current sight, not a stealth/AI Perception system or a
long-term visual memory. Integrate game-owned perception/invisibility using
the optional **Set Scene Player Detection(Character Id, Detected)** node; false
suppresses automatic sight for that NPC, true supplies game-confirmed detection.
**Clear Scene Player Detection** restores automatic sight. Overrides persist
until cleared and do not bypass hearing bounds. No new setup is required for
ordinary scenes; a wall must block Visibility for the default occlusion check.

Accepted actual player speech (including **Submit Scene Player Text**) joins
the exchange even if the speaker was outside NPC sight. Joined players need
not keep eye contact, but leave membership when outside shared hearing range;
each newly started NPC group resets membership. Player still gets no NPC
session or animation catalog. A final Player input cannot immediately select
Player again: candidate masking and parser validation enforce NPC reply or
explicit End. Responder names, including trailing vocatives such as “What do
you think about that plan, Ada?”, remain interpreted by the model, not a
keyword parser. The Gemma runtime now uses constrained named responder answers
rather than arbitrary option letters for its next-turn choice.

An explicitly started NPC exchange with an eligible opener opens with an NPC
contribution, not an empty wait for Player or an immediate End. After NPC speech,
joined Player (or an explicitly invited detected observer) may receive the next
floor. Actual player input may pre-empt even that opening.

The router supplies coarse distances and facing cosines for known Player/NPC
relations, and between the current/last NPC speaker and the other NPCs.
Distances use 50 cm bins, directions quarter-cosine bins, to avoid treating camera
jitter as a different plan. NPC facing is the owner actor's forward direction,
not eye tracking. Player facing uses the configured attention viewpoint. There
are no new setup nodes or editable tuning fields. The director is instructed to
use speech meaning/current and prior context first, then these spatial cues to
resolve ambiguity. Unreal does not pick the nearest character or parse keywords
to select the semantic responder.

An in-range Player can be selected while an NPC is speaking, but that scheduled
floor begins only after the current line/cues finish. Actual player speech can
pre-empt any scheduled NPC through the existing routed interruption path. The
existing **Player Response Grace Seconds** remains two seconds by default,
configurable from 0.5 to 10 seconds. If reasonable, the model may nominate
another eligible NPC's private backup; it is not an answer supplied on Player's
behalf, does not imply consent, and never appears as subtitles/audio before
release. Actual speech/pending STT cancels or blocks it. No backup is also valid.

Both candidate masking and parser validation enforce the rule; changing a prompt
cannot re-enable the just-speaking NPC or schedule an absent Player. Spatial
changes invalidate stale plans/backups rather than select a code-authored winner.

See [next-speaker/Player-floor check results](TurnPolicyResults-2026-10-15.md)
for the Gemma/Qwen probes, strict completion checks, and remaining limitations.

## Authored reactions and current state

Each character's **Scene Reactions** entry has:

- **Id**: stable local action name, e.g. `nod` or `surprised_mhmm`.
- **Meaning**: what the authored action communicates.
- **Allowed From States**: optional state allow-list; empty means any unoccupied state.
- **Montage** and/or **Audio**: authored animation and optional short, nonlooping
  SoundWave. Model-selected asset paths are never executed.
- **Audible Description**: actual words or faithful description of the clip,
  e.g. `Mm-hmm.` or `[brief surprised gasp]`.
- **Maximum Seconds**: action/watchdog duration, bounded to three seconds.

Default state is `idle`. Existing animation/gameplay hooks can call **Set Scene
Presentation State**, e.g. `working`, with **Occupied** true when the NPC must
not respond/react. Unreal publishes state and eligibility; it does not decide
which semantic reaction fits. Active owned reactions advertise no new transitions.
Actions have a short cooldown. Empty catalogs simply offer no reactions.

Montages need the correct skeleton and a compatible existing AnimBP slot.
The component uses **Scene Reaction Mesh** if assigned, otherwise a Character
mesh or MetaHuman mesh named `Body`. It does not replace the body AnimBP or
author idle/gesture assets. **Blueprint Handled** supports custom silent AnimBP
actions through **On Scene Reaction Requested**; its cancellation flag must stop
the owned action. Do not launch untracked audio from that callback: it bypasses
the audio budget and playback receipts.

## Audio, interruption, and memory

### Player floor with an optional silence backup (v0.5 development)

The director still chooses **NPC reply / Player / End**. Player is a floor
choice, never an NPC participant with animation or voice assets. If it chooses
Player, it may additionally select one eligible **Player Silence Backup**, or
none. This extra model decision runs only on a Player floor. Its owner is
independent of listener reactions; a cue owner does not automatically speak next.
The same loaded LLM makes these decisions and then resumes the backup NPC's
private character session. No second model is loaded.

In an opt-in directed group, advanced **Prepare Player Silence Backup** defaults
to enabled. **Player Response Grace Seconds** defaults to 2 seconds (0.5..10).
The quiet window begins after the current line and any selected audible cues
finish. A selected backup prepares a whole-text clarification/continuation
privately during that window. It produces no subtitle, PCM, face animation,
spoken-history entry, or interruption marker while held. It must not invent a
player answer or consent. None is the right choice when no useful silence
follow-up exists; without a backup the group continues waiting for Player.

V held silently reserves the floor and blocks release without throwing away an
otherwise valid backup. A rejected silent capture gives another full grace
window. Sustained detected player speech or a submitted utterance discards the
backup; releasing V does not release the floor while transcription is pending.
Actual final player input requests a fresh director choice, with Player excluded
from that immediate next turn. A failed
transcription is not treated as permission for the discarded backup to speak.
Default routed PTT is the integration boundary; this is not a new always-on
microphone setup or an acoustic echo guarantee.

Release requires the exact live conversation, unchanged delivered transcript,
world/context, identities and eligibility, and a ready draft. Expected completion
of a planned nod/cooldown does not invalidate it. Stop, stale/failed drafts,
unregister, new speech, or changed availability cannot revive the candidate.
Only released playback receives the ordinary renderer-confirmed history receipts.

Backup preparation can now also use the optional [one-reply-ahead path](LiveLookahead.md)
to prepare from A's expected line while A speaks. It cannot release until full
parent confirmation and the Player response window. With lookahead disabled,
the scheduler retains its sequential behavior. Silent TTS buffering remains
separate work. The Gemma presentation-first hybrid now also handles
conditional-parent planning; the surrounding scene coordinator and group
lookahead still default off. Older representation variants remain
maintainer-only experiments.

Focused checks include `LocalMultimodalLLM.Scene.PlayerFloorBackup`, plan
validation, and presentation receipt/native deferred-history tests. Manual
acceptance should exercise Player+none, Player+backup, silent V hold, actual
speech during backup generation, slow STT after V release, and actor/context
changes before release. Confirm no backup subtitle/audio appears before release
and no abandoned line can be recalled. Semantic backup suitability still needs
real-scene review; mechanical tests do not make model decisions infallible.

Advanced **Maximum Audible Scene Reactions** defaults to one and accepts zero
to two, scene-wide. The Gemma hybrid may select a handoff cue for the eventual
primary responder, independently of choosing that responder. Audible clips
play serially **before** the next full reply, with an 80 ms non-blocking gap
after confirmed cue completion; silent reactions may continue
while that reply is prepared. Per-clause reactions, deliberate overlap, and
NPC-to-NPC cutoffs are not implemented.

Only completed clips with confirmed playback progress add their description
to heard history. Unsupported playback-percent callbacks, interruption, or
watchdog expiry fail closed rather than guessing a full clip was heard. Test
SoundWave playback on your target platform. Prerecorded clips are not automatically
fed as PCM into the optional MetaHuman TTS Live Link bridge; use authored face
animation/custom integration for them. Generated TTS still uses the existing bridge.

Within an active directed group, final routed player input invalidates the old
plan/prepared reply and requests a fresh model choice. A ready participant can
be the microphone/STT carrier without becoming the semantic recipient. All
members must hear this player input; otherwise shared submission is rejected.
**Submit Scene Player Text** is the explicit text-input equivalent. Player
observations retain player provenance; NPC speech is not relationship evidence.

The sustained-speech PTT gate still interrupts a full reply. Holding V also
pauses pending coordination/reaction audio so those cannot start over recording;
rejected silent capture can resume a fresh pending plan. Only renderer-confirmed
NPC segments survive interruption, not estimated word fractions. Stop, actor
loss, model/context changes, or late callbacks cannot restart a cancelled plan.
Unregistering an active NPC or breaking mutual hearing still stops the group.
An eligible bystander becomes an active member only at a planning boundary;
the router discards lookahead made for the old roster.

## Bounds and qualification

### Demo regression checks, November 1, 2026

The local demo fix separates shared hearing, current detection, and joined
membership; blocks Player-to-Player scheduled turns; and uses named answers in
Gemma's runtime responder selection. The former letter-code method reproduced
the reported “What do you think about that plan, Ada?” failure by selecting Taro
in both roster orders. The revised method passes all 16 targeted semantic
cases (eight inputs, two roster orders): unseen/observed NPC handoffs, direct
Ada/Taro questions, an NPC return question, explicit observer invitation,
joined Player address, and Player farewell.

The 16 focused scene/group/lookahead automation tests pass, including an actual
Visibility-blocking wall, behind-NPC snooping, perception overrides, unseen
speech joining, hearing bounds, player-floor backup and cancellation. Editor
and Shipping builds pass; clean Full staging passes distribution validation.
These are headless/native checks, not a claim that the interactive demo or a
clean packaged game has been acceptance-tested.

A broader previously inspected five-NPC fixture set scores 28/32 floor/identity
matches, with 24/24 required NPC responders correct. Four explicit-closure
cases (two inputs in both roster orders) continue with an NPC instead of ending.
That semantic limitation remains; this is not perfect conversation control or
a new blind benchmark. Timing from that run overlaps a build and is not a clean
latency comparison. Local evidence: `Saved/Logs/scene-demo-final.log`,
`Saved/Benchmarks/SceneDemoRegression.json`, and
`Saved/Benchmarks/SceneReliability/20261101-201328.json`.

Live acceptance: start the existing Ada/Taro group while out of sight, listen
without pressing V, approach in view, then ask “What do you think about that
plan, Ada?” and the corresponding Taro question. Verify NPC handoffs continue
without enrolling an unseen listener, invitations are coherent, actual speech
joins, and no Player wait immediately follows submitted player speech.

One group per router; 2..8 participants; 1..12 total reply turns; 16 transitions
per NPC; 0..2 audible reactions; three seconds per action; rolling 32 transcript
entries / 16,384 characters; topic 512 characters; public world context 4,096
characters. Excessive requests are rejected. Wait-for-player keeps the group
open with the existing 120-second stalled-turn timeout while a response is pending.
An explicitly idle exchange retains membership without that request timeout. Tools and developed-canon
proposals remain unsupported in this path.

Native tests cover option validation, budgets, private history isolation,
character handoff, stale availability, and cancellation. They do not certify
semantic accuracy, audible/montage quality, or game-frame contention. Gemma
still makes inappropriate choices. Keep this opt-in until real scenes and
broader held-out cases qualify it. No calibrated confidence is claimed.

See [decision reliability and multi-model testing](SceneDecisionReliability.md)
for the expanded benchmark, implementation tradeoffs, and current model-loading
limitations. Earlier timing/quality measurements below describe the first policy,
not the revised hierarchical tree.

Run the normal `LocalMultimodalLLM` automation suite. Add
`-LocalLLMRunSceneExperiment -LocalLLMDiagnosticBackend=cuda` for the native
scene probe with installed Starter Gemma. Local reports are under
`Saved/Benchmarks/SceneCoordination`; weights and reports are not shipped.

### Local evidence, 2026-10-12

UE 5.8.2 Editor and Shipping builds, including the optional MetaHuman companion,
pass. The full suite passes 43/43, plus a subsequent expanded stale-availability/
reaction-cancellation rerun. Clean Full staging passes distribution validation;
the development source folder itself contains expected excluded build artifacts.

On the local Ryzen 9 9900X / RTX 5090, Starter Gemma scene decisions take
77..96 ms for three participants and 122..132 ms for five on CUDA. The Vulkan
check passes mechanical validation and character handoff at 107..139 ms and
172..175 ms respectively. These are short native fixtures without rendered
game/audio contention, not minimum-hardware or live-scene latency promises.

Direct Taro/Mira questions, player-addressed questions, and explicit closure
produce the intended floor choices. A five-person question addressed to Sol
incorrectly chooses Ada on both backends; some ordinary questions still produce
unnecessary nods. A joke case differs between backends. Mechanical validity is
not semantic correctness. Earlier free JSON generation was slower (roughly
0.7..1.2 seconds) and produced poor plans; that prototype was removed in favor
of bounded scoring. Broader held-out cases and live audible-action tests remain
required before release/default activation.
# Live demo qualification

See [the November 5 captured-transcript replay and authored-topic comparison](SceneDemoRegression-2026-11-05.md)
for the independent Player Close confirmation, focused diagnostics, and remaining
role/grounding limitations. Passing mechanical tests does not qualify dialogue
quality or prove the live missed-reply issue resolved.

