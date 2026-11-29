# Factored presentation director — 2026-10-14

## Result

There is a meaningful presentation improvement without changing models. The
development-selected **hybrid** chooses an intact animation/cue bundle, then
its eligible owner, for up to two sparse slots. It keeps one combined
NPC/player/end routing question. Canonical actor/asset ordering removes
registration-order code remapping; semantic selection remains model-owned.

The separate floor/identity variant worsened routing, so it is not the selected
path. Literal floor-word/name controls were also inferior on development data.
All variants remain opt-in development code. No released defaults, Blueprint
settings, model weights, native artifacts, Git history or public packages were
changed. No live animation/audio scheduling was integrated.

## Evaluation discipline

The inspected v1 set was used for development; new v2 was frozen before the
factored results. V2 has 16 scenes, three/five NPCs plus Player, new characters
Mara/Finn/Jun/Elio/Tess, short attributed histories, player-owned floor, closure,
quoted/deferred addresses, genuinely ambiguous volunteers, unavailable assets
and a busy participant. Each run expands it by three capability profiles, two
roster orders and two sweeps: 192 rows, **not 192 independent scenes**.

Original strict reaction labels are preserved. Separate, preregistered risk
annotations distinguish potentially reasonable harmless gestures from clearly
contradictory cues. Unclassified non-admissible choices remain awkward/unrated;
they are not counted correct. Alternative responders are accepted only in
annotated open-ended cases. Rendered gesture quality was not human-reviewed.

Frozen SHA256 values:

- v1 fixtures: `D45DA47FA36552E352FBF055F67587A8C397B86C201B8F64ABB653ECFBA45009`
- v1 separate risks: `BEFAE8C1226E8EEFE8BB0B18D4E288DF35F478504A7D8BB69DD044920EFA64D1`
- v2 holdout: `1F24682D2C4A4187F1AD0A2A8B217E1C647F33978C439B640B58AD24F36204F5`
- v2 separate risks: `F44C9C7FA00F29C9640888C543E3D7F9B951E2E9BD2E72324B0A4B8A59DDA8BF`

V2 order was global-pair control / hybrid / hybrid / combined-name control /
global-pair control. No harness, fixture or label tuning followed those results.
A subsequent normal-pool control and timing-only first-reaction counter retained
the same choices. Same Gemma QAT, CUDA0 with 36/36 layers, no thinking or MTP.

## Development results

| Arm | Correct route/floor | Strictly fitting actions | Harmless/ambiguous extras | Harmful cues |
|---|---:|---:|---:|---:|
| Repeated grounded global-pair control | 150/192 | 8/64 | 18 | 4 |
| Factored presentation, separate floor/identity | 133/192 | 60/72 | 9 | 0 |
| Hybrid: factored presentation, combined routing | 180/192 | 60/72 | 9 | 0 |
| Combined character-name control | 172/192 | 56/76 | 16 | 0 |

Hybrid's twelve strict v1 routing errors were all Wait instead of End for the
explicit closing scene. That is a conversation-state mismatch, not twelve
different scenes or twelve wrong named NPCs.

Two initial literal-word controls had a conflicting inherited code-only format
instruction. They are retained but excluded as valid comparisons. Correcting
the contract still produced only 28/192 routes in that separate-floor arm.
Do not attribute that result to general model capability: constrained surface
forms/tokenization and greedy token-trie scoring are representation-dependent,
not calibrated complete-answer likelihoods. The hybrid uses single-token codes.

## Frozen holdout

Counts below describe one run per arm; repeated controls/hybrid matched choices.

| Arm | Exact route | Acceptable route, including annotated alternatives | Fitting actions | Harmless extras | Unrated extras | Harmful cues |
|---|---:|---:|---:|---:|---:|---:|
| Grounded global pairs | 146/192 | 158/192 | 55/111 | 14 | 41 | 1 |
| Hybrid | 160/192 | 164/192 | 52/60 | 4 | 4 | 0 |
| Combined-name control | 153/192 | 165/192 | 62/78 | 12 | 4 | 0 |

Hybrid improves strict action fit from about 50% to 87%; including separately
annotated harmless ambiguity yields 56/60. This is an authored small-suite
assessment, not universal naturalness or safety. It also increases expressive
scene coverage from 17/40 to 20/40 and appropriate audible coverage from 8/20
to 12/20. Doing nothing is not rewarded as positive coverage. Cue ownership is
independent of main-speaker ownership, and an eventual speaker can have a cue.

Routing improves modestly on holdout (82% to 85% acceptable), less than on the
development set. All three capability profiles must remain in the denominator.
Full-capability hybrid routes are 56/64 correct; half of these rows are repeat
sweeps. Forward/reversed-roster routing disagreements fell from 18 to zero in
these runs; this is not proof of universal order invariance in model arithmetic.

Remaining hybrid routing failures, across all 192 rows:

- 8 unwanted NPC replies when the player was asked a question;
- 12 missed replies in the no-presentation fallback;
- 8 Wait-versus-End closure mismatches;
- 0 wrong named NPCs among actual NPC replies, allowing annotated alternatives.

The first two are more important than a harmless pose choice. The closure
mismatch also needs handling, but it does not itself produce unwanted speech.
The original strict floor metrics remain unchanged; this breakdown does not
erase them. The name-based arm has more unwanted speech despite similar overall
acceptable-route accuracy, so the development-selected hybrid remains preferred.

## Latency and readiness

Warmed RTX 5090 measurements, diagnostic persistent CPU pool. Warm excludes only
the first catalog-prime row of each capability/roster/order block. State/asset
changes remain included, even when they invalidate part of the reusable prefix.

| Holdout profile | Hybrid complete-plan p50 | p95 |
|---|---:|---:|
| Full capabilities, three pool runs | 61–83 ms | 139–156 ms |
| Silent-only | 58 ms | 127–152 ms |
| No presentation | 26 ms | 29–41 ms |

Both-listener reaction plans commonly need around 130 ms because bundle and
owner selections add evaluations. A no-change scene is cheaper. Individual
phase medians do not necessarily sum to the complete-plan median. Do not call
the logical presentation stage one forward pass or claim every scene is 50 ms.

Timing-only confirmation records the **first complete bundle+owner selection**
at 49 ms median / 68 ms p95 in 16 warm full-capability reacting rows; silent-only
is 46 ms median / 66 ms p95 in 13 reacting rows. This is a potential readiness
point, **not an emitted partial-plan event or actual playback onset**. The current
test still emits the full plan at completion. Starting presentation at this
point while later planning/reply generation continues is a future integration.

Without the diagnostic persistent pool, full-plan median is 177 ms / p95 401 ms;
silent-only is 172 ms and no-presentation 72 ms. The pool is not a shipped
default. A normal-runtime pool integration and regression gate remains required
before advertising the optimized numbers. No STT, TTS, director-to-character
handoff, rendered animations, actual audio onset, memory peaks or consumer-GPU
scaling is included.

## Next step

Retain the improved presentation decomposition and canonical ordering. Focus
the next reliability experiment on player-floor ownership and on making the
no-assets routing path behave consistently; use another fresh holdout before
promotion. A small model-owned permission/intent check or explicit NPC dialogue
act metadata is worth testing. Do not infer player ownership with an Unreal
keyword rule or silently force a deterministic semantic responder.

The user's proposed ranking can be explored separately: current/previous
animation, legal transitions and objective proximity are useful input facts and
eligibility constraints. Keyword-based semantic ordering is not implemented
here. Test any ranking with order controls; position bias could otherwise hide
classification problems. Irrelevant/unavailable assets should be excluded, but
the model should retain the final semantic choice.

Then integrate early validated presentation, response overlap, cancellation and
actual-delivery receipts. None of that is claimed live-tested by this work.

## Evidence and checks

Raw reports, fixtures and protocol are in `Saved/Benchmarks/PresentationFirst`;
runner/summarizer in `Saved/Tools`. UTC reports from this pass:

- Development controls/factored: `20261014-154842`, `154917`, `154953`, `155023`.
- Invalid format controls: `155623`, `155659`; corrected separate-word: `160152`.
- Development hybrid/name: `160537`, `160615`.
- V2 controls/hybrid/name: `160827`, `160902`, `160938`, `161017`, `161046`.
- V2 normal-pool: `161247`; first-readiness confirmation: `162859`.

Each name has `.json` suffix. Model runs passed mechanical gates: only available
unique atomic assets/actors, audio quota, at most two reacting actors, unchanged
NPC histories and cancellation before executable-plan emission. Semantic errors
remain reported separately. Canonical ordering and original authored index
mapping passed the focused input unit test. No model/native copies were made.
The existing relationship-evaluator failure is not cleared by these checks.

Final Editor Development and Win64 Shipping builds passed. The four focused
scene tests passed, including canonical ordering and original-index mapping;
log `Saved/Logs/native-check-20261014-122514.log`. Full distribution validation
passed on the one task-owned clean stage. Its small log is retained at
`Saved/Validation/FactoredDirector-20261014-validation.log`; the byte-verified
stage was removed after success. This is not a release qualification or a
clean-machine live gameplay/audio test.

The previously approved cleanup recovered 14.82 GiB of exclusively unlocked
old LFS scratch at task start. A bounded helper suppressed only the exact
approved read-only scans during testing. Objects/history, the existing index
lock, native rollback, model weights and published archives were preserved.
The recurring Git/client scratch issue is not permanently fixed by this work.
