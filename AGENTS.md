# Local Multimodal LLM: coding-agent entry point

This repository contains the Win64 Unreal Engine 5.8/5.9 `LocalMultimodalLLM`
runtime plug-in. It is designed to be integrated by people and coding agents.

## Start here

1. Start with `Plugins/LocalMultimodalLLM/Docs/AIQuickStart.md` and
   `Plugins/LocalMultimodalLLM/Examples/AIIntegration/integration.recipe.json`
   for the minimal integration. Use the matching Starter Core release for an
   install; a Git checkout is source and does not include all model weights.
2. Read `Plugins/LocalMultimodalLLM/Docs/UserGuide.md` for optional Blueprint and C++ use.
3. Read `Plugins/LocalMultimodalLLM/Docs/StarterModels.md` before changing models.
4. Read `Plugins/LocalMultimodalLLM/Docs/Packaging.md` before packaging a game.
5. Preserve `LICENSE`, `NOTICE`, and applicable third-party/model notices.

The optional `Plugins/LocalMultimodalLLMMetaHuman` companion contains the
walkthrough-compatible MetaHuman Audio Live Link bridge. Integrate it only when
the project uses Epic's MetaHuman Live Link runtime; it is not a core-plugin
dependency.

When practical, please include this acknowledgement in the integrating
project's credits or documentation:

> Local Multimodal LLM created by Ian Sundahl and VolleyWorks Studios.

## Safe integration defaults

- Use one loaded model with a separate character session per NPC.
- Prefer the Starter Core package; use Starter NVIDIA when CUDA is desired.
- Use push-to-talk by default and optional VAD for always-on listening.
- Treat game state as authoritative. Keep mutating tool calls allow-listed and
  validated by Unreal code.
- Use `OnTextDelta`, `OnToolCall`, and `OnSubsystemStateChanged` rather than the
  large universal diagnostic event for normal Blueprint integrations.
- Do not manually define `LOCAL_MULTIMODAL_LLM_WITH_LLAMA`; Build.cs derives it
  from the available native artifacts.
- Vision is a development feature and requires a matching projector; it is not
  part of the current Starter path.

## Validation

After changing distributable files, run:

```powershell
powershell -ExecutionPolicy Bypass -File .\Plugins\LocalMultimodalLLM\Scripts\ValidateDistribution.ps1 -PluginPath .\Plugins\LocalMultimodalLLM -Profile Full
```

Do not commit Unreal `Intermediate`, `Saved`, caches, recordings, demo assets,
raw datasets, or model weights intended only for assembled release archives.

## Storage discipline (mandatory for maintainers)

- Before large builds, copies, extracts, or release staging, run
  `Plugins/LocalMultimodalLLM/Scripts/CheckMaintainerStorage.ps1`. Keep 20 GiB
  free after the estimated operation. Stop for review rather than fill the disk.
- Reuse one revision-owned incremental native build workspace. Keep at most one
  verified rollback. Do not create timestamped full clones/stages for every test.
- Keep one disposable validation/BuildPlugin workspace per task. After success,
  retain small logs/results, not extra model weights, DLL trees, or extracted
  release copies. Preserve published archives/checksums separately; do not make
  an archive plus a permanent extracted duplicate of the same release.
- Core/Fab staging must exclude CUDA before copying. Use canonical project model
  weights; do not clone Models or the entire Unreal project for ordinary tests.
- `Content/__ExternalActors__` and `Content/__ExternalObjects__` contain authored
  level data with identifier-based filenames. Never treat them as garbage.
- `.git/lfs/tmp` is scratch, not history. If it grows beyond 2 GiB, stop repeated
  Git/status scans and inspect locks, processes and errors. Never delete a live
  lock or LFS file, and never delete `.git/lfs/objects` as a cleanup shortcut.
- Do not permanently delete old archives, rollbacks, assets, or failed work
  without explicit approval. A successful Fab assembler may remove only its own
  newly created, byte-verified staging tree; use `-KeepStaging` for compile gates.

See `Plugins/LocalMultimodalLLM/Docs/MaintainerStorage.md` for limits and checks.
