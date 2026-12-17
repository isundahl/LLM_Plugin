# Local Multimodal LLM 0.6.0 Beta

- **Unreal Engine 5.8 and 5.9 (Win64).** Use the Starter Core and optional
  MetaHuman bridge built for the same engine minor version as your project.
  See [packaging](Packaging.md#engine-versions) for source builds.
- **Group conversations.** Automatic nearby conversations now allow seven
  turns instead of four. The model can stop earlier. Manually configured
  limits are unchanged. When the last delivered line ends in a question,
  a directed exchange budgeted for 2–11 turns can route one extra closing
  answer. The selected character is asked to keep it brief. The model can
  also stop or leave the question to the player. No new Blueprint wiring
  or settings are required. The hard limit is 12 turns per burst.
- **Optional MetaHuman bridge.** Runtime-spawned characters can bind the
  bridge to existing speech without replacing their voice or body animation.
  Existing demo defaults are unchanged.

Dialogue, speaker selection and whether an answer is useful remain
model-dependent. The extra decision is not a guarantee of a reply. Keep
gameplay actions under Unreal's control.

## Downloads and upgrades

Use [Starter Core for UE 5.9 (Win64)](https://downloads.volleyballersvr.com/LocalMultimodalLLM-0.6.0-beta-UE5.9-Fab-Starter-Core-Win64.zip)
or the corresponding engine version on Fab once approved. The
[GitHub release](https://github.com/isundahl/LLM_Plugin/releases/tag/v0.6.0-beta)
provides checksums, notices and optional engine-specific MetaHuman bridges.
The standalone Starter Core contains the weights; a Git checkout does not.

Back up project changes, close Unreal and replace the previous plug-in
rather than merging old source or generated files. Keep project assets and
custom models. Rebuild using the project's engine. If upgrading the project
itself to 5.9, use the 5.9 target defaults (`BuildSettingsVersion.V8`) in its
game and editor targets. Do not apply that change to a 5.8 project.

## Installing on UE 5.8

For a manual installation without a second full Starter download:

1. With Git LFS installed, check out `v0.6.0-beta` and run `git lfs pull`.
   The source descriptor targets 5.8.0. Use the
   [Core preparation command](Packaging.md#engine-versions) with
   `-EngineVersion 5.8` and a fresh output directory.
2. Place the prepared `LocalMultimodalLLM` folder under `<Project>/Plugins/`.
   Copy only `LocalMultimodalLLM/Models/` from the 5.9 Starter into that plug-in,
   or use the unchanged [model-only pack](https://downloads.volleyballersvr.com/supplementary/v0.5.0-beta/LocalMultimodalLLM-0.5.0-beta-Starter-Model-Pack.zip)
   at the project root. Retain the notices.
3. Enable Local Multimodal LLM and Audio Capture. Regenerate project files and
   compile with UE 5.8. If needed, use the **5.8** MetaHuman bridge.

The 5.8 and 5.9 Starter builds share model weights and native libraries,
not Unreal-generated binaries.
