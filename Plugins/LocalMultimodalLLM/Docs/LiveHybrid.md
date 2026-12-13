# Live presentation-first scene decisions

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

This integrates the selected [factored hybrid](FactoredDirectorProfile-2026-10-14.md)
into `juniper/v0.5`. It does not publish a new Starter package or enable groups
in existing projects automatically. The background creative director and new
personal-memory extraction remain separate offline prototypes.

## Default inside an opt-in directed group

Keep the existing router/character setup. Enable **Use Scene Coordinator** and
**Use Group Reply Lookahead**, then start an explicit group/topic. No new node
or checkbox is required for the hybrid itself.

For Gemma 4 and at most 25 distinct available animation/cue bundles:

1. Select an intact bundle and its eligible actor, for up to two sparse slots.
   Silent and audible versions remain separate authored alternatives. Skip this
   phase when there are no assets. The current/just-speaking NPC is not a
   listener-reaction owner. A future main speaker can own a handoff cue.
2. Independently select an eligible next NPC, Player, or End using the same
   loaded model. Selected cues are described as planned, not already delivered.
3. If Player owns the floor, optionally select a silence-contingent backup.

This uses bounded single-token codes and canonical actor/catalog order, not the
inferior large actor/action-pair alphabet or literal-name experimental controls.
There may be several model evaluations; it is not one forward pass. Semantic
choices remain model-owned. Unreal masks unavailable choices and validates IDs,
identities/revisions, uniqueness, audio quota and complete audio ordering.

Other architectures or more than 25 distinct bundles retain the existing general
model-owned coordinator, chosen before any semantic decisions. No authored assets
are truncated. Non-Shipping diagnostics can force that older path with
`-LocalLLMSceneLegacyCoordinator`. Optional experimental representation flags
remain for maintainers; they are not customer setup requirements.

## Conditional planning and handoff

The same hybrid handles ordinary delivered input and a verified conditional
parent. It receives the full delivered transcript, a separately identified
current NPC draft, public facts/profiles, state/available actions, Player
availability, and coarse facing/distance cues. It sees no other NPC's private
sheet. The latest-input reminder uses the conditional line when one exists,
not the older delivered line.

Reaction choices and future replies remain held until parent delivery is
confirmed. Player input, failed/stale parent confirmation, membership/context
changes and Stop still invalidate speculative work. The hybrid's control output
never enters NPC speech or committed history.

At the handoff, silent gestures can start and audible cues play serially. After
each playback-confirmed cue completion, the router requires an **80 ms
non-blocking gap** before another cue or the full reply can start. A ready reply
stays held; inference is not delayed merely to enforce the audio gap. The check
is in the speech-start path as well as cue sequencing. Tick resumes eligible work
without sleeping the game thread; Stop/interruption resets the gate. A failed
cue cannot be treated as fully heard simply because a timer expired.

The first cue is not given an extra gap before starting. A Player response window
still begins after the audible cues. There is no speculative PCM/TTS buffering
in this change. An audible cue remains an unconfirmed dependency: lookahead can
plan it, but prepares the following reply only after the cue's actual delivery.
Do not interpret the release gate as an implementation of pre-synthesized audio.

## Validation, October 17

- Editor Development and Win64 Shipping compile/link passed.
- The corrected focused suite passed 22 tests, including actual native Gemma,
  Pocket PCM/audio-renderer consumption, conditional-parent confirmation,
  interruption/recovery, player floors, eligibility and scene lifecycle.
- The directed live fixture observed three future replies ready before their
  parent's first PCM; interruption discarded the future slot and new foreground
  audio recovered. This is useful early readiness, not zero end-to-end latency.
- The three/five-NPC native catalog probe passed mechanical validation and
  return to character roleplay. It is not a new held-out semantic benchmark.
- The four-case floor probe selected the expected floor in 3/4 cases. An explicit
  farewell selected Wait rather than End, as in earlier experiments. No optional
  backup was nominated in that small run. Semantic reliability remains imperfect.

The first suite attempt hit an array-alias assertion in the new duplicate-entry
test fixture, not the live audio path. The fixture was corrected and the whole
focused suite rerun successfully; the initial log is retained.

Another Unreal project and a build were active during some checks. These are
functional integration results, not clean latency measurements. No physical
microphone/STT, rendered MetaHuman/montage, actual prerecorded-cue listening,
or clean-machine packaged-play acceptance is claimed. Test those in the demo.

Local helper: `Saved/Tools/RunLiveHybridChecks.ps1` (also `-CatalogOnly`). Logs:
`Saved/Logs/live-hybrid-{checks,catalog,build,shipping}.log`. Small original
reports were preserved in `Saved/Benchmarks/LiveHybrid-2026-10-17`; current raw
reports retain the usual `LiveLookahead` / `PlayerFloorBackup` filenames.

## Longer rehearsal and future ambient conversation buffers

The subsequent [bounded text-buffer milestone](SceneBuffers.md) implements up
to six conditional future entries for one group, stopping at player/reaction
boundaries. The broader multi-scene/PCM design below is **not implemented**.

A useful next design would separate rehearsal from playback:

- Each scene owns a bounded speculative branch: participant identities, topic,
  world/character revisions, turn choices/reactions, text and optionally PCM.
  Drafted lines condition later drafts but are never labelled actually heard.
- One loaded model prepares scene chunks serially in spare worker time. Player
  conversation takes priority and cancels/deprioritizes ambient preparation.
  Multiple ready scene audio queues can then play concurrently without multiple
  loaded LLMs. Shared Pocket synthesis remains serialized even when playback is not.
- Playback commits only renderer-confirmed delivery. Player intervention,
  departed participants or changed facts invalidate the unplayed tail. Never
  assume that completing a buffered script changes authoritative game state.
- Enforce exclusive participant ownership, maximum turns/buffered seconds and
  total PCM/snapshot memory. Avoid keeping a full KV snapshot for every future
  turn or generating indefinitely far ahead. Reuse canonical weights/artifacts.

For scale, 24 kHz mono 16-bit PCM is about 48,000 bytes/second: one minute is
2.88 MB of raw audio, excluding runtime/face buffers and character KV snapshots.
Context snapshots can cost much more than audio. A whole *bounded* ambient scene
can be rehearsed when stable; a short rolling horizon is safer for interactive
groups. Implement the queue/receipt/scheduling layer before advertising multiple
simultaneous conversations or long prewritten scenes.
