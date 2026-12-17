# Reusing the loaded model for bounded decisions

The separate [scene coordinator](SceneCoordination.md) now implements an opt-in
live router policy on the development branch. Measurements below describe the
earlier diagnostic harness, not certification of that policy's semantic accuracy.

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Maintainer experiment, October 12, 2026. This is **not** a released router API,
decision policy, or assertion that one-token choices are reliable.

The receipt-invalidation findings below describe the earlier experiment. The
subsequent [delivered-turn cache implementation](SharedContextCaching.md) retains
verified committed prefixes and records the new matched handoff results and
task-specific harness measurements. Keep the historical baseline separate.

## Finding

The existing quantized Gemma 4 E2B can score a bounded choice without loading a
second set of weights or generating a reply. Keeping a compatible prompt cached
made full-context probes roughly 12..16 ms on this machine. However, roleplay
context reduced decision quality, and the current prepared-speech receipt and
listener-history paths invalidate the session KV state. At those real handoff
boundaries, first decisions took approximately 111..115 ms, not 12 ms.

Thus model residency works today, while sustained cache reuse across every live
group turn still needs explicit cache/history engineering. Do not equate a loaded
model with an already evaluated decision prompt.

## Test environment and implementation

- Actual reusable `FLlamaCppBackend`, current model manifest and chat formatter;
  not a replacement llama.cpp build or Python model.
- Existing `gemma-4-E2B-it-qat-UD-Q4_K_XL.gguf`; CUDA0, 36/36 layers on GPU.
- RTX 5090, Ryzen 9 9900X, 31.16 GiB system RAM, UE 5.8.2.
- One model and one llama context for the whole experiment. Character and neutral
  reference sessions share those weights. Inactive sequence snapshots use RAM.
- No scene rendering, worker-queue contention, TTS overlap, CPU/Vulkan comparison,
  consumer-hardware qualification or end-user game FPS measurements.
- Synchronous timings include native formatting, tokenization, session activation,
  prompt evaluation and scoring; exclude initial model loading and the separately
  recorded priming call. A real queued request can wait behind other inference.

The opt-in development-automation probe appends a temporary classifier cue and
scores the next-token logits of context-validated letter codes. Gemma can merge a
bare letter with its assistant-header newline, so the probe uses a fixed
`Decision:` assistant prefill followed by a single-token ` A`..` H` code. Validated
code IDs are cached until model release; no output token is committed or fed back
as a conversation turn.

The unchanged production prefix evaluator handles cache reuse. A probe-only
refresh option re-evaluates the final token even for an identical prompt: a
restored KV sequence is not a restored final-logit row. Normal calls retain their
previous defaults. A system-level response correction and balanced few-shot
examples were tested separately from the cache-friendly appended cue.

No decision text is stored in dialogue or relationship evidence. All measured
successful rows verified unchanged history and evidence. A pending prepared reply
is rejected before classifier work; normal dialogue continuation remains intact.
The probe is compiled only with development automation tests and has no worker or
Blueprint endpoint. Shipping does not enable this feature.

## Corpus and quality

The 54 local handcrafted scenarios from the earlier D3 focused benchmark comprise
20 speaker cases, 10 reaction states and 24 balanced supported/unsupported claims.
Both choice orders are tested, including reversing binary options for Gemma:
108 scored requests per mode. Repetitions/order variants are not independent
scenarios. Expected labels never enter the prompt.

Full NPC contexts contain generated character/world instructions and eight stored
other-speaker observations from a controlled 12-line conversation fixture (the
NPC's own four observations are correctly ignored). A neutral reference contains
public world facts, the authored fields of all three fixture profiles, and 12
controlled earlier observations as data rather than roleplay directives. This is
not a union of every character's private live history.

The compact reference uses the same loaded model but only a short decision
contract and the purpose-specific state. Its native speaker-choice results were
37/40 cold and 36/40 exact-warm; only 18/20 and 17/20 distinct scenes respectively
passed both orders. These remain small exploratory results, not release gates.

| Variant | Speaker labels | Reaction labels | Grounding labels |
| --- | ---: | ---: | ---: |
| Compact, no examples, exact-warm | 36/40 | 14/20 | 27/48 |
| Compact, balanced examples, exact-warm | 34/40 | 17/20 | 32/48 |
| Full NPC context, exact-warm | 28/40 | 12/20 | 26/48 |
| Full NPC context plus examples, exact-warm | 29/40 | 13/20 | 31/48 |
| Neutral full-data reference, exact-warm | 12/40 | 17/20 | 28/48 |
| Neutral full-data reference plus examples | 26/40 | 16/20 | 30/48 |

Giving the model more historical/roleplay material did **not** improve these
decisions. Some older material describes a different conversation from the latest
test state, deliberately testing whether current relevant data takes precedence.
The neutral reference also contains repetitive history, so these scores do not
isolate instruction-role changes from all data-layout effects. They are evidence
against blindly sending everything, not proof that full context always hurts.

Generic few-shot priming improved some checks but did not make the classifier
reliable. Grounding was particularly weak. Option-order flips occurred, and
restricted softmax scores are not calibrated confidence. High probability mass on
valid letters proves output-format compliance, not semantic correctness.

The earlier D3-mini result was stronger on its small focused probe, but used a
specialized decision head and approximately 8.5 GiB of unquantized resident VRAM.
These are different models and harnesses, not a controlled architecture-only
comparison. A compatible quantized D3-mini remains an untested alternative.

## Cache timing results

Representative medians; priming cost is excluded and separately recorded.

| Condition | Median total | p95 | Cache evidence |
| --- | ---: | ---: | --- |
| Full context, freshly evaluated (initial probe) | 125.0 ms | 134.1 ms | 0 of ~2,045 tokens reused |
| Full context, prefix primed (initial probe) | 38.0 ms | 42.6 ms | ~1,665 tokens reused; new question still needs prefill |
| Full context, identical decision, optimized | 11.8 ms | 12.9 ms | ~2,044 of ~2,045 tokens reused |
| Full context, changed diagnostic tail, optimized | 15.7 ms | 16.8 ms | ~2,001 of ~2,056 tokens reused |
| Full context plus examples, identical, optimized | 12.1 ms | 12.8 ms | ~2,279 of ~2,280 tokens reused |
| Compact context plus examples, identical | 8.6 ms | 15.6 ms | ~651 of ~652 tokens reused |
| Neutral full-data reference, identical | 9.8 ms | 10.7 ms | ~1,487 of ~1,488 tokens reused |

The identical-decision rows are a **best-case cache ceiling**, not a new live-turn
benchmark: they repeat an already evaluated question without changing its facts.
The changed-tail probe changes a diagnostic revision marker, not an NPC utterance.
Prefix-only priming is more representative of paying for a new question. Initial
probe timing also includes repeated code-token validation; the optimized probe
caches that validation, so these are not perfectly identical timing harnesses.

All measured cache trims succeeded without a full-reset fallback. The initial
alternating-NPC probe restored a saved sequence and reused almost the entire
prompt, at a 25.3 ms median including the initial validation overhead. Saved
inactive sequence buffers reached about 47.4 MiB in that experiment; this is RAM
snapshot storage, not a second model or a GPU peak measurement. Desktop GPU
readings during classification were around 3.77 GB total including other desktop
usage; those spot readings are **not** an isolated allocator/peak-memory profile.

## Actual receipt and listener-update boundary

A final native smoke test generated a prepared greeting, verified classification
was rejected while presentation was pending, then confirmed the whole greeting as
delivered. The next decision chose Taro correctly but reused **zero** prompt
tokens: 1,835 tokens were evaluated in 111.1 ms total. Adding a delivered Taro
observation likewise left zero reused tokens; the correct Mira decision evaluated
1,875 tokens in 115.1 ms.

This reflects existing `ReportDialoguePresentation` and shared-observation cache
invalidation, not model unloading. Do not remove those invalidations indiscriminately:
pending snapshots, rollback, authoritative world changes and stale speculative
history must remain safe. A future cache-preserving append-only transcript path
must prove it never reuses stale or unspoken state.

Native follow-up dialogue retained Ada's name/job and did not speak classifier
instructions or option codes. System-level harnessing increased follow-up prefill
relative to appended harnessing because it changed an earlier prompt region.

## Evidence and reproduction

Opt-in test: `LocalMultimodalLLM.Native.GemmaDecisionExperiment`.

```text
-ExecCmds="Automation RunTests LocalMultimodalLLM.Native.GemmaDecisionExperiment;Quit"
-TestExit="Automation Test Queue Empty"
-LocalLLMRunDecisionExperiment
-LocalLLMDiagnosticBackend=cuda
-unattended -nullrhi -NoSound -DDC-ForceMemoryCache
```

The test needs the local excluded fixture file
`Saved/Benchmarks/DecisionModels/focused-cases.json`. Add
`-LocalLLMDecisionOptimized` for the cached-code/few-shot/neutral follow-up or
`-LocalLLMDecisionLimit=1` for the final receipt-boundary smoke. Normally this
expensive maintainer experiment skips unless explicitly requested.

Raw local evidence (not release payload):

- `Saved/Benchmarks/GemmaDecisions/20261012-164358.json`: first valid full corpus.
- `Saved/Benchmarks/GemmaDecisions/20261012-165053.json`: optimized follow-up.
- `Saved/Benchmarks/GemmaDecisions/20261012-165926.json`: final round-trip and
  live receipt/listener handoff smoke, including serialized input preview.
- Matching `.summary.json` files are generated by the local analysis helper.
- `Saved/Logs/V05-GemmaDecision-Full.log`, `V05-GemmaDecision-Optimized.log`,
  `V05-GemmaDecision-Handoff.log`: successful native experiment logs.
- `20261012-163936.json` is an invalid setup run: option codes failed the
  single-token boundary check. It is preserved and excluded from quality/timing
  findings. `20261012-164246.json` is a two-case setup smoke only.

Editor and Shipping builds passed. Regression automation returned 38 successful
statuses: 35 executed tests and three explicitly unrequested expensive experiments
(ThreeWayGemma, OneReplyLookahead and this decision benchmark). The decision
experiment was separately run with its opt-in flag. A successful mechanics test
does not convert incorrect choices into a quality pass.

## Next engineering step

Keep UE-owned gates for known recipients, audibility, readiness, input activity,
player grace, playback, ending bounds and stale-state cancellation. For genuinely
ambiguous semantic choices, evaluate a compact roster/current-utterance cue using
the already loaded model, without committing the decision to character memory.
Keep useful world/character/heard-history data available, but select relevant
material rather than treating every old turn as equally relevant to every choice.

Before a default feature: independent realistic group fixtures, cached shared
transcript updates, safe temporary decision branches, no degradation of normal
dialogue, queue-priority measurements and conservative abstention/clarification.
One-token scoring is a promising low-memory mechanism, not yet a sufficiently
reliable replacement for those controls.
