# Scene model/runtime audit, 2026-10-13

**Follow-up:** [fair method pass and latency diagnosis](SceneFairPass-2026-10-13.md)
found a Gemma 4 plain-text framing fallback and a missing persistent CPU pool.
The corrected, pool-attached Gemma scoring median is 238 ms. Earlier numbers
below are retained history, not the final corrected comparison.

Development evidence only. No new release, default brain change, installed
native-runtime replacement, or production speculative decoding implementation.

## Corrections to the earlier comparison

The scene coordinator does **not** perform one ordinary model reply. It runs a
hierarchical series of forced next-token letter comparisons, then materializes
a plan from those choices. Forward/reverse/third-order checks, each listener's
gate and action, and audio arbitration all add evaluations. Extra reaction
nominations add still more work. No reasoning tokens or continuation tokens are
generated. MTP cannot accelerate this prompt/logit-only path as currently written.

The authored suite and harness were iteratively tested using Gemma. Its reserved
cases are no longer blind. All models receive the same semantic data, but that
does not prove the letter-scoring format or harness is model-neutral. The two
33/44 scores are real outputs of this harness, not proof of equal model quality
or proof that a larger model is inferior. Quantizations are also different:
Gemma QAT Q4, MiniCPM Q4_K_M, Ling IQ4_XS.

Reports now explicitly identify latency/accuracy scope, generated-token count,
reasoning configuration and speculation status. Per scene they record model
evaluations, total/reused prompt tokens, full cache resets, and synchronized
prefill time. `-LocalLLMSceneRenameControl` renames identities consistently in
participants, delivered text and expected answers without changing the policy.
This is a metamorphic control, not a fresh blind external benchmark.

## Post-cleanup evidence

Same installed 51ce runtime, CUDA, RTX 5090, 44 scored floor/responder cases plus
four unscored emotional probes. Aggregated timing counters include all 48 rows.

| Run | Correct | Median whole-plan ms | Mean evaluations/plan | Full resets across all rows |
| --- | ---: | ---: | ---: | ---: |
| Gemma, original IDs | 40/44 | 539 | 8.25 | 0 |
| Gemma, renamed IDs | 40/44 | 546 | 8.63 | 0 |
| MiniCPM5 2.6B, renamed IDs | 31/44 | 247 | 9.56 | 0 |
| Ling Tiny, renamed IDs | 33/44 | 2960 | 18.96 | 909 |

Ling reused **zero** prompt tokens; 909 of 910 evaluations triggered the safe
full-reset fallback because partial sequence removal failed on its recurrent
state. About 2756 ms/plan was prefill/reset work on average. The safe fallback
preserves correctness but makes this multi-pass harness a poor latency fit.
Before instrumentation, a separate post-cleanup original-ID Ling run returned
33/44 with median 2895 ms, so the result is reproducible, not a single stale log.

Gemma's mean prefill cost was 502 ms/plan even with partial reuse and no full
resets. Freeing the disk did not remove its earlier ~224 -> ~550 ms regression.
The precise runtime/driver/build cause remains unisolated. This is not grounds
to blame disk capacity or to silently restore an old ABI.

Renamed Ling overlapped briefly with the CPU Shipping compile; do not treat its
timing as a rigorously isolated latency comparison. The earlier original-ID
post-cleanup run and the isolated raw-throughput run support the main diagnosis.

Raw serial `llama-bench` baseline, 5 repetitions, 512 prompt tokens or 64 decode
tokens, batch 512 / microbatch 256, CUDA0, full GPU offload, FA on, f16 KV:

| Model | Prompt tokens/s | Decode tokens/s |
| --- | ---: | ---: |
| Gemma | 20943 | 409 |
| MiniCPM5 2.6B | 21012 | 468 |
| Ling Tiny | 11004 | 340 |

These are synthetic throughput measurements, not real-chat TTFT, audible
latency, cold loading, or model-quality scores. They demonstrate that Ling does
not need three seconds for a single decode token in the tested runtime.

## Thinking and current speculative requirements

- Ling's embedded Bailing V3 template was checked against the current official
  `chat_template.jinja`. Our text formatter emits `detailed thinking off` and a
  closed `<think></think>` generation prefix when disabled. The scene audit
  generated no hidden thought text because it generated no continuation at all.
  The [official Ling card](https://huggingface.co/inclusionAI/Ling-3.0-tiny)
  documents `enable_thinking=false` for ordinary generation.
- The local Ling GGUF has **no NextN/MTP tensors**. The official post-trained
  [config](https://huggingface.co/inclusionAI/Ling-3.0-tiny/raw/main/config.json)
  declares `num_nextn_predict_layers=0`, despite the card's NEXTN recipe. The
  architecture supports MTP, but this checkpoint cannot gain it from a flag.
  Community proposals graft a base-checkpoint head; that is an experimental
  weights/conversion task, not a verified supported setting. No graft, metadata
  rewrite or replacement checkpoint was performed.
- MiniCPM5 2B's template supports an empty-thought prefix, but the authors'
  [deployment guide](https://github.com/OpenBMB/MiniCPM/blob/main/docs/deployment/transformers.md)
  lists Think as the supported 2B mode. Our forced no-think path is therefore an
  ablation, not a reproduction of its advertised reasoning benchmarks. Its
  local profile is now labelled experimental and uses the current recommended
  temperature 1.0 / top_p 0.95 / min_p 0.0 for normal generation. These sampling
  values do not affect the scene's direct logit ranking.
- MiniCPM's acceleration uses a separate **DSpark** draft, not an embedded MTP
  head. Its local target has no MTP tensors and no draft is installed. The
  [official draft recipe](https://huggingface.co/openbmb/MiniCPM5-2B-DSpark-GGUF)
  requires `-md MiniCPM5-2.6B-DSpark.gguf --spec-type draft-dspark
  --spec-draft-n-max 7 -ngld 99`. No new draft weights were downloaded here.
- Gemma's existing `mtp-gemma-4-E2B-it.gguf` is an actual `gemma4-assistant`
  sidecar. Upstream's small speculative probe was built in the existing native
  workspace, using `--spec-type draft-mtp -md <sidecar> --spec-draft-n-max 3`.
  It really drafted 468 tokens and accepted 87 (18.59%), emitting 243 target
  tokens at 375 tokens/s on one prompt. This proves execution, not a speedup or
  broad acceptance-rate claim. The same example with `--spec-type none` rejects
  initialization; that failed baseline is retained and is not a comparison.
- The plug-in still has `load_mtp=false` and no speculative generation loop.
  Setting it true only loads tensors; it does not implement draft verification,
  accepted-token accounting, cancellation, grammar or session-cache handling.
  Production speculation is still pending, not claimed enabled for any model.

Current upstream documentation/source were checked on 2026-10-13. Installed
runtime remains commit `51ce9c11a6f2` (2026-10-06); upstream HEAD queried was
`45451c366d4256f94fbc8845645e31a6b9155054`. There are newer speculative/CUDA
changes. No claim that the installed artifacts are today's upstream HEAD.

## Evidence and next gate

- Native throughput: `Saved/Benchmarks/NativeRuntimeAudit-20261013/*.json`.
- MTP probe: that folder's `gemma-mtp.log`; failed disabled-spec baseline:
  `gemma-spec-baseline.log`.
- Scene reports: `20261013-181249.json`, `181553.json`, `181643.json`,
  `181716.json`, `182000.json` under `Saved/Benchmarks/SceneReliability`.
- Editor and Shipping incremental builds pass. All four instrumented native
  scene runs passed structural validation, cancellation and unchanged NPC
  history checks; accuracy is reported independently.

Before promoting a model, compare this method with a single bounded structured
generation using its official template, fresh blind scenarios, several identity
and roster permutations, and equal work budgets. Report floor, responder and
reaction quality separately. For Ling, test a recurrent-state prefix checkpoint
or a one-pass plan to avoid repeated full prompt evaluation. Do not replace
model choices with Unreal semantic heuristics. Separately integrate speculative
decoding only with verified compatible draft weights and real acceptance metrics.
