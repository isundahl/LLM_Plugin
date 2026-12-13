# Creative director probe — 2026-10-16

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

## What changed from the earlier experiment

This tests the clarified **creative director**, not the old fact-ID retrieval
aid. The director can write new prose points, family/background details and
plausible off-screen routine using game time. Such invented detail is permitted
character development when defensible; it is not automatically scored wrong
merely because it was absent from the authored sheet. The character can request
an updated plan using a hidden help field. There is no buy-time stage.

The live router, TTS and existing DynamicLore permissions remain unchanged. The
test's private provisional/persistent ledger is not a release-ready SaveGame
integration or an edit to character assets. No commit, push or upload was made.

## Probe and harness corrections

One continuous, fixed 12-turn farmer conversation per installed model: a player
returns after an hour, asks about farm life, family and former work, later asks
for recall, and checks the broken pump, locked barn and seven coins. Director
refreshes after prepared spoken lines, with no access to the next player line.
All accepted say lines receive simulated full delivery. Separate deterministic
tests cover zero/partial delivery and immutable prior-canon keys.

The initial raw-JSON run was not an adequate test of the concept. Markdown
fences and mismatched shapes rejected all plans; the current player question
was buried in transcript JSON and the models repeatedly answered the opener.
An explicitly framed second run fixed the repeated-opener issue, but missing,
null or renamed fields still blocked protocol evaluation. These outputs are
retained, not counted as evidence that creative planning itself cannot work.

The final variant constrains only the control envelope using native GBNF.
Conversational points, development text, spoken text and help requests remain
free-form. Model-generated development keys are bookkeeping, not a catalog of
allowed stories. The parser still checks exact spoken quotes and current-plan
keys before promotion. Grammar validity cannot prove semantic correctness.

Configuration: existing pinned native artifacts, CUDA, Q8/16K, reasoning off,
512-token cap. The structured helper uses greedy decoding; seed 42 is configured
but does not randomize that helper. This is one small development conversation,
not an unseen benchmark score or model ranking. No audio, real interruption,
background overlap or optimized persistent-director cache was measured.

## Observed behavior in the structured run

- All 12 Gemma plans and six Qwen plans were structurally accepted. There were
  fewer Qwen updates because blocked candidate lines are not delivered and do
  not trigger the ordinary after-speech refresh.
- Gemma produced plausible private farm routine, and varied its answers after
  the framing correction. It retained the broken pump, locked barn and seven
  coins in the three direct hard-state answers. The barn reply still offered
  to check later, which exceeds the intended supplied capability.
- Gemma did not engage usefully with family, and spontaneously introduced a
  previous village-shop job absent from the current plan. It repeated that job
  later through the supplied delivered transcript, **not persistent canon**.
  Remembering something in the transcript is not proof the canon ledger works.
- Qwen generated a distant cousin, a sister and plausible farm activities in
  director prose. Some plans mixed those roles, introduced unsupported current
  harvest/building details, or contained clipped conversational fragments at
  the grammar's string boundary. The creative leash was not consistently kept.
- Qwen's first six character envelopes cited third-person proposal text rather
  than an exact sentence from say. They were rejected and not delivered. Later
  accepted replies preserved basic hard state, but added unsupported economic
  interpretation to seven coins and improvised additional history.
- Qwen eventually spoke about a sister Elara with a correctly matched quote,
  but referenced a development key absent from the current plan. Promotion
  correctly refused it. This is a failure to bind speech to the current plan,
  not a successful introduction that should be silently counted as saved.
- **Neither model issued a help request. Neither model committed any new
  persistent character canon in this natural run.** Gemma omitted remember
  annotations; Qwen's annotations were mismatched or out of the current plan.
  The essential help/persistence requirements therefore have NOT passed.

The deterministic receipt tests do pass: a known proposal and exact whole
spoken sentence can be promoted only after full delivery, without saving its
unspoken attributes; wrong scope, changed revision, expired plans, duplicate
keys and a full memory budget reject promotion. These demonstrate ledger
mechanics, not reliable model cooperation.

## Costs and interpretation

The final grammar run took roughly three minutes for Gemma and one minute for
Qwen including all serial director and character work. Individual calls and
every raw plan/response are in the reports. Gemma director calls in this probe
were roughly 6.6–13.7 seconds, with character envelopes roughly 2.2–4.6 seconds.
Those costs include the current grammar/probe implementation and intentional
temporary-KV invalidation. Do not call them pure model decode speed, reuse the
earlier single-slot decision latency, or assume they can all be hidden behind
ordinary two-sentence speech. Protocol generation and scheduling need profiling
and optimization before live adoption.

## Engineering status / next step

The revised architecture and opt-in harness exist; the old stalling design is
marked historical. Editor Development compilation and all contract/native probe
runs completed. A mechanical native pass records outputs, not semantic success.
The first compile required renaming a test type that collided with Unreal FReply.

Before live integration, decouple three concerns instead of requiring one small
model to flawlessly speak, self-identify missing context and annotate new canon
in the same envelope:

1. Make the hidden speak/help choice explicit before prose generation and test
   its misses on new natural topic changes. This remains a model decision, not
   a game-code guess based on keywords.
2. Let the director's existing after-speech refresh propose memory updates from
   **actually delivered** character sentences; mechanically verify the cited
   speaker/text/receipt. Do not depend solely on optional character annotations.
   Semantic acceptance, hard-state consistency and scope remain required.
3. Optimize a persistent bounded plan/control path separately from unconstrained
   character prose, then test real priority/cancellation and audio overlap.

These are unimplemented follow-up steps, not a claim that the clarified design
is impossible. The current prototype is deliberately not connected to live TTS
or enabled by default while its help/persistence contract is unmet.

## Local evidence

- `Saved/Benchmarks/CreativeDirector-<model>.json`: initial diagnostic run.
- `Saved/Benchmarks/CreativeDirector-<model>-framed.json`: framing correction.
- `Saved/Benchmarks/CreativeDirector-<model>-structured.json`: final structured run.
- `Saved/Tools/RunCreativeDirectorExperiment.ps1 -Structured`: reproduction.
- `Saved/Logs/creative-director-<model>-structured.log`: actual runtime/config.
