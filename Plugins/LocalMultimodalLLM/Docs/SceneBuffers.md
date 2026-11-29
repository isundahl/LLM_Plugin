# Bounded text-only scene rehearsal

Copyright 2026 Ian Sundahl, Volley Studios. Licensed under Apache 2.0.

Development `juniper/v0.5` only, not in the published v0.3 download.

## Setup

Use the existing router, character sheets, voices and routed push-to-talk. On
the router enable **Use Scene Coordinator** and **Use Group Reply Lookahead**,
then set advanced **Group Buffered Turns** to `6` (range `1..6`). Start the
existing explicit group with a topic and total turn limit. `1` is the unchanged
one-reply-ahead default. No new starter Blueprint nodes or separate model are
required. The first group line is generated normally; rehearsal begins once its
complete validated text exists. It need not wait for the first PCM sample.

One router owns one active group and one bounded branch. The model chooses
speakers; rehearsal is not a deterministic round-robin script. It stops at a
Player/End choice or **any authored reaction**, retaining that handoff plan but
not pretending the reaction occurred. The existing live path executes that
boundary, including the player grace period/backup and audible-cue gap. A scene
with frequent reactions may therefore get less than six lines of lookahead.
The remaining group turn limit also bounds the horizon.

## Delivery, not generation, creates history

- Rehearsal uses temporary text/profile-only sessions and the same loaded model.
  The original profiles, committed histories and compacted memories are the
  baseline. Prior drafts are separately quoted as conditional future input,
  never appended to actual delivered transcript or game facts.
- Each background command prepares one decision/reply, then returns to the
  worker queue so foreground work can run. Actual player speech cancels owned
  background requests; this is not concurrent LLM inference.
- The native branch retains its generated text/plans and sequential adoption
  cursor. The router cannot inject an arbitrary replacement line through this
  path. Exact parent generation/session/actor/text and the expected next actor
  are checked before adoption; replay/out-of-order adoption is rejected.
- Only one adopted reply owns a native pending-presentation checkpoint. It
  still cannot speak or commit until its exact parent has a full renderer
  receipt and listeners have received that real observation. Repeated NPCs can
  return later without keeping a pending checkpoint for every future turn.
- Stop, actual player speech, changed context/eligibility/catalog, stale parent,
  departure, or material movement invalidate unplayed work. Current lookahead
  still checks live coarse geometry; across the longer branch a participant
  moving over 50 cm or turning roughly 18 degrees from its captured transform
  also invalidates the cached continuation. Small camera jitter is not a new
  semantic event. Existing member/hearing/context checks remain in effect.
- Only confirmed segments of an interrupted line survive. No word count is
  guessed from a timer. Late background continuations/callbacks cannot revive a
  retired branch. A queue fix preserves cancellation when foreground Cancel
  overtakes an unstarted background job.

This does **not** promote every spoken claim to authoritative truth or enable
the offline creative-director/memory-extraction prototype. Allowed personal
canon still needs its own validation/delivery integration; this rehearsal path
rejects enabled character-canon proposals and registered tools.

## Memory and performance bounds

At most six future entries, 2,048 characters per generated line and 128K
characters of baseline history/compacted-memory text across participants are
accepted. Authored profiles are additional baseline data, not newly generated
facts. Scratch sessions are removed after each turn. No model weights are
copied, and there is no retained per-future-turn KV snapshot, PCM, facial data or
audio queue. Ordinary live-session KV caches still exist. This favors bounded
storage over maximum rehearsal cache reuse; it does not promise zero latency.

Synthesis and face playback still begin at the real handoff. Future PCM/TTS
prebuffering and multiple independent simultaneous scenes are **not implemented**.
Those need separate audio budgets, global NPC ownership and priority scheduling.
Never start several routers expecting them to share this one native branch.

## Maintainer validation

`LocalMultimodalLLM.Presentation.NativeSceneBuffer` uses actual Gemma to check
multi-turn rehearsal, unchanged live histories, repeated-actor adoption, exact
parent receipts, ordering, cancellation and late-continuation rejection.

The existing `LocalMultimodalLLM.Live.GroupLookahead` fixture accepts
`-LocalLLMLiveBuffer -LocalLLMLiveDirected` to exercise the live router, native
worker, Pocket synthesis and audio-renderer receipts with a six-turn horizon.
It injects sample activity and canonical player text: **not** physical mic/STT,
MetaHuman/montage acceptance, subjective listening or a clean-machine package.

Local helpers: `Saved/Tools/RunSceneBufferChecks.ps1`, `-NativeOnly`, and
`-BufferedLive`. Results are small logs/reports under `Saved`, not a second
model/runtime tree. Functional test success does not prove semantic grounding:
small models can still choose weak replies or invent unsupported details.

### October 17 observations

- Native Gemma prepared all six future lines with unchanged live histories;
  ordering, exact-parent confirmation, repeated-NPC adoption and cancellation
  checks passed.
- The live three-NPC fixture filled three future entries for its four-turn
  exchange and actually released entries **0, 1 and 2 of the same branch**.
  All four turns completed. Sustained simulated player activity discarded the
  next branch and a fresh foreground reply played successfully.
- A returning NPC's last audio callback could initially block preparation. Tick
  now retries while the current parent speaks rather than silently regenerating
  that turn at handoff. A dedicated assertion distinguishes real later-entry
  reuse from repeatedly preparing only entry zero of new branches.
- Editor Development and Win64 Shipping compile/link passed. The focused suite
  covers existing scene, interruption, shared-history and native lookahead paths.
- The first fixture put Player outside hearing range during recovery; this was
  corrected. Another run correctly failed closed when Pocket exceeded its
  existing eight-second per-segment audio ceiling. The final buffered fixture
  uses 64-character queued segments instead of 96; production safety limits and
  defaults were not loosened. Earlier logs/reports are retained locally.

These are functional checks, not clean latency/quality measurements. A compiler
was active during some audio checks. Still run the actual demo with physical
microphone/STT, authored reactions, movement, MetaHuman face/body animation and
representative hardware before release. Long or malformed TTS output can still
hit its existing duration guard and will discard dependent dialogue.
