# Scene-method comparison and Gemma latency diagnosis

Development audit, 2026-10-13. Not a release qualification or general model ranking.

## Two integration defects found

1. **Gemma 4 chat framing silently fell back to plain text.** The legacy native
   template matcher understands older Gemma framing, not this checkpoint's
   newer `<|turn>` template. Added a canonical text-turn adapter for conversation
   and evaluator prompts, plus a regression test. Tokenization supplies BOS
   once. E2B no-think does not get a thought prefix. Sources: Google's
   [current format](https://ai.google.dev/gemma/docs/core/prompt-formatting-gemma4)
   and [thinking specification](https://ai.google.dev/gemma/docs/capabilities/thinking).
   Structural guards also recognize Gemma 4 turn/channel/tool markers and
   Bailing role markers, with sanitization/leak regression tests.
   Earlier plain-fallback runs are not correctly framed chat-quality evidence.
2. **No persistent CPU worker pool was attached.** GPU offload does not remove
   all CPU graph work. The native CPU backend creates/frees a disposable pool
   when none is supplied. Stack samples found most host time in CPU graph work
   and thread-pool synchronization. A same-12-thread persistent-pool control
   removes most of the Unreal-specific overhead, following upstream's
   `common_threadpools` pattern and dynamically selected CPU registry.

The pool remains **opt-in diagnostic code**, via `-LocalLLMScenePersistentPool`;
normal/Shipping initialization is unchanged. Promotion still needs different
thread counts, CPU fallback, idle CPU use, cancellation, reload and ownership
checks. No new user setting is proposed.

## Matched latency evidence

Same installed Gemma weights, CUDA0/RTX 5090, 8k context, batch 512 / microbatch
256, FA on, f16 KV, 12 decode/batch threads, no MTP. Measurements include
synchronization. Native controls use a saved scene prompt, not audible latency.

| Direct C-API in Unreal | Cold prompt | Cached 256-token suffix | 64-token greedy decode |
| --- | ---: | ---: | ---: |
| Disposable/default pool | ~195–220 ms | ~44 ms | ~1940 ms |
| Attached persistent pool | ~75 ms | ~17.5 ms | ~171 ms |

Gemma's unprofiled option-scoring scene median fell from **552 to 238 ms**, with
the same 30/32 floor+responder answers. This approaches the earlier b9993
~224 ms range. Disk cleanup did not provide this improvement.

Standalone old/new ABI probes run in separate processes with matching headers,
libraries and DLL paths; no in-place ABI swap. Without a pool, new decoding was
~280 ms/64 tokens versus old ~194 ms. With pools, old medians were 203–222 ms
and new 203–210 ms in two order-balanced runs. There is no convincing residual
drastic native regression in that control. Greedy outputs need not be
bit-identical between native versions.

Matched short Nsight traces show the same kernel workload and 448 graph
launches in the 64-token loops. The large extra Unreal cost is on the host side.
Native log bypass and disabled-CUDA-graph controls did not remove it. Standard
CPU sampling needed unavailable administrator privileges; a lightweight stack
probe was performed only on our own disposable process. Names without matching
native PDBs are approximate, not line-level attribution. Profiled/stack-probed
timings are not used for the fair-pass latency table.

## Fair method pass

Six serial runs, no concurrent compilation: hierarchical forced option scoring
versus one compact, grammar-constrained JSON plan. Same public scenes, profiles,
hardware and load settings. Joint generation is greedy, capped at 128 tokens,
without MTP. Scoring generates no continuation. Intrinsically different amounts
of work are included in whole-plan latency, not hidden.

Fresh v1: 16 scenarios, each forward/reverse roster order, renamed identities
and new occupations. Frozen before the first joint-method results; **not blind
after inspection**. Gemma was rerun after framing repair without semantic
prompt tuning against answers. All below use the attached-pool control.

| Model / method | Floor+responder | Floor | Responder on reply cases | Median / p95 | Invalid plans | Quiet cases with reactions |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Gemma E2B / scoring | 30/32 | 30/32 | 24/24 | 238 / 454 ms | 0 | 5 |
| Gemma E2B / joint JSON | 24/32 | 24/32 | 24/24 | 753 / 803 ms | 0 | 0 |
| MiniCPM5 2.6B / scoring | 25/32 | 28/32 | 21/24 | 263 / 497 ms | 0 | 5 |
| MiniCPM5 2.6B / joint JSON | 6/32 | 6/32 | 0/24 | 414 / 460 ms | 0 | 0 |
| Ling Tiny / scoring | 19/32 | 24/32 | 19/24 | 3134 / 3557 ms | 0 | 26 |
| Ling Tiny / joint JSON | 6/32 | 13/32 | 6/24 | 534 / 582 ms | 7 | 0 among valid plans |

Invalid plans count as wrong, never omitted. Quietness is separate from routing
accuracy. This fresh suite has no positive emotional-reaction quality cases;
zero reactions does not prove expressive animation quality. Reversed rows are
paired observations, not 32 independent scenes. Joint order-disagreement counts
involving invalid rows are not a complete valid-pair consistency measure.

MiniCPM5 2B forced no-think is an ablation: its authors advertise Think at that
size. Ling uses verified Bailing V3 no-think framing. Quantizations differ. These
small routing fixtures do not establish a general roleplay/long-chat ranking.
Neither experimental model is promoted to Starter.

Ling scoring averaged 18.84 evaluations and performed **602 full cache resets**
over 32 rows. Joint planning avoids repeated prefill, but is not reliable enough
here. Gemma joint JSON's mean ~74 ms prefill versus ~680 ms generation/sampling
also shows that fewer prefills alone are not a speed win. Leave scoring as the
production scene method. Improve/qualify a joint harness on a new frozen suite
before replacing it; do not substitute Unreal semantic heuristics.

## Gemma assistant default intent

The existing `gemma4-assistant` sidecar is the intended automatic generation
default **after** actual speculative decoding is integrated and qualified, with
safe fallback when a matching assistant is absent. Loading tensors alone is not
implementation. Verification, grammar, accepted-token/cache accounting,
cancellation and measured speed benefit remain gates. This audit does not
enable or advertise MTP in the plug-in.

## Evidence and checks

- Scene reports: `Saved/Benchmarks/SceneReliability/20261013-195641.json`,
  `195726.json`, `195756.json`, `195830.json`, `200033.json`, `200112.json`.
  Earlier failed/plain-framing and corrected no-pool runs remain available.
- `Saved/Benchmarks/RuntimeLatencyProbe-20261013`: matched old/new CSVs,
  `raw-ue-195520.csv` (pool control), small CUDA reports/stats, stack evidence.
- Reproducible local tools are in `Saved/Tools` and are not shipped.
- Final incremental Editor Development and Win64 Shipping builds succeeded.
- Full distribution validation passed on the clean task stage (1,014.4 MB).
  Its log remains at `Saved/Validation/SceneFairPass-20261013-validation.log`;
  the temporary stage was removed afterward. Storage preflight passed, with
  release/validation staging back to 3.37 GiB. No published package was removed.
- The broad regression run selected 48 tests: 46 succeeded and two failed.
  The structural-delimiter boundary bug is repaired; the focused
  `LocalMultimodalLLM.Guards.DeterministicClassification` rerun passed in
  `Saved/Logs/native-check-20261013-180332.log`.
- The relationship-sensitivity semantic regression remains: 4/5 personality
  cases passed, but `trusting_minor_contradiction_is_tolerated` returned trust
  -1 while its own explanation said no reduction was warranted. The expected
  zero was not weakened. See `Saved/Logs/native-check-20261013-160824.log`.
  Do not infer a green 48-test rerun from the focused guard pass. This is not
  release-qualified; opt-in experiments also retain skips when their explicit
  enabling switches are absent.
- Native DLLs, rollback, weights and published archives were not replaced.
  No Git commit, push or upload was performed by this audit.
