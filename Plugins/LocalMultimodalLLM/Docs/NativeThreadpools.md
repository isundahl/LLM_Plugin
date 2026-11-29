# Persistent native inference pools (v0.5 development)

Copyright 2026 Ian Sundahl, Volley Studios. Licensed under Apache 2.0.

The llama.cpp backend now automatically attaches persistent CPU worker pools to
the loaded target context and, when present, the Gemma MTP assistant context.
This is in the runtime/Shipping code path, not only a maintainer probe. Published
v0.3 downloads have not been rebuilt or uploaded by this change.

## Policy and ownership

- Native workers use below-normal scheduling priority, matching the existing
  `LocalLLMInference` worker. No process-wide priority or affinity is changed.
- Pools start paused and use zero idle polling: workers sleep between graphs
  instead of continuously spinning while the game is idle. GPU scheduling is
  independent; below-normal CPU priority is not a GPU/frame-time guarantee.
- Each context owns its own pools. Decode and batch share one pool when their
  configured thread counts match; otherwise each gets an exactly matching pool.
  Target and assistant do not concurrently share a mutable pool. Model weights
  are not duplicated by adding worker pools.
- Pool creation uses function addresses from the selected CPU backend registry,
  following the pinned llama.cpp revision's `common_threadpools` implementation.
  No processor-specific CPU DLL is hard-linked.
- Teardown synchronizes and detaches while contexts are alive, destroys the
  assistant before the target, then frees the pools. Partial allocation cleanup,
  repeated reset and absent-assistant paths are handled. Backend calls remain
  serialized by the inference worker.

If a registry function or pool allocation is unavailable, loading warns and
continues with ordinary native decoding for that context. A failed assistant
pool does not disable the target or automatically remove MTP. This fallback is
not an extra user setting. Catastrophic allocation/native-library failures can
still fail outside this bounded recovery path.

The successful model-load event includes `cpu-pool=persistent` and, when MTP is
available, `draft-cpu-pool=persistent`. An absent assistant reports
`draft-cpu-pool=off`; a context using the fallback reports `ordinary`.
Non-Shipping diagnostics may opt out with `-LocalLLMDisablePersistentPools`.
Shipping always attempts the automatic pool path. The older
`-LocalLLMScenePersistentPool` argument is no longer needed to enable it.

Cancellation remains cooperative. It discards unpresented output and permits
subsequent work on the same pools; it does not free workers under an active
native graph or guarantee that an individual GPU kernel can be interrupted.

## Evidence and limits

The [earlier memory/brief experiment](MemoryBriefExperiment-2026-10-17.md)
observed a large decoder cost difference with a diagnostic target pool.
That diagnostic used different priority/polling settings and left the assistant
unpooled. Its timings are not measurements of this final runtime policy.
The final idle-machine A/B was intentionally skipped while another Unreal
project was open. Do not promise a specific millisecond latency or speedup.

`LocalMultimodalLLM.Native.ThreadpoolPolicy` checks sleeping/priority defaults
and idempotent empty-owner cleanup. The opt-in
`LocalMultimodalLLM.Native.ThreadpoolLifecycle` loads the real model repeatedly
with matching and different decode/batch thread counts, exercises actual MTP
drafts, cancels after decoder progress, resumes, unloads twice, and repeats with
an absent assistant. Allocation exhaustion is not deliberately induced.

Local maintainer invocation after an Editor build:

```powershell
powershell -ExecutionPolicy Bypass -File Saved/Tools/RunPersistentPoolChecks.ps1 -Backend cuda -Regressions
powershell -ExecutionPolicy Bypass -File Saved/Tools/RunPersistentPoolChecks.ps1 -Backend cpu
powershell -ExecutionPolicy Bypass -File Saved/Tools/RunPersistentPoolChecks.ps1 -Backend vulkan
```

The runner refuses this project's open editor and leaves unrelated projects
alone. With another project open, results are functional checks only, not clean
performance measurements. It does not copy weights or native artifact trees.
Logs are `Saved/Logs/persistent-pools-{cpu,vulkan,cuda}.log`.

Editor Development and Win64 Shipping builds passed. Lifecycle checks passed
on CUDA, CPU and Vulkan, as did the memory/director, grounding and cache
regression set on CUDA. Full distribution validation passed with 235
byte-verified files; the disposable validation copy was removed. No packaged
clean-machine gameplay test or public release is implied.
