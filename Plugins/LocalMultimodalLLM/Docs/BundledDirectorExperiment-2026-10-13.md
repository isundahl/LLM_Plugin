# Atomic animation/cue director experiment

Development-only experiment on 2026-10-13 (America/New_York). No production
default, model weights, native DLLs, Blueprint surface or playback scheduling
was changed. This does not implement the concurrent live-scene pipeline.

## Contract and test design

The model chooses a primary responder / Player floor / End and optional listener
actions. Each authored action is an indivisible animation/cue bundle: nod
silently and nod+uh-huh are separate choices. No change is always available.
With no presentation capabilities, the experiment generates only routing.

Gemma E2B, canonical no-think framing, CUDA0 / RTX 5090, installed native build,
and the diagnostic persistent CPU pool were used throughout. No MTP. Sixteen
new authored scenes, three or five NPCs, two roster orders, and three capability
profiles produce 96 paired rows per run, not 96 independent scenarios.

Fixtures were frozen before the first run with SHA-256
`E7C9E1BF3F4B97DDE61DE30525869D6393CBCEAA8E74591063F1A13B62994292`.
They include role/direct/deferred/quoted addresses, player floor, farewell,
absurd humor, sincere agreement, bereavement, sarcastic bad news, and surprise.
All scenarios have single-line delivered input; long changing conversations,
private knowledge, per-character unique asset palettes and eight-NPC scenes
are not covered. Animations/audio are definitions, not actual playback assets.

The initial tree/compact/compact/tree pass used fresh fixtures. After inspecting
it, two representation ablations were added and explicitly labeled NON-BLIND:
named fields in the assistant prefix, then proper cached Gemma user/model turns
per field with quoted latest input. No fixture labels or semantic decision
rules were tuned. Both ablations ran twice, each followed by a baseline control.
Every result, including failures, is retained; no candidate was promoted.

## Routing and whole-plan latency

Ranges below cover repeated runs. Each capability has 32 rows per run.
"Complete" means an executable plan with correct routing; an invalid audio
plan counts wrong even if its first routing code was correct. The first code
can be reconstructed separately from raw output and roster order.

| Method | Full: complete / first route | Full median / p95 | Silent-only: complete / median | Routing-only: complete / median |
| --- | --- | --- | --- | --- |
| Existing hierarchical scorer (four controls) | 32/32 / 32/32 | 333–346 / 1299–1408 ms | 32/32 / 230–241 ms | 32/32 / 105–113 ms |
| Short flat code sequence | 19/32 / 21/32 | 119–121 / 144–151 ms | 12/32 / 82–83 ms | 18/32 / 26–28 ms |
| Named-field cached prefix (non-blind) | 21/32 / 28/32 | 241–247 / 270–277 ms | 31/32 / 154–155 ms | 32/32 / 32 ms |
| Proper cached chat fields (non-blind) | 28/32 / 30/32 | 249–262 / 313–333 ms | 31/32 / 152–153 ms | 31/32 / 33 ms |

The proper chat-field arm selected the correct initial route on 94/96 rows;
90/96 had an executable correctly routed complete plan. Both repeated runs
had the same decisions. Its remaining routing error is Player floor (one order
in routing/silent profiles and both orders in the full profile). Two full
plans exceeded the one-cue audio cap and were rejected, not silently repaired.

Headless plan latency includes all decision work, not model load, STT, actual
reply generation, TTS, rendered animation, or first audible response. The
aggregate ~138–144 ms chat-field median mixes three different capability
profiles; it is NOT the full-featured director cost. No early routing code was
executed while the remaining plan was being generated.

## Reaction admissibility and coverage

These metrics cover all 96 rows per run, including silent/routing profiles.
The repeated runs produced identical semantic counts.

| Method | Authored-admissible selected actions | Strict quiet-control rows with changes (40 rows) | Expressive rows covered (24) | Expressive full rows with an admissible cue (12) |
| --- | ---: | ---: | ---: | ---: |
| Existing scorer | 5/15 | 2 | 4 | 2 |
| Flat code sequence | 23/59 | 27 | 16 | 5 |
| Named fields | 29/100 | 23 | 11 | 0 |
| Proper chat fields | 49/86 | 20 | 20 | 4 |

Optional reactions have admissible sets, not one mandatory choreography.
Coverage is not a requirement to always react. The strict quiet controls
classify ordinary questions as requiring no new presentation; they therefore
penalize even a generic thoughtful pose. Those are authored evaluation targets,
not proof that every such pose would look inappropriate in a real scene.
Bad-news/amusement/assent mismatches need separate live or blinded human
review. Do not equate these counts with a general model accuracy percentage.
Invalid plans are counted as invalid, not omitted from routing denominators;
selected-action metrics necessarily describe executable plans only.

## Interpretation and next experiment

- Keep animation and optional cue combined. The existing reaction definition
  already supports Montage+Audio, and all experimental outputs resolve to one
  authored bundle. No separate animation/voice guesses are introduced.
- A terse vector alone is not a safe optimization. Explicit field semantics
  and correct chat framing materially change the result.
- Context reuse is not exhausted: a cached sequence of small model questions
  has much lower tails than repeatedly rebuilding full decision prompts, and
  the no-assets named-field fallback reached 32/32 at ~32 ms here. That is a
  promising small-suite result, not a release guarantee or a blind comparison.
- Preserve the reliable routing baseline while improving presentation. An
  appropriate next arm selects the optional audible bundle scene-wide (actor
  AND combined action), then selects remaining silent listener actions. This
  avoids accidental multi-cue nominations and roster-first audio allocation;
  all semantic choices remain model-owned. It has NOT been implemented here.
- Calibration needs a new frozen suite plus human review of presentation;
  the inspected fixtures must not become a claimed blind promotion gate.
- Live execution must eventually overlap cues/animations with main response
  preparation and handle interruption/actual delivery receipts. Current
  production audio-before-generation scheduling remains unchanged by this
  offline test. Anticipatory next-turn planning is also not implemented here.

## Evidence, checks and storage

Reports in `Saved/Benchmarks/DirectorBundles` (UTC filename timestamps):
`20261014-030515`, `030547`, `030617`, `030707`, `031256`, `031331`, `031420`,
`031708`, `031743`, `031831`, each `.json`. The local protocol, frozen fixtures
and runner are retained under `Saved` and are not shipped.

All experimental variants are opt-in development automation code. Cancellation
and unchanged NPC history checks passed in every benchmark. Final Editor and
Shipping builds passed. Full distribution validation passed on the one clean
task stage (1,014.4 MB); its small log is retained under
`Saved/Validation/BundledDirector-20261013-validation.log`. The temporary stage
was removed after verification. This audit does not clear the earlier
relationship-evaluator semantic failure or constitute release qualification.

The user-approved cleanup removed ~70.2 GiB of old, exclusively unlocked LFS
scratch after stopping only identified read-only project diff scans and their
verified filter children. Git objects/history, index.lock, models, native
rollback and published releases were preserved. The app repeatedly respawned
the scans; a bounded task-local helper suppressed only that exact approved
pattern during testing. This is not a permanent Git/client fix. No full model
or project copies were made, and no Git commit, push or upload was performed.
