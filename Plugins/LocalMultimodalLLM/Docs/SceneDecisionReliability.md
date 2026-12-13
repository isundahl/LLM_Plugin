# Scene decision reliability pass (v0.5 development)

**Corrected follow-up:** [fresh method comparison](SceneFairPass-2026-10-13.md)
records a canonical Gemma 4 framing repair and an opt-in persistent CPU pool
control. The joint JSON prototype does not yet replace production scoring.

**2026-10-13 audit:** see [model/runtime benchmark audit](SceneModelAudit-2026-10-13.md).
The 33/44 results are specific to forced-letter scene scoring, not a general
model ranking. Whole-scene latency combines many model evaluations; Ling's
recurrent state currently falls back to full prompt resets. No MTP decoding is
executed by this path. New reports expose evaluation/reset/token counters and a
renamed-character control, and explicitly mark the reserved split as non-blind.

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

This changes only the opt-in scene coordinator. It does not change the Starter
model, ordinary v0.3 routing, native binaries, or release status.

## Implemented

- Separate model decisions for floor (NPC reply / player turn / end) and the
  responding NPC. Speaker identity in input is not treated as addressee.
- Repeat the latest attributed delivered utterance near the current question,
  retaining the full bounded public scene ahead of it for context/cache reuse.
- Map floor, responder, action-nomination and audio-arbitration scores from
  forward and reversed option labels back to candidate identity.
  A disagreement adds one rotated-order model evaluation. Aggregate the model's
  normalized scores; this is not calibrated confidence or a UE semantic rule.
- Ask the model whether a new reaction is warranted before selecting an action.
  Attentive idle is already listening; it need not turn every question into a nod.
- Nominate reactions for all listeners before spending any audible slot. The
  model arbitrates across those nominations, can choose no clip, and chooses
  order for up to two clips. Unapproved audible nominations do not execute.
- Skip model work only when there is literally one executable option. No
  heuristic name matching, sentiment classifier, or fixed responder fallback.

The existing revision/cancellation gates, public/private context boundary,
owned montage/audio controls, and heard-only history receipts remain in force.
Every model pass checks cancellation. Decisions stay outside character memory.
This still runs at delivered-turn boundaries, not once per rendered frame.

## Benchmark

`LocalMultimodalLLM.Native.SceneReliability` is opt-in:

```text
-LocalLLMRunSceneReliability
-LocalLLMSceneModel=gemma-4-e2b-it-qat
-LocalLLMSceneLabel=your-run-label
-LocalLLMDiagnosticBackend=cuda
```

It reports 22 clear floor/responder situations in forward and reversed rosters
(44 choices): direct address, public expertise, older/quoted addresses, player
questions, deferred turns, and closure. Twelve situations are development cases;
ten are initially reserved validation cases. They are a small authored suite,
not a blind external benchmark or proof of generalization. Once results are
reviewed, future qualifications need fresh fixtures rather than claiming these
remain unseen. Four extra positive reaction probes have no unique gold speaker
and are excluded from floor accuracy. They exercise one/two-clip budgets and
record actual selected action IDs.

Reports under `Saved/Benchmarks/SceneReliability` include accuracy, reserved-case
accuracy, roster-order disagreements, reaction changes in ordinary-information
cases, median/p95 request time, and per-case choices. A structural automation
pass means valid plans, cancellation and unchanged NPC histories; it does NOT
mean the reported semantic choices were correct. No gold answer is supplied
to the model. Positive reaction quality still needs human review and audible
acceptance. Current timing includes multiple bounded model evaluations but no
rendered scene, microphone, montage, TTS, or frame contention.

## Pre-upgrade local model checks (historical)

The user's installed files were inspected read-only using
`Scripts/InspectSceneModelMetadata.ps1` at project root. Local experimental
manifests were added without changing the stale MiniCPM5 profile or Starter default.

- `MiniCPM-V-4_7-1B-Q4_K_M.gguf`: metadata architecture `qwen35`, 25 blocks;
  local ID `minicpm-v4-7-1b-q4-k-m`. It is not the MiniCPM5 file referenced by
  the old manifest. Text-only testing disables projector loading.
- `Ling-3.0-tiny-IQ4_XS.gguf`: metadata architecture `bailingmoe3`, 24 blocks;
  local ID `ling-3-tiny-iq4-xs`. Text-only testing does not enable MTP.

Both failed native loading with the then-bundled b9993 runtime: MiniCPM reported
missing `blk.24.attn_norm.weight`; Ling reports unknown `bailingmoe3` architecture.
These are compatibility failures, not accuracy/memory/latency results. Do not
rename weights, edit their metadata, or count them as usable simply because
manifest discovery says Ready. Model-specific chat/no-think behavior cannot be
qualified until native loading works.

A separately validated llama.cpp upgrade must replace the entire matching
headers/import-libraries/CPU/Vulkan/CUDA/mtmd set and retest Gemma, packaging,
speech, templates and memory before these profiles are compared or distributed.
No new model weights or runtime upgrade were downloaded in that pass.
The later matching-runtime rebuild and replacement MiniCPM5 2.6B checks are
recorded in [Native runtime update](NativeRuntimeUpdate-2026-10-12.md), including
the observed Gemma latency regression and the remaining release gate.

## Local results, 2026-10-12

The same frozen 44 floor decisions were compared on CUDA on the local RTX 5090.
The two extra emotional scenes are reported separately, not counted as correct
answers to a subjective responder question. Table timings use only those matched
44 cases; positive probes add extra nomination/arbitration work and reach about
662 ms in the final Gemma run.

| Policy/model | Correct floor | Reserved cases | Roster disagreements | Ordinary cases with a reaction | Median / p95 request |
| --- | ---: | ---: | ---: | ---: | ---: |
| Original Gemma policy | 26/44 | 8/20 | 2 | 21 | 163 / 209 ms |
| Order-checked flat Gemma | 38/44 | 14/20 | 2 | 17 | 206 / 253 ms |
| Final hierarchical/gated Gemma | 40/44 | 20/20 | 0 | 2 | 223 / 267 ms |
| Final tree, Qwen 3.5 4B IQ3 | 37/44 | 17/20 | 1 | 0 | 860 / 955 ms |

Final Gemma selects Nia's laugh and Mira's gasp in two reversed-roster positive
probes, but selects no reaction in their forward-roster counterparts. Those runs
have different audio budgets (two versus one), so they do not isolate reaction
order bias. Qwen selects no reactions in these probes. Reaction quality remains
inconsistent; budget correctness is not proof of natural presentation.

Gemma still mishandles an older pending address followed by a fresh player
question, and an NPC explicitly yielding the floor to Player. These four wrong
choices remain failures; they were not relabeled or replaced with UE heuristics.
The accuracy improvement costs extra model work. This small suite does not
justify default activation or a general model-quality claim.

Editor and Shipping builds, and final scene-quality checks for Gemma and Qwen,
pass. The accuracy numbers remain independent of these mechanical/build results.
The full regression reports 44 successful tests and one failure:
`Native.MiniCPM5TextSmoke` requires the old, absent `MiniCPM5-1B-Q4_K_M.gguf`.
That existing test was left intact; its failure was not hidden by skipping it.
MiniCPM-V/Ling compatibility attempts failed separately as described above.
Scene plan/score remapping, cancellation, private-history isolation and committed
cache tests pass. No live audible/montage or packaged-scene acceptance is claimed.

## Next live gate

Use three ready NPC actors, one router, and an explicit six-turn group. Enable
Use Scene Coordinator; test empty reaction catalogs first. Then author one
silent nod and one short compatible laugh/gasp SoundWave action. Verify correct
responder and spatial voice, no automatic action from unplayed text, audio
budget, silent key press versus actual interruption, Stop, and actor loss.
No demo assets or character Blueprints were modified automatically. Native
decision tests are not a substitute for this scene/audio test.
