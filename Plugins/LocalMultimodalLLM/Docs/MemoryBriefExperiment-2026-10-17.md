# Gemma memory, brief format and director latency experiment

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Development-only, Gemma-only experiment. Nothing here enables director memory,
changes live router defaults, persists SaveGame data, or updates a public package.
The preceding work is documented in [the director audit](DirectorAudit-2026-10-17.md).

## What changed in the probe

- A bounded evidence ledger retains attributed, actually delivered text separately
  from accepted personal continuity. It holds at most eight turns / 4,096 characters;
  the extraction fixture supplies up to three turns. It is not semantic retrieval.
- Memory selection sees antecedents and identifies the fact's subject separately
  from its owner: Thomas's fence-mending is not Rowan's habit merely because Rowan
  spoke about it. Exact delivered evidence remains attached by the host.
- Game state remains authoritative. Player claims and proposed director material
  do not become established personal facts merely by appearing in context.
- Optional input-prefix retention removes generated control tokens from KV while
  retaining the verified input. A future job still compares exact formatted tokens.
  Cancellation/incomplete jobs discard this temporary cache and output.
- Phase profiling synchronizes native GPU work so asynchronous waits are not
  incorrectly attributed to grammar sampling. This instrumentation is opt-in.

The experiment compares a four-string JSON object with four fixed-prefix lines
(`P:`, `K:`, `D:`, `R:`), both grammar-constrained and parsed. This is not a YAML
test or proof that one general serialization format is universally superior.

## Observed timing

Ryzen 9 9900X / RTX 5090, CUDA, the existing Gemma E2B QAT weights, 16K Q8 KV,
thinking disabled. Free brief generation has MTP disabled to isolate ordinary
decoding. Each table cell is the median of eight cases: four scenes in forward
and reversed order. These are short synthetic briefs, not the entire old
12-turn director workflow, memory extraction, live TTS, or concurrent gameplay.

| Format and input-cache policy | Normal pool behavior | Diagnostic persistent pool |
| --- | ---: | ---: |
| JSON, cold | 1,711 ms | 242 ms |
| JSON, retained input | 1,664 ms | 232 ms |
| Fixed lines, cold | 1,169 ms | 168 ms |
| Fixed lines, retained input | 1,166 ms | 149 ms |

All 32 free brief outputs were text-identical between the two runs. Median
ordinary decoding was approximately **33 ms/token** without the diagnostic
persistent pool and **2.9–3.0 ms/token** with it. For cold JSON, normal prefill
was about 73 ms versus 1,616 ms decoding. Retaining a common input prefix reduced
prefill to about 42 ms but did not remove the large per-token cost. This points
strongly to runtime threadpool overhead, not prompt reconstruction alone.

**Control limitation:** another SGE Unreal Editor was present during the normal
run but absent during the pool run. GPU utilization was reported as 0% before
and after both; that does not establish CPU/GPU load throughout either run.
A repeat normal/pool comparison with identical idle-machine conditions remains
required before treating the full difference as a controlled causal estimate.
That repeat was blocked by the tool approval service, not a benchmark failure.

The existing diagnostic flag attaches a persistent CPU pool to the target
context only. It is not enabled in the Shipping path, and the draft context
does not get that pool. Do not advertise these results as an already-delivered
runtime optimization or as guaranteed customer latency.

### Cache and format controls

Identical-prompt checks reused 344/345 JSON input tokens and 353/354 line input
tokens, refreshing the last row for logits. Generated control output was not
retained as input/history. With the diagnostic pool, second-call prefill was
approximately 2.75 ms for both formats. Cancellation after decoder progress
discarded output and retained ephemeral cache without changing history.

Free JSON output had a median 48.5 tokens versus 32 for lines. Their different
content means that comparison mixes format and verbosity. A separate literal
same-prose control used 32 JSON tokens versus 29 line tokens: cold, no-MTP totals
were 128 ms and 122 ms with the pool, a much smaller format-only difference.
The literal grammar forces the answer; it measures transport/decoding, not
planning ability. `retained_input=true` in those controls is a retention policy,
not a promise the first call is warm; inspect `reused_tokens`.

MTP did accelerate the literal controls without the persistent pool, but some
controls were slower with MTP after the target pool was attached. That comparison
leaves the assistant unpooled and is not a fair final MTP configuration. Keep
the assistant available; do not conclude it should always be disabled or that
it always accelerates short constrained output.

## Memory quality

On 14 model-eligible, targeted cases, the previous gate selected correctly on
13/14; the scoped gate selected correctly on 14/14. The scoped extractor named
the correct subject for all six accepted proposals. Its category was correct
on only 4/6: it labelled earlier careers as `family` instead of `backstory`.
The aunt proposal retained Martha's residence but omitted the explicit aunt
relationship in normalized prose; the attached evidence preserved it.

Two additional cases reject unplayed text and player assertions mechanically;
they are not counted as semantic-model successes. The old extractor had no
subject field, so its `unresolved` subjects are not scored as wrong predictions.

These prompts were iterated on this small visible fixture set. Initial attempts
misread a hypothetical and copied inline formatting instructions into a subject
field. Explicit examples and newline fields corrected those failures. The score
is **not held-out accuracy**, nor proof of broad semantic deduplication or truth.
Preserve raw evidence; do not discard it in favor of the normalized proposal.

## Brief quality is still a blocker

All 32 revised outputs completed and parsed in each run, but manual review found
mislabelled categories, unnecessary or unsupported recovery text, repeated known
facts, and a JSON string padded with meaningless punctuation. One line-format
recovery supplied an earlier city job rather than correcting the pump claim.
Parse success is not a usable-plan score; neither format is ready for automatic
live promotion on this evidence.

An initial unbounded JSON attempt also hit the 160-token cap. It is preserved in
the initial report, not counted among the corrected successful runs. The revised
grammars bound prose fields to 96 grammar characters. Bounds prevent runaway
length, not hallucination.

## Validation and next step

Editor Development compile/link and both new automation tests passed before
the timing runs. Both runs exited with code zero. Tests cover receipt bounds,
attribution, replay, parser contracts, exact input-prefix reuse, cancellation and
history isolation. Broader regression reruns, Shipping compilation and final
Full distribution validation have not been completed for this change set.
The approval-service failure prevented the final elevated process/build checks.
A later read-only storage preflight found LFS scratch at approximately 39 GiB,
above the 2 GiB guard; validation staging stopped before copying. No scratch was
deleted without the blocked live-process/lock audit. This is an unresolved
maintainer storage issue, not a model inference failure.

Next: repeat the clean timing control, then integrate correctly owned persistent
threadpools for target and assistant with cancellation/unload and CPU/CUDA/Vulkan
coverage. Separately improve the subject-aware extraction/category and creative
brief prompts on new hold-out scenes before wiring durable memory or live plans.
No model weights, native DLL trees, releases, or extracted archives were copied.

Follow-up: [persistent runtime pools](NativeThreadpools.md) are now implemented
for target and assistant, with below-normal priority and no idle polling. That
policy differs from the diagnostic above; its timing must be measured separately.
The user approved staging the hash-verified native artifact update without a
commit/push, after safe scratch cleanup and stale-lock quarantine. This greatly
reduced observed repeat-scan scratch growth; it is not a repair to the app's Git
watcher itself. The old validation/approval blockage above describes the original
experiment turn, not the follow-up's current validation status.

## Local reproduction and evidence

After an incremental Editor build, close other editors and run the local helpers:

```powershell
powershell -ExecutionPolicy Bypass -File Saved/Tools/RunMemoryBriefExperiment.ps1
powershell -ExecutionPolicy Bypass -File Saved/Tools/RunMemoryBriefExperiment.ps1 -PersistentPool
powershell -ExecutionPolicy Bypass -File Saved/Tools/SummarizeMemoryBrief.ps1
```

Helpers and raw reports are local maintainer artifacts, not distributed tools:
`Saved/Benchmarks/MemoryBrief-Gemma-{initial,normal,pool}.json` and
`Saved/Logs/memory-brief-{normal,pool}.log`. Archive a previous small report before
rerunning because a run writes its corresponding fixed report path. Synthetic
test prompts/results are captured; ordinary player dialogue is not enabled for
logging by this experiment.

Automation names: `LocalMultimodalLLM.MemoryBrief.Contracts` and
`LocalMultimodalLLM.Native.MemoryBrief` (native opt-in `-LocalLLMRunMemoryBrief`).
