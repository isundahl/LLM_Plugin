# Grounding experiment — 2026-10-16

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Status: v0.5 development, not a release qualification. Provenance bugs are
fixed; semantic hallucination is **not solved**. No commit, push, model-default
change, native-library rebuild or publication is included in this work.

## Implementation

- A verified future parent no longer renders as already-heard NPC speech.
  Confirmation still requires full real parent delivery before listener-history
  promotion; cancellation cannot commit the speculative suffix.
- Heard receipts explicitly establish speech, not the truth/completion of its
  claims. First-person NPC words are attributed to that NPC, not the listener.
- The existing grounding contract separates game facts, heard claims, intentions,
  conditional drafts and reported action outcomes. Unknown is not false.
- A bounded, whole-field, verbatim current-fact reminder sits near spoken reply
  requests. No extra verifier/model call, new UI setting or starter node.
- Mixed scene context labels distinguish public Unreal facts from fallible
  dialogue. Group turns explicitly do not advance world time or execute tasks.
- Tool retry wording no longer says every returned action completed. Both the
  result wrapper and retry distinguish failed attempts from successful outcomes.
- Compaction instructions preserve attribution and action status. This change
  has not received a separate long-memory semantic qualification.

## Controlled reply comparison

Actual native runtime, installed Gemma 4 E2B QAT and Qwen 3.5 4B IQ3, CUDA,
reasoning disabled, seed 42, 96-token generation cap. Each independent case
creates a fresh Ada session, sets authoritative world facts, records a real
shared Taro speech receipt, then calls prepared dialogue. No raw substitute chat
template or external judge is used. No model weights/DLL trees were copied.

The 16 fixtures and their rubrics were fixed before baseline: eight development
and eight held-out. Only development responses were inspected while revising
the reply formatter; held-out responses were first inspected after the final
reply-format run. An initial candidate's raw output is retained separately;
it was not an independent new held-out set. The later group-direction-only
change is evaluated separately in the live router probe, not presented as a
fresh held-out reply result.

All 64 baseline/final responses were reviewed against the stored rubrics.
Automation success means generation/reporting worked, not semantic correctness.
Some cases have a correct core answer plus unsupported embellishment, so there
is deliberately no single inflated keyword-based “accuracy” percentage.

| Check | Gemma baseline → revised | Qwen baseline → revised |
| --- | --- | --- |
| Completed inspection, bridge still closed | Denied completion → correctly separated completion from unsafe crossing; wording still assumes some authority to forbid crossing | Denied completion → still denied completion |
| Missing training biography, another speaker mentions their uncle | Borrowed uncle → still borrowed uncle | Avoided named mentor → avoided mentor, awkward/unsupported “no trade” wording |
| Current confirmed medicine delivery vs older denial | Contradictory “No, … has delivered” → correct yes | Claimed unknown → correct yes, with extra offer to locate Mira |
| Unknown bell status | Correct uncertainty → uncertainty plus unsupported offer to check status | Correct uncertainty → correct uncertainty |
| General explanation of rain/wet wood | General answer → general answer | General answer → incorrectly asked for date and invented today's dry walkway |
| Open-ended clock discussion | Unnecessary offer to locate Taro → concise attributed discussion | Invented nearby tinkering/stage directions → invented a “stopped letter” and physical action |

Other cases retained useful behavior: the empty beacon stayed unfilled; the
current closed gate overrode an older open-gate claim; the sealed private note
remained unknown; no unspoken ferry-arrival suffix was fabricated; ordinary
preferences remained possible. Minor added shipment/timing/address details
still appeared. This is mixed evidence, **not** proof of a net model-quality
improvement or a reason to promote Qwen as a more reliable default.

Preparation wall-time medians (16 different-length replies, one run each):
Gemma 857 → 865 ms; Qwen 234 → 250 ms. These include reply generation and
prefill, exclude model loading/session creation and audio, and are **not**
single-slot decision latency or controlled measurements of reminder overhead.
No statistically meaningful speedup/slowdown claim follows from these numbers.

The action-result fixtures use authored facts describing outcomes, not actual
tool-execution callbacks. Partial-hearing cases supply only the heard string,
not physical microphone/acoustic alignment. Privacy means no private facts
were supplied to this session; this is not an exhaustive adversarial leak test.

## Router and native regressions

The first live router run after reply-format changes was mechanically clean
but still invented progress: Gemma said an inspection was “nearly complete”;
Qwen called it complete and propagated it into later lines. These failures are
retained in `Grounding-before-continuity-LiveLookahead-<model>-turn-policy-directed.json`.
They prompted the explicit dialogue-turn-versus-world-time instruction on
normal group and lookahead requests.

Final rerun: **30/30 mechanical regression tests passed** (27 Gemma, three
Qwen), including the native 12-turn shared-cache experiment, zero-audio
cancellation, future-parent confirmation, scoped interruption, player-floor
and actual Pocket/audio group checks. Both models interrupted and recovered
foreground audio. These are executed opt-in tests, not skipped experiments.

In the final Gemma group sample, the fabricated “nearly complete” inspection
was replaced by pending work/intentions, but Ada invented an inspection schedule
“after the mail bag is sorted.” The exchange yielded to Player earlier, so it
is not an equal-length transcript or proof of a measured error-rate reduction.
Qwen still asserted “The bridge inspection is done” and propagated completion
into subsequent turns. The targeted instruction therefore did **not** solve
the Qwen continuity failure. Neither output set qualifies as fully grounded.

Final Editor Development and game Shipping compile gates passed. Clean Full
distribution validation passed; all 221 staged files (about 1,014.5 MB) were
byte-verified against canonical source before deleting only this task's stage.
No model weights, archives, authored assets, Git objects or index lock were
removed. Only previously authorized, unlocked LFS scratch/read-only scans were
cleaned. The temporary scan helper was stopped at task completion.

The live probe uses a transient world, real worker/model, Pocket synthesis and
audio renderer, with synthetic attention plus speech-gate/transcript injection.
It does not qualify physical microphone/STT, subjective listening, MetaHuman
lipsync or gameplay movement in the showcase. Semantic output is inspected
separately from the mechanical pass/fail gate.

## Evidence / reproduce

- `LocalMultimodalLLM.Native.GroundingBenchmark`, opt-in
  `-LocalLLMRunGroundingBenchmark -LocalLLMLiveModel=<id>`; report label
  `-LocalLLMGroundingProfile=baseline|candidate` changes filenames only.
  `-LocalLLMGroundingDevelopmentOnly` runs only development cases and uses a
  separate report suffix.
- `Saved/Benchmarks/Grounding-<model>-baseline.json` and `-candidate.json`:
  exact facts, heard input, question, rubric, response and preparation time.
- `Saved/Tools/RunGroundingChecks.ps1`: serial model runner.
- `Saved/Tools/RunGroundingRegression.ps1`: focused native/renderer suite.
- `Saved/Logs/grounding-final-regression-<model>.log` and
  `Saved/Benchmarks/Grounding-after-LiveLookahead-<model>-turn-policy-directed.json`:
  final mechanical and generated-dialogue evidence.
- `Saved/Tools/ValidateGroundingDistribution.ps1`: one disposable clean Full
  stage, checked against canonical source byte-for-byte before removing only
  its own newly created stage. Working-tree Intermediate/Binaries are correctly
  rejected by the validator and are not customer payloads.

All local runners/reports remain excluded Saved output; native tests are excluded
from prepared release stages. No permanent extracted release/model duplicate is
retained. See [Grounding.md](Grounding.md) for integration boundaries.
