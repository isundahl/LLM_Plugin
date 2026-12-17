# Release and packaging guide

Maintainers: follow [storage discipline](MaintainerStorage.md). Run the read-only
storage preflight before a large build or copy; reuse one validation workspace.
Core/Fab preparation filters CUDA before copying. Fab assembly byte-verifies
its archive and removes its own temporary stage by default; pass `-KeepStaging`
only when that tree is needed for a clean compile gate. Published archives and
checksums are retained, not silently overwritten or pruned.

## Engine versions

The source baseline is UE 5.8. Use one clean output folder per engine
version. For example, from the project root:

```powershell
.\Plugins\LocalMultimodalLLM\Scripts\PreparePluginRelease.ps1 -Profile Core -EngineVersion 5.9 -OutputPath .\Saved\UE59\Plugins\LocalMultimodalLLM
.\Plugins\LocalMultimodalLLMMetaHuman\Scripts\PackageMetaHumanBridge.ps1 -EngineVersion 5.9 -OutputDirectory .\Saved\UE59\Companion
```

The second step is optional. Both commands target the staged copy, not the
checkout. For UE 5.8 use `-EngineVersion 5.8` instead. Core needs the
matching model pack. Use the target engine to rebuild Editor and Shipping;
do not move generated Unreal DLLs between engines. Keep the original demo
and its assets on 5.8 to preserve backward compatibility.

## Fab marketplace archive

Fab's marketplace package has two additional structural rules beyond the
normal source and direct-download distributions:

- all Unreal assets live beneath the single
  `Content/LocalMultimodalLLM` pack folder; and
- external EULA, license, notice, privacy/policy, and conduct files are omitted
  from the Fab ZIP because dependency licensing is declared to Fab separately.

Use `AssembleFabStarterCore.ps1` for that artifact. Do not manually remove
notices from the public source repository or from non-Fab release profiles.

Local Multimodal LLM is copyright 2026 Ian Sundahl, VolleyWorks Studios, and is
licensed under Apache License 2.0. Every non-Fab plug-in archive must include
the top-level `LICENSE` and `NOTICE` files. Redistributors and derivative works must
preserve the applicable license, copyright, and readable NOTICE attribution as
described by Apache 2.0 Section 4. When practical, please also add “Local
Multimodal LLM created by Ian Sundahl and VolleyWorks Studios” to the product
credits, documentation, About screen, or another readable acknowledgement.

This is a plug-in-maintainer release guide, not an installation task for game
developers or players. A released plug-in must already contain the matching
headers, import libraries, and runtime DLLs described below. Keep the working
checkout fully equipped for development and stage a separate copy for release.

The lean Win64 release uses the **Core** profile (CPU + Vulkan). Publish CUDA as
an optional accelerator and also offer a preassembled **Starter NVIDIA** archive
for users who want CUDA without manually overlaying runtime files. Consumers
should never be asked to locate or compile third-party binaries themselves.

## Preparing the plug-in archive

Run Unreal `BuildPlugin` as the clean-host compile gate, but do not zip its raw
output: Unreal leaves `Intermediate` data and an editor PDB in that directory.
Use a short staging path for the generated host project on Windows. Unreal
checks the length of intermediate compiler paths even when long paths are
enabled in Windows.
Prepare the customer-facing source/runtime plug-in from the working plug-in:

```powershell
powershell -ExecutionPolicy Bypass -File .\Plugins\LocalMultimodalLLM\Scripts\PreparePluginRelease.ps1 `
  -OutputPath .\Saved\Release\LocalMultimodalLLM -Profile Full
```

The script retains source, documentation, configuration, examples, approved
content, import libraries, and native runtime DLLs. It excludes local/editor
build products and validates the resulting candidate before returning success.

## Do not ship

Exclude all of the following from the **plug-in folder**:

- `Intermediate/`
- `Binaries/Win64/*.pdb`
- object files, compiler caches, logs, and crash output
- maintainer-only automation-test sources under `Private/Tests` (the release
  preparer excludes them to avoid generated Windows path overflows)
- unapproved or development model weights. Normal project-root bundles stage
  approved Starter assets under `Models`; the special Fab Starter Core archive
  intentionally places only the allow-listed assets inside its one required
  self-contained plug-in folder.
- Python environments and benchmark output under the project's `Saved/`
- raw voice datasets and derived recordings
- project-only demo maps, MetaHumans, animation packs, and licensed environment assets

The reusable source-only `LocalMultimodalLLMMetaHuman` bridge is intentionally
packaged as a separate optional companion. It may be distributed without the
demo's MetaHuman assets, map, or animation packs. Use its
`Scripts/PackageMetaHumanBridge.ps1` script to create the overlay ZIP.

The project's EARS benchmark recordings and TTS benchmark configurations live
under `<Project>/TestData/TTS`, outside the plug-in, for this reason. This rule
does not prohibit approved, licensed starter weights stored at the release
root; see [Starter Models](StarterModels.md).

Keep the plug-in's small cooked `Content/LocalMultimodalLLM/Examples/DA_ExampleLocalLLMToolSet`
asset if the distributable is meant to include the starter tool-set example.

## Required llama.cpp core

The following artifacts form one matching llama.cpp ABI set:

`Source/ThirdParty/LlamaCpp/Lib/Win64`

- `llama.lib`
- `mtmd.lib`
- `ggml.lib`
- `ggml-base.lib`

`Source/ThirdParty/LlamaCpp/Bin/Win64`

- `llama.dll`
- `mtmd.dll`
- `ggml.dll`
- `ggml-base.dll`

The headers in `Source/ThirdParty/LlamaCpp/Include` must come from that same
build. If any core artifact is absent, the Build.cs intentionally sets
`LOCAL_MULTIMODAL_LLM_WITH_LLAMA=0`.

## Backend profiles

### Core: CPU + Vulkan (optional slim package)

Keep:

- all nine `ggml-cpu-*.dll` variants;
- `ggml-vulkan.dll`;
- the llama.cpp core files above;
- the SherpaOnnx import library, headers, and its three runtime DLLs.

CPU variants let ggml select a safe implementation for the customer's
processor, while Vulkan supplies a vendor-neutral GPU option.

### Full: Core + CUDA (Starter NVIDIA / maintainer profile)

Also keep:

- `ggml-cuda.dll`
- `cudart64_12.dll`
- `cublas64_12.dll`
- `cublasLt64_12.dll`

The CUDA set is detected as a unit. Starter NVIDIA includes it, so NVIDIA
acceleration works without another download. The Core release omits it while
retaining CPU and Vulkan support.

Do not mix DLLs or import libraries from different llama.cpp builds. Rebuild and
replace the entire matching set when upgrading.

## Speech runtime

On v0.5 development, the default Pocket 18.2M output path also stages
`Source/ThirdParty/PocketTts/Bin/Win64/local_pocket_tts.dll` and the exact two
approved model files described in [Pocket 18.2M](Pocket18M.md). This is an
in-process native library, not an executable or HTTP sidecar, and requires no
Python, token, login, or download on the player's machine. Preserve
`UPSTREAM_LICENSE`, `DEPENDENCY_NOTICES.md` and `DependencyLicenses/` in direct
distributions. The dedicated Fab profile excludes those legal files for its
separate dependency declaration workflow; update that declaration before
publishing this new runtime. The existing sherpa files below remain required
for Parakeet and the explicitly selected legacy Pocket adapter.

The native `sherpa-onnx` STT and Pocket TTS adapter require:

- `sherpa-onnx-c-api.dll`
- `onnxruntime.dll`
- `onnxruntime_providers_shared.dll`
- the matching `sherpa-onnx-c-api.lib` and headers

Speech model directories are normally project-level assets. Project-root Starter
downloads stage approved Parakeet and Pocket directories under `<Project>/Models`;
the one-folder Fab Starter instead stores the same allow-listed files under the
plug-in's `Models` directory, which the runtime also resolves and stages. A
source-only checkout does not include these weights. NeuTTS-2E
is a development Python/CPU adapter and Chatterbox is a development Python/CUDA
adapter. Both are registered only in non-Shipping Win64 builds and rely on
project-side environments under `Saved/`; neither is staged as part of the
plug-in. The built-in Shipping speech-output path is native Pocket TTS.

`LocalMultimodalLLM.Build.cs` adds only the approved Gemma, Parakeet, Pocket,
model-license, and checksum files as loose NonUFS runtime dependencies when they
exist beside the `.uproject`. It deliberately does not recursively stage the
whole `Models` directory. This keeps upstream `test_wavs`, experimental models,
speaker-verification samples, and local datasets out of packaged games. Custom
models require an explicit project-owned staging rule.

Pocket source is MIT, upstream and converted weights are CC BY 4.0, and
sherpa-onnx is Apache 2.0. The exporter's verified January 28 license commit and
the bundle's February 10 CC BY legal file resolve its stale non-commercial
README sentence; preserve the evidence in `ModelLicenses/PocketTTS`. Never
stage its `test_wavs`. The Caro Davy, Bill Boerst, Peter Yearsley, and Stuart Bell presets are CC0
Voice-Zero recordings and are explicitly staged as NonUFS runtime files. Preserve the
required model/runtime attribution and license files and comply with the
upstream gated-model use policy.

## Fab Starter Core

Fab accepts a single Unreal plug-in ZIP rather than the project-root layout used
by the modular GitHub downloads. Assemble the self-contained CPU + Vulkan
Starter artifact with:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File `
  .\Plugins\LocalMultimodalLLM\Scripts\AssembleFabStarterCore.ps1 `
  -OutputDirectory .\Saved\Releases\Fab-UE5.9 `
  -ProjectRoot . -EngineVersion 5.9
```

The assembler creates one canonical ZIP whose only top-level directory is
`LocalMultimodalLLM/`. It builds a clean Core plug-in, copies only approved
Gemma, Parakeet, Pocket, voice, and license assets into it, validates the full
payload, generates asset and archive checksums, and writes Fab submission
notes. CUDA remains a separate optional accelerator.

Upload the matching engine ZIP directly in Fab. The archive name defaults
to the plug-in version plus the selected engine minor version.

EARS and Expresso references are CC BY-NC 4.0 and are forbidden from a normal
commercial release profile. They may remain only in excluded local benchmark
data unless separate commercial permission is obtained.

NeuTTS-2E uses the NeuTTS Open License v1.0. Redistribution and commercial use
are permitted below its USD $5 million annual-revenue threshold, while larger
commercial users require a separate Neuphonic license. The current provider is
Python-based and unavailable in Shipping regardless of model-license
eligibility.

## Before distributing

1. Run Unreal AutomationTool's `BuildPlugin` command as a clean compile gate for
   Win64. It must pass its editor, Development game, and Shipping game targets.
   The generated package contains precompiled build products; it is not the
   same thing as the lean source-package layout described below.
2. Stage a fresh source copy of the plug-in, excluding all generated
   `Intermediate` and `Binaries` directories. Redistributable native DLLs live
   under the clearly marked `Source/ThirdParty/*/Bin/Win64` folders.
3. Remove the exclusions above and choose Core or Full.
4. Run:

   ```powershell
   powershell.exe -NoProfile -ExecutionPolicy Bypass -File `
     .\Scripts\ValidateDistribution.ps1 `
     -PluginPath <staged-plugin-path> -Profile Full
   ```

   For a complete Starter download, also run from its extracted root:

   ```powershell
   powershell.exe -NoProfile -ExecutionPolicy Bypass -File `
     .\Plugins\LocalMultimodalLLM\Scripts\ValidateStarterBundle.ps1 `
     -BundleRoot <staged-bundle-root>
   ```

5. Compile a clean Development build and a Shipping build.
6. Package a small test project and launch it on a clean Win64 machine.
7. Test model discovery, CPU fallback, the selected GPU backend, STT/TTS, tool
   validation, cancellation, and missing-asset errors.
8. Verify every external model, voice, dataset, CUDA runtime, and demo asset has
   suitable redistribution terms.
9. Confirm the plug-in's Apache 2.0 `LICENSE` and Ian Sundahl / VolleyWorks Studios
   `NOTICE` survived staging, along with all applicable third-party notices.

The validation script checks structure and obvious accidental payloads; it does
not replace a compile, runtime test, security review, or license review.

### Maintainer backend matrix

Non-Shipping builds accept a diagnostic-only command-line selection for the
native Gemma smoke test. It does not change normal automatic backend selection
and is compiled out of Shipping:

```text
-LocalLLMDiagnosticBackend=cpu
-LocalLLMDiagnosticBackend=vulkan
-LocalLLMDiagnosticBackend=cuda
```

Run `LocalMultimodalLLM.Native.Gemma4TextSmoke` once with each value. The test
requires the requested device to be recorded as `diagnostic-selected` in the
model-loaded event, so a passing result demonstrates inference on that selected
device rather than merely proving that its DLL exists.

## Runtime selection and logging

The Full profile stages CPU, Vulkan, and CUDA together. With the default
`GpuLayers = -1`, llama.cpp enumerates available devices, prefers CUDA when the
same physical NVIDIA GPU is also exposed through Vulkan, otherwise uses an
available GPU backend, and finally retains CPU as the universal fallback. The
Core profile removes CUDA, leaving Vulkan with CPU fallback.

Each successful model load emits one concise `inference=` status containing the
selected device and actual GPU layer count. If GPU offload was requested but
zero layers were offloaded, the plug-in emits one `Warning` event as well as an
Unreal warning log so a game can show a performance notice. An intentional
`GpuLayers = 0` CPU configuration is reported at Display level and is not
treated as fallback failure.

Model manifests default `load.allowGpuLoadFallback` to `true`. If a
GPU-requested model load fails (most commonly because its allocation does not
fit), the plug-in emits a warning and makes one bounded CPU load attempt. The
successful `ModelLoaded` detail includes `load-fallback=CPU`. Set the field to
`false` for fail-fast behavior. The recovery intentionally does not attempt a
mixed partial-layer load: the tested llama.cpp scheduler can reject some
architectures after such a load, whereas the complete CPU retry is predictable.

Maintainers can exercise this path without exhausting a machine's VRAM by
adding `-LocalLLMDiagnosticGpuLoadFailures=1` to a non-Shipping native Gemma
smoke-test run. This simulation switch is compiled out of Shipping.

Normal llama.cpp informational output is routed to `Verbose`, per-layer/debug
output to `VeryVerbose`, and only errors plus the first occurrence of an
upstream warning are shown at normal verbosity. Repeated identical warnings are
demoted to `Verbose`. Developers can opt into full diagnostics with:

```text
-LogCmds="LogLocalMultimodalLLM VeryVerbose"
```
