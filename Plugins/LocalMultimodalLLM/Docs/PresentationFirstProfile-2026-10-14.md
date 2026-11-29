# Presentation-first director profile — 2026-10-14

## Outcome

The two-stage architecture is computationally promising, but the tested
single-token director harness is **not ready to become the default**. The
explicit-meaning prototype reaches approximately 32–34 ms for presentation and
18–19 ms for routing on the RTX 5090 with the diagnostic persistent CPU pool.
Routing and especially presentation quality fail the promotion gate.

This is a development-only headless experiment. No released coordinator,
Blueprint defaults, scheduler, model weights, native DLLs, or public packages
were changed. No commit, push, or upload was performed.

## Architecture tested

1. Retain system policy, public roster, current states and available assets as
   a stable prefix; append the mutable attributed delivered transcript.
2. Select up to two sparse presentation slots. Each code identifies an actor
   AND an indivisible animation/prerecorded-cue bundle. A no-change selection
   ends this optional stage. No-assets scenes skip it completely.
3. Select the next NPC, player floor or conversation end in a separate model
   question. Include selected presentation meanings as **planned, not yet
   delivered**. A cue owner need not be the next speaker, and the eventual
   primary speaker is allowed to own a presentation bundle.

Each question scores bounded single-token alternatives and feeds the selected
token into the following canonical Gemma user/model turn. This is not an
independent zero-generation heuristic, and one logical presentation stage can
contain two prompt evaluations. Unreal masks only unavailable assets, duplicate
actors and audio-quota violations; it does not replace semantic model choices.

The experimental pair alphabet is capped at 52 entries, sufficient for these
five-NPC/ten-bundle scenes. It is not a general eight-NPC/16-bundle implementation.
The existing production parser still prohibits primary-speaker reactions and
the live scheduler still serializes reaction audio before the next full reply.
This experiment bypasses that parser only in opt-in automation; it does not
implement the intended live overlap or actual-delivery receipts.

## Protocol

Same Starter Gemma QAT weights, all 36 layers on CUDA0, thinking disabled, MTP
disabled. Installed native revision remains `51ce9c11a6f2`. GPU identified by
`nvidia-smi` as NVIDIA GeForce RTX 5090. No concurrent builds/inference were run
during the timed model experiments.

New frozen fixtures contain 16 scenes with Orin, Sana, Vera, Ivo and Cleo:
three/five-person rosters, short attributed histories, direct/role-based/quoted/
deferred addressees, player-owned floor, explicit closure, humor, agreement,
injury, sarcasm and unexpected news. Each run uses three capability profiles,
two roster orders and two fixture sweeps: 192 rows. These are **not 192
independent scenarios**. Fixture SHA256:
`D45DA47FA36552E352FBF055F67587A8C397B86C201B8F64ABB653ECFBA45009`.

Initial process order was tree / compact presentation / compact presentation /
tree, frozen before results. Follow-ups are explicitly non-blind representation
and cache controls on that same unchanged suite, not new holdout evidence.

Optional presentation has authored admissibility sets rather than a mandatory
choreography. Silent reflection is accepted for many ordinary questions. Positive
expressive/audio coverage is tracked separately, so doing nothing cannot be
presented as excellent reaction quality. Mechanical validity is independent of
semantic accuracy. No human review of rendered animations/cue delivery occurred.

## Latency

Warm rows exclude the first catalog-prime row of each capability/roster/order
block. Times include prompt processing, boundary validation and token selection,
not just GPU kernels. Table values are per-run medians/ranges on this machine.

| Method, full capabilities | Presentation | Speaker | Complete plan p50 | Complete plan p95 |
|---|---:|---:|---:|---:|
| Existing hierarchical tree, two controls | not separately instrumented | not separately instrumented | 330–332 ms | 1,298–1,337 ms |
| Compact indirect actor/catalog lookup, two runs | 28–29 ms | 15–16 ms | 43–44 ms | 50–65 ms |
| Explicit meanings + latest-input grounding, two runs | 32–34 ms | 18–19 ms | 49–53 ms | 58–83 ms |
| Same grounded prototype, **normal non-persistent CPU pool** | 88 ms | 46 ms | 133 ms | 147 ms |
| Grounded, bare model-turn answer control, two runs | see raw reports | see raw reports | 52 ms | 56–58 ms |

Grounded silent-only warm plans are 32–35 ms median with the diagnostic pool;
routing-only is 16–18 ms. Without that pool they are 92 ms and 45 ms respectively.
Full-capability catalog-prime rows range 89–168 ms with the pool, 242–324 ms
without it. These are **director cache priming**, not model loading, app startup
or cold GPU startup. Clearing director cache before every compact scene gives
111 ms full-plan median; it does not recover accuracy.

The approximately 50 ms result requires the experimental persistent-pool flag;
it is not a shipped-default performance claim. No STT, TTS, actual audible
onset, animation playback or director-to-character response handoff is included.
Consumer-GPU scaling, long conversations, many simultaneous scenes and memory
peaks were not profiled here.

## Quality: the limiting factor

Repeated runs make the same semantic choices; extra repeats are not extra
independent evidence. Counts below describe one complete run per representation.

| Method | Correct route/floor | Admissible selected actions | Expressive scenes covered | Admissible audio coverage |
|---|---:|---:|---:|---:|
| Existing tree | 152/192 | 30/50 | 8/48 | 0/24 |
| Compact lookup | 101/192 | 43/109 | 14/48 | 2/24 |
| Compact, cache cleared every scene | 100/192 | 48/100 | 20/48 | 4/24 |
| Explicit meanings + grounding | 152/192 | 10/66 | 6/48 | 0/24 |
| Grounded bare-answer control | 126/192 | 26/136 | 16/48 | 10/24 |

For the grounded prototype, routing correctness is 52/64 full-capability,
58/64 silent-only and 42/64 routing-only. Half of each denominator is the
repeat sweep. There are 18 forward/reversed-roster routing disagreements among
96 paired rows. Presentation includes many unwarranted surprise/audio choices;
explicit meanings do not solve that, and bare answers increase audio coverage
while also producing more inappropriate actions. Cue coverage is not success
when the cue's meaning is wrong for the exchange.

The cold control shows that most routing failures persist without inter-scene
cache reuse. This does **not** prove all cached logits are numerically identical
or all future cache transitions correct. It simply rules out cache reuse as a
rescue for this particular failing representation.

The previous small-suite routing result must not be extrapolated to robust
multi-character directing. The new histories and roster permutations expose
player-floor, closure and addressee mistakes in the old tree as well.

## Recommendation

Keep presentation-first and shared-context reuse as the architecture, but do
not promote this 52-way atomic-pair letter harness. The next quality experiment
should reduce representational ambiguity with smaller semantic choices (for
example an indivisible bundle decision followed by its eligible actor), and
separate floor ownership from responder identity when needed. All semantic
choices should still be model-owned. Benchmark any extra evaluations honestly;
more stages may improve quality at a latency cost.

Use a new frozen holdout before promotion, retain mandatory player-floor/end
and harmful-cue cases, and review rendered presentation in real gameplay. The
persistent CPU-pool optimization needs its own normal-runtime integration and
regression gate. Only then integrate cue/animation execution overlapping reply
preparation, cancellation and actual-delivery tracking. None of those steps is
claimed complete by this profile.

## Evidence and validation

Raw JSON reports and frozen protocol are in `Saved/Benchmarks/PresentationFirst`.
UTC report filenames:

- Tree controls: `20261014-064152.json`, `20261014-064406.json`.
- Compact: `20261014-064222.json`, `20261014-064253.json`.
- Cold compact: `20261014-064554.json`.
- Grounded: `20261014-064843.json`, `20261014-064916.json`.
- Bare answer: `20261014-065147.json`, `20261014-065217.json`.
- Normal pool: `20261014-065354.json`.

The small local runner and summarizer are in `Saved/Tools`; no model/project
clones or extra native build trees were created. All ten model runs passed
mechanical gates: valid IDs/assets, audio quota, sparse prototype cap, unchanged
NPC histories and cancellation before executable-plan emission. Semantic failures
remain failures in the report, not hidden by passing automation.

Final Editor Development and Win64 Shipping builds passed. All four focused
scene tests passed: PlanValidation, PresentationFirstInput, RouterLifecycle and
ScoreRemapping; log `Saved/Logs/native-check-20261014-025550.log`. Full distribution
validation passed on the one clean task stage (1,014.4 MB); small validation
log retained at `Saved/Validation/PresentationFirst-20261014-validation.log`.
The task-owned stage was removed after verification. This experiment does not
clear the earlier relationship-evaluator semantic failure or qualify a release.

User-approved, exclusively unlocked LFS scratch cleanup recovered about 25.5
GiB after suppressing only the previously identified read-only project scans.
Objects/history, the existing index lock, canonical models, rollback and
published releases were preserved. Suppression is bounded, not a permanent
Git/client repair; recurring scratch growth still needs a separate diagnosis.
