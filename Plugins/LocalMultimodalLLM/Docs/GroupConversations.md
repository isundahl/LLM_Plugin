# Experimental v0.5 group conversations

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Included in v0.5 Beta.
The baseline is the bounded group scheduler. Advanced **Use Group Reply
Lookahead** now opts into [native one-reply-ahead text preparation](LiveLookahead.md),
not multi-turn scripting or speculative PCM buffering.

Opt-in **Use Scene Coordinator** now replaces round-robin with model-owned
responder/wait/end and authored listener reactions. See [Scene Coordination](SceneCoordination.md)
for setup, player-input replanning, audio limits, and model-quality caveats.
The behavior below describes legacy mode with that checkbox off unless noted.

## Smallest Blueprint test

Keep the walkthrough's one Conversation Router, Local LLM Character component
on each NPC, assigned sheets/voices, and existing V Pressed/Released calls.
No response accumulator, manual Queue Speech, or session map is required.

1. Reopen the rebuilt development project. Let the model and both character
   sessions become ready.
2. In the input-owning Blueprint, connect **G Pressed** to **Start Group
   Conversation**, targeting the existing router.
3. Connect a **Make Array** of **Name** values to **Character IDs**: `Ada`,
   `Taro` (use the exact IDs from your own character sheets, not actor names).
4. Set **Topic** to `Talk about your work at this station.` and leave
   **Maximum Turns** at `6` (six total speaker turns, not six per character).
5. Place the NPCs within each other's hearing radii. Press G after startup.
   Ada should speak, then Taro, alternating for six delivered turns.

A standalone manager still needs Player 0 input or input forwarded from the
player/controller. Do not call Start at BeginPlay before asynchronous model
and session readiness. Its boolean return means the group was accepted, not
that generation/TTS has succeeded. Use **Get Group Conversation State** or
**On Group Conversation Changed** to inspect active speaker, completed turns,
conversation ID, and stop reason. **Stop Group Conversation** ends it explicitly.
In v0.5, **Auto Start Nearby Conversations** is on by
default. Turn it off on the router to exercise only the manual G-key scene.
Two nearby ready NPCs must notice each other. By default, a passing pair
gets one short, localized greeting without starting a group or changing
movement; a pair that stays available and still for about three seconds can
start a short directed exchange. A finished encounter does not immediately
restart, and a recent greeting or talk has a short cooldown.

Enable **Use Model Ambient Encounter Decisions** on the router to let the
loaded model pick **Ignore**, **Greet**, or **Talk** from the encounter's public
descriptions, activity states, authored relationships, and last ambient
outcome. This is a bounded background decision, separate from the beta
planner. Passing NPCs cannot enter **Talk**, and Unreal ignores late or stale
answers, including when the player starts speaking. A greeting is one line,
not group dialogue, a movement command, or a saved memory. Explicit calls
to **Start Group Conversation** bypass ambient judgment. Registered gameplay
tools remain incompatible with group dialogue.

Hearing is not membership. A bystander can receive actually delivered speech
without being a candidate for speaker or reaction selection. At a directed
handoff, an eligible bystander can move onto the active roster when an active
NPC notices them (close or visible in its forward view), or the player
unambiguously mentions their name. The new member must be in mutual hearing
range of the whole group. This updates the next plan, not an already spoken
line, and does not make the newcomer the next speaker automatically.
An unseen player can still listen without entering the scene; if noticed
they may be invited. Actual player speech joins the exchange.

## What is implemented

- One explicit group per router, 2..8 distinct registered ready characters.
- Round-robin order follows the input array. Maximum Turns accepts 1..12;
  the nonempty topic is limited to 512 characters.
- One active whole-text reply and, with lookahead enabled, one private future
  reply. Only one speaker plays at a time. Future generation may overlap current
  playback; release still waits for renderer consumption and final history
  confirmation. Inference/TTS gaps remain possible.
- Directed mode can reserve Player's next turn and privately prepare one
  model-selected silence backup during a configurable response window. See
  [player floor and backups](SceneCoordination.md#player-floor-with-an-optional-silence-backup-v05-development).
  With lookahead enabled, that backup may be prepared from the current NPC's
  conditional final text, but it still waits for confirmed delivery and grace.
- Group turns always use presentation-aware, tool-free generation, regardless
  of the router's advanced **Use Presentation Aware Dialogue** checkbox.
  Registered gameplay tools must be absent; developed-canon proposals are
  also unsupported and rejected by the backend. No speculative tool executes.
- Scene direction/topic is transient input, not a fake player message.
  Group replies and listener observations do not become player relationship
  evidence. Characters retain their separate persona/session/private knowledge.
- A two-NPC exchange uses the model's ordinary chat format by default. The
  speaking NPC is the model's character, and the other NPC's words occupy
  the input role. An opener gets an explicit game cue instead of invented
  partner speech. If a player joins both NPCs, or three or more NPCs are in a
  scene, new replies to delivered input use the latest real line in the
  input role and retain earlier speech with explicit speaker labels. An opener,
  unconfirmed lookahead, or silence backup is not treated as real partner speech.
  No Blueprint settings or rewiring are needed.
- Fully consumed speech segments become labeled NPC observations for registered
  ready listeners inside the listener's current hearing radius. The speaker
  retains its delivered assistant prefix; listeners never receive a draft or
  its unspoken suffix. Bystanders may observe but do not automatically answer.
- Each segment is now one immutable shared transcript entry with its speaker
  and actual listener-session IDs. Listener histories hold references, not
  separately copied dialogue strings. The speaker's delivered assistant history
  is still finalized separately by its presentation receipt. NPC observations
  are formatted as NPC speech rather than player dialogue, including during
  compaction. Scene directions also have their own non-player input wrapper.
- The usual soft V-key interruption applies to the current group speaker.
  Holding V silently does not stop the exchange. Sustained player speech ends
  the group; the frozen PTT recipient still receives the final player transcript.
  A valid final transcript also ends the group if the live gate did not fire.
  Groups do not automatically resume after interruption.
- Stop/unregister/actor loss, disabled hearing/response/auto-speech, leaving
  mutual hearing range, model/history/world/character/tool changes, generation
  or TTS failure, and a 120-second stalled-turn timeout terminate the exchange.
  Old generation/playback callbacks cannot advance a stopped/new group.

## Conservative boundaries

Hearing currently uses actor distance and the listener's hearing radius, checked
when a complete segment is acknowledged. This is not acoustic occlusion,
speaker-volume simulation, or an exact record of a listener entering midway
through a sentence. A busy listener is skipped rather than mutating the
snapshot underneath its own pending reply. Group start refuses existing router
speech/inference, including speech on other registered NPCs.

Interruption memory uses complete independently mapped segments, not exact
word alignment. A partly heard current segment is not committed verbatim.
Ordinary player replies still use the existing streamed path unless **Use
Presentation Aware Dialogue** is enabled; that existing streamed path stops
audio but cannot shorten already committed history.

`Record Dialogue Observation(Session ID, Speaker ID, Presented Text)` is also
available to game-owned integrations. Supply only validated, actually heard
NPC speech; it performs no hearing test, generation, world-fact promotion, or
tool action itself. Do not pass speculative lines. The listener cannot have a
pending prepared reply, and self/empty/over-8192-character observations are
rejected. Observation text is fallible speech, not authoritative world truth.
The receipt establishes that a line was spoken, not that a promised or claimed
action happened. Conditional lookahead text has a separate **not yet heard**
label until the parent is actually delivered. Scene directions distinguish
Unreal's public world facts/participant states from attributed delivered
speech. See [grounding and action continuity](Grounding.md).

Native integrations can batch a renderer-confirmed segment with
`RecordSharedDialogue(EntryId, SpeakerId, PresentedText, ListenerSessions)`.
The router uses this automatically; no additional starter Blueprint nodes are
needed. All listeners are validated before any history is changed. Replaying
the same live entry with the same text/speaker/listener set acknowledges it
without duplicating history; conflicting replays are rejected. The index is
weak: histories/checkpoints own entries, and unreferenced entries are reclaimed.
Do not rely on IDs as permanent deduplication after all histories release an
entry. The batch is bounded to 256 distinct listeners, 8192 text characters,
and 4096 concurrently retained entries. A failed batch adds no observations.

This is shared **delivered-text storage and provenance**, not shared private
character context or globally shared GPU KV pages. Prompt rendering still
uses each session's heard view. In v0.5, delivered
receipts and heard entries retain a token-verified committed prefix rather than
clearing the whole session cache. See [delivered-turn caching](SharedContextCaching.md)
for native measurements, interruption safety, and remaining live-test boundaries.

## Game-owned floor and stopping rules

The game decides whether a turn may be prepared or played; the model decides
what its selected character says. The current deterministic scheduler checks
readiness/hearing and authoritative-context revision, allows one audible
speaker, waits for delivered-history acknowledgement, and enforces a total
turn limit plus stalled-turn timeout. Directed groups can get one closing
decision for a final question (see [Scene Coordination](SceneCoordination.md));
the legacy round-robin limit stays exact. Player speech or explicit Stop cancels
the active exchange and rejects stale callbacks. It does not force a fixed
dialogue script to completion. Legacy scheduling is still round-robin;
relevance-based selection, semantic repetition detection, model-requested
silence, and NPC-to-NPC cutoffs are not implemented.

An optional **ambient scene plan** could prewrite multiple NPC-only turns later.
Those lines must stay provisional, with dependencies on participant membership
and world/heard-history revisions. A player interruption would invalidate the
unspoken suffix, retain only renderer-confirmed speech, and replan from that
point. Speculative tool actions and future-history commits must never occur.
This mode is not implemented yet. Passing every private character sheet to one
writer also creates an omniscient-information risk; it should not be the default
for interactive NPCs with separate knowledge boundaries.

## Live acceptance checks

- First test two speakers and six turns; then three speakers and three turns.
- Confirm voice/spatial origin and optional MetaHuman face routing follow each
  actor, with no overlapping turns.
- Hold V silently, then speak; confirm the active NPC stops and the player gets
  a reply without the group restarting.
- Ask an NPC what the other said after interrupting: no unspoken suffix should
  be recalled. Check that private sheet facts are not shared except through
  speech the character actually generated and delivered.
- Move an NPC beyond hearing range, destroy/unregister it, or update world
  context during a turn. The group must stop without a late next speaker.
- Test provider error and manual Stop; repeat Start only once the old output
  is stopped. Check Stop Reason for rejected/stalled exchanges.

Native history tests and deterministic scheduler/cancellation checks pass, but
physical microphone, audible handoff quality, scene movement, and MetaHuman
acceptance still need testing in the user's actual scene. The project-specific
demo coordinator is a separate integration; this API lives on the reusable
Conversation Router used in the filmed Blueprint walkthrough. Demo assets have
not been edited automatically.

## Remaining work

Advance PCM preparation and silent synthesis that does not animate/play a future
speaker remain future work. The current integration prepares text only; it does
not prewrite multiple future turns or promise zero-latency handoffs.

The implemented opt-in scope is now **one reply ahead**, first explored by the offline
[lookahead simulation](LookaheadSimulation.md). It uses provisional parent
overlays and one-shot promotion gates; see the live integration above for current
boundaries and testing. The simulation's synthetic timings are not live results.
Whole-scene director choreography is reserved as a possible v1 research mode.
