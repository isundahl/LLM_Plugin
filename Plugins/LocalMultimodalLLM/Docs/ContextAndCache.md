# Context and KV cache (v0.5 development)

Copyright 2026 Ian Sundahl, Volley Studios. Licensed under Apache 2.0.

New load configurations default to **16,384 context tokens and Q8_0 K/V cache**.
Model-weight quantization is independent. Existing manifests that explicitly
request 4K, 8K or a custom size retain that request; omitted values use the new
defaults. The maintained Starter Gemma manifest and local experimental profiles
have been updated to 16K/Q8. Previously downloaded v0.3 archives are unchanged.

There are no new starter Blueprint nodes. The advanced `KVCacheType` load field
offers Q8 or F16 for compatibility/reproducibility. A model manifest can specify:

```json
"load": {
  "contextPreset": "extended",
  "contextSize": 16384,
  "cacheType": "q8_0"
}
```

`extended` means 16K, `standard` explicitly means 8K, `compact` means 4K.
`custom` uses `contextSize`. `cacheType` accepts only `q8_0` or `f16`; omission
uses Q8. See the tracked Starter template in `Examples/Models/`; place a copy
beside the matching separately acquired GGUF, not in Unreal Content. Maintainers
must keep the project-root manifest copied into Starter bundles aligned with
this template; root Models is excluded development/release input, not Git data.

## Compatibility and effective settings

Q8 V requires Flash Attention. If a caller explicitly disables Flash Attention,
the runtime warns and uses F16 K/V rather than silently overriding that choice.
If Q8 context creation fails for a model/backend, it retries F16 at that size
with a warning. If context creation still fails, the existing bounded 8K then
4K retries remain. Training-context limits still cap the requested size.

Both logs and `ModelLoaded` report the **actual** context and `kv=.../...`.
Always inspect effective settings when measuring; requesting Q8 is not proof it
was selected. Recurrent-state buffers may remain F32 even with a Q8 attention
cache. Model-specific kernels, quality and memory still need qualification;
this default is not a claim that every model/backend supports quantized caches.

The existing conversation-budget scaling follows actual context capacity when
enabled. Increasing capacity does not force history/facts to fill it, prevent
turn-count compaction, or solve factual reasoning mistakes in a short prompt.
Longer populated histories add prefill/attention work even with a smaller cache.

## Memory boundaries

Pinned-runtime CUDA allocation probes, full-size Gemma sliding-window cache,
one live sequence; attention cache only:

| Model | F16 8K | Q8 8K | Q8 16K | Q8 32K |
| --- | ---: | ---: | ---: | ---: |
| Gemma 4 E2B | 144 MiB | 76.5 MiB | 153 MiB | 306 MiB |
| Qwen 3.5 4B | 256 MiB | 136 MiB | 272 MiB | 544 MiB |

Qwen adds about 50.25 MiB of recurrent state in this configuration, unchanged
across those context sizes/cache formats. These are not process-memory totals:
weights, computation buffers, speech models and Unreal rendering are separate.
Q8 16K attention cache is about 6.25% larger than F16 8K, not twice as large.

With offload, active cache buffers primarily use VRAM. Saved character-sequence
snapshots use system RAM and grow with retained occupied context; adding NPCs
does not load another copy of the model, but their snapshots are not free.
No archive, model or DLL duplicate is needed for these tests.

See [the measured comparison](Q8ContextResults-2026-10-16.md) for quality,
latency, cache/renderer checks and the rejected grounding experiment.
