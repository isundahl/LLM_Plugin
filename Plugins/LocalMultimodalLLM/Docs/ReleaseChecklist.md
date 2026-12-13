# Release checklist

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Do not rename the descriptor to `1.0.0` or clear its beta flag until every
release gate below is complete.

## v0.3 beta result (2026-10-10)

- All 22 `LocalMultimodalLLM` automation tests passed, including the native
  Gemma benchmark, Parakeet v3 multilingual recognition, Pocket TTS, router,
  Blueprint-surface, and speech-routing coverage.
- Unreal Engine 5.8 clean core builds passed Editor Development, Game
  Development, and Game Shipping. The optional MetaHuman companion passed
  Editor Development and Game Shipping compilation in the host project.
- The filtered Full Starter bundle and Fab Starter Core passed their release
  validators. The final Fab ZIP was extracted and its archive checksum and
  extracted payload were independently revalidated.
- The extracted Fab candidate compiled, cooked, staged, and archived in a
  clean minimal C++ host; its packaged Shipping executable launched and
  remained responsive.
- After upload, verify the final direct-download URL while signed out before
  submitting the Fab update.

## v0.2 beta result (2026-09-04)

- The automatic two-character Router/Character Quick Start was exercised in
  PIE with distinct character sheets and Pocket voices.
- Unreal Engine 5.8 `BuildPlugin` passed Editor Development, Game Development,
  and Game Shipping Win64 targets.
- Router Blueprint surface, existing Blueprint event compatibility, and
  provider-neutral TTS automation tests passed in an isolated host project.
- A clean Full source candidate passed `ValidateDistribution.ps1`.

## Local clean-room result (2026-08-13)

An isolated UE 5.8.1 Win64 project was created with only the assembled Starter
Core directories and a minimal game module. It compiled the plug-in from the
distributed source, passed native Gemma, Parakeet, and four-voice Pocket tests,
then built, cooked, staged, archived, and launched a Shipping package. A
Shipping-only harness also discovered and loaded Gemma from the staged layout
and exited successfully.

This test uncovered and corrected project-relative path duplication in model
discovery and native speech model resolution. It is strong evidence for a
fresh project on the current machine, but it does **not** replace the remaining
external gate: launch the extracted package on a separate Win64 machine without
Visual Studio, Unreal Engine, CUDA, or project development files installed.

## Code and native runtime

- Unreal `BuildPlugin` passes Win64 editor, Development game, and Shipping game builds.
- `PreparePluginRelease.ps1` produces a clean candidate and that candidate passes
  `ValidateDistribution.ps1 -Profile Full`. Raw `BuildPlugin` output is a build
  artifact and intentionally contains `Intermediate` files and an editor PDB;
  do not distribute it unchanged.
- Git LFS integrity passes and every native DLL/import library is from its documented ABI set.
- Automation tests pass in a clean host project.
- A packaged Shipping smoke test passes on a Win64 machine without developer tools installed.
- CPU fallback plus Vulkan and CUDA paths have each passed the explicit
  `LocalLLMDiagnosticBackend` native smoke where suitable hardware exists.

## Starter bundle

- Only the approved Gemma, Parakeet, and Pocket runtime files are present.
- Upstream `test_wavs`, local recordings, benchmark data, and experimental weights are absent.
- `ModelLicenses` contains a license and product-specific notice for every bundled model.
- `SHA256SUMS.txt` covers every shipped weight and tokenizer/model-data file.
- `ValidateStarterBundle.ps1` passes against the final extracted bundle.
- The extracted bundle launches without downloading or moving files manually.

## Product and legal

- The plug-in's Apache 2.0 `LICENSE` and Ian Sundahl / VolleyWorks Studios `NOTICE`
  are present in source, plugin-only, and Starter release archives.
- Release documentation asks projects to include the concise Ian Sundahl /
  VolleyWorks Studios courtesy credit while separately preserving all applicable
  Apache license and NOTICE material.
- Third-party notices and model/voice attributions have been reviewed for the exact release files.
- Version, beta status, compatibility, release notes, archive names, and download sizes are final.
- The quick start has been followed by someone using a clean project rather than the demo project.
- Known limitations distinguish native Shipping providers from development-only Python adapters.
