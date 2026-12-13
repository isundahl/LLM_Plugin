# Next-speaker and Player-floor checks — 2026-10-15

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Local `juniper/v0.5` work; not a published Starter update. Setup and exact rules:
[Scene Coordination](SceneCoordination.md#next-speaker-eligibility-and-spatial-cues).

## Implemented

- Exclude the immediately preceding NPC from both the ordinary responder and
  silence-backup candidates. Conditional current speech takes precedence over
  older delivered input. `Ada -> Player -> Ada` remains valid.
- Keep in-range Player as a next-turn choice during NPC speech. Player has no
  animation catalog. The existing soft interruption path can pre-empt scheduled
  speech; it does not wait for the director to choose Player.
- Derive Player availability from a local controller or explicit attention actor
  and shared hearing range. Do not infer a player from a manager fallback.
- Supply bounded distance/facing data alongside current speech, prior transcript,
  public facts and participant descriptions. No deterministic nearest-NPC or
  keyword-based semantic speaker selection was added.
- Explicitly started NPC exchanges open with an eligible NPC, chosen by the
  model. They cannot immediately yield/end without a line when an opener exists.
- Preserve the default two-second Player grace and optional other-NPC backup.
  Backup release is blocked by held input/pending STT, and actual input discards
  old work. Player leaving shared hearing while waiting requests a new model plan.

Policy is enforced in candidate masks and plan parsing, not just instructions.
The volatile last-speaker field follows the shared transcript prefix for cache
reuse. No model weights, native runtime DLLs or demo assets were changed.

## Final focused checks

Gemma completed 23 selected automation tests; Qwen completed three model/runtime
tests. All 26 completed successfully. These include actual native parent overlay
planning, premature/stale confirmation protection, scene eligibility, public
geometry, Player-floor backup timing/cancellation, group history, interruption,
and real native Pocket/audio-renderer recovery.

| Check | Gemma E2B QAT | Qwen 3.5 4B IQ3 |
| --- | --- | --- |
| Four explicit floor scenarios | 4/4 | 4/4 |
| Absent Player never scheduled | Passed | Passed |
| Current conditional NPC excluded | Passed | Passed |
| Runtime Player floor + interruption/recovery | Passed | Passed |

The four cases are an NPC asking Player's name, an NPC offering a later optional
explanation after asking Player, Player asking Taro about repairs, and explicit
final closure. This is a small integration probe, **not a held-out accuracy
score**. Neither model nominated a silence backup in these final four cases;
None is valid. Backup release timing and ownership are covered by deterministic
router tests; these runs do not prove that a model will nominate the most useful
backup in every live scene.

The final Gemma normal exchange handed off Taro -> Ada -> Player. The Qwen
exchange yielded Ada -> Player. Player activity then cancelled future work and
a new spoken reply was rendered in both. Gemma had three candidates ready before
parent playback ended; Qwen had none in this final short directed fixture because
its selected path yielded early to Player. Zero is not a claim of failed native
lookahead; the native preparation path passed and the earlier integration
baseline exercised Qwen overlap. Do not compare these counts as latency scores.

## Limits and an earlier failure

An earlier Qwen line hit Pocket's eight-second generated-audio safety guard.
The old directed probe accepted any group stop as a boundary, so it incorrectly
called that run mechanically clean. The test now rejects speech/generation
errors as normal completion. The final strict runs passed, but they do **not**
prove that the TTS duration edge case is fixed or qualify all voices/utterances.
The observation is preserved in the small local
`LiveLookahead-qwen-3.5-4b-iq3-turn-policy-guard-observation.json` report.

Generated dialogue still invented inspections/actions in some runs and sometimes
misrepresented character roles. This scheduling fix does not solve grounding.
Real microphone/STT, movement-driven replanning and MetaHuman acceptance still
need manual checks in the showcase. The runtime probe uses an explicit synthetic
attention actor plus injected activity/transcript, not physical speech capture.
No broad latency, minimum hardware, or release-readiness claim is made.

## Reproduce / evidence

Maintainer runner: `Saved/Tools/RunTurnPolicyChecks.ps1`.
Logs: `Saved/Logs/turn-policy-<model>.log`.
Reports: `Saved/Benchmarks/LiveLookahead-<model>-turn-policy-directed.json`
and `PlayerFloorBackup-<model>.json`.

Editor Development and game Shipping compile gates accompany the focused checks;
distribution validation uses one clean Full stage. Tests and local reports are
excluded from customer staging. No commit, push, archive publication or upload
is part of this change.
