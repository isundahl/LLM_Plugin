# Native runtime update, 2026-10-12

**Follow-up:** the [2026-10-13 audit](SceneModelAudit-2026-10-13.md) separates
native throughput from cumulative scene-planning latency. Post-cleanup Gemma
still takes about 539 ms in this harness; Ling's repeated full cache resets
explain much of its scene cost. These scores do not establish a general model
ranking or represent MTP-enabled generation. No updated runtime was installed
in that follow-up.

Development branch only; not a published Starter update or a new default model.

## Matching artifacts

Updated llama.cpp from b9993 (`2969d6d15`) to
`51ce9c11a6f2dfa895696c0048c4333e8953b728` (ggml 0.26.0).
The clean `D:\amina-core\models\llama.cpp` checkout was used read-only as a
clone source. Its HEAD and clean status were unchanged afterward. The owned
source/build/stage are under `Saved/NativeArtifacts/LlamaCpp/51ce9c11a6f2`.

CPU variants, Vulkan, CUDA 12.8, MTMD, public headers and import libraries were
rebuilt together. CUDA uses `GGML_CUDA=ON` and `-allow-unsupported-compiler`.
Only runtime DLLs are installed, not command-line tools or their implementation
libraries. Upstream licenses and the publisher header notice are preserved.
Installed file hashes are recorded in `Source/ThirdParty/LlamaCpp/ArtifactHashes.sha256`.
The original b9993 artifacts remain in the timestamped `backup-20261012-231533`
directory. Restoring an older ABI also requires the matching adapter and an
Unreal rebuild; swapping DLLs alone is unsafe.

Use [the rebuild procedure](../Source/ThirdParty/LlamaCpp/README.md#maintainer-rebuild).
The adapter now uses upstream `load_mode` instead of the removed mmap/mlock
booleans. MTP loading is explicitly disabled: speculation is not implemented.

## Model compatibility

- Local `MiniCPM5-2B-Q4_K_M.gguf` identifies itself as MiniCPM5 **2.6B**, with
  `llama` architecture. Added `minicpm5-2b-q4-k-m.localllm.json` next to it;
  text-only, 8k context, No-Think, no XML tools, no GPU-load fallback in evaluation.
- Ling Tiny IQ4_XS now loads as `bailingmoe3`. Its text-only formatter preserves
  Bailing V3 role terminators, historical assistant prefixes and the system
  thinking directive, rather than relying on upstream's older Bailing2 shortcut.
  Native character continuation: `I'm Taro, a bridge engineer.` Its GGUF still
  emits an upstream EOS/tokenizer warning; no weight metadata was rewritten.

Experimental weights/profiles are local evaluation assets, not automatically
added to Starter releases. Gemma remains the configured default.

## Checks and measured results

Editor and Shipping builds pass. All **46** regression tests pass, including
native Gemma, MiniCPM, shared committed-context caching, scene handoff, Parakeet
transcription and Pocket TTS. The suite used
`-LocalLLMMiniCPMModel=minicpm5-2b-q4-k-m` to select the installed replacement;
the existing smoke test still defaults to the older 1B profile when unspecified.
Separate Gemma CPU, Vulkan and CUDA checks pass. Clean Full-profile distribution
validation passes; this is not a clean-machine packaged-game or audible-scene test.

Frozen authored scene suite, RTX 5090, CUDA, 44 matched floor decisions:

| Model/runtime | Correct | Reserved cases | Order disagreements | Ordinary cases with a reaction | Median / p95 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Gemma, prior b9993 | 40/44 | 20/20 | 0 | 2 | 223 / 267 ms |
| Gemma, 51ce first run | 40/44 | 20/20 | 0 | 2 | 561 / 739 ms |
| Gemma, 51ce isolated repeat | 40/44 | 20/20 | 0 | 2 | 550 / 659 ms |
| MiniCPM5 2.6B Q4_K_M, 51ce | 33/44 | 14/20 | 5 | 12 | 264 / 452 ms |
| Ling Tiny IQ4_XS, 51ce | 33/44 | 15/20 | 2 | 39 | 3046 / 3621 ms |

All three native scene mechanics/roleplay checks pass, but that does not imply
semantic correctness. Timings exclude microphone, rendering, animation and
audible TTS. The cases are small and already inspected, not blind validation.
Reports: `Saved/Benchmarks/SceneReliability/20261013-032518.json`,
`20261013-032559.json`, `20261013-032921.json`, and `20261013-033510.json`.

**Release gate remains open:** investigate the repeated Gemma latency regression
before promoting these artifacts to a public release. Neither new model improves
decision accuracy in this suite. Do not enable scene direction by default or
claim MTP acceleration. Live scene/audio and clean packaged-host checks remain.

An earlier repeat could not save its report because C: ran out of space. Two
duplicate artifact copies from this build were removed, preserving the original
rollback and final stage. The successful repeat above ran afterward. Only about
2 GiB was free at completion; broader disk cleanup needs a separate review.
