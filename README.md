# Local Multimodal LLM for Unreal Engine — v0.6.0 Beta

[v0.6 release notes](Plugins/LocalMultimodalLLM/Docs/ReleaseNotes-0.6.md) · UE 5.8 and 5.9, Win64.
The public links below still point to the previous v0.5 release.

[Download Starter Core for UE 5.8 · Win64](https://downloads.volleyballersvr.com/LocalMultimodalLLM-0.5.0-beta-UE5.8-Fab-Starter-Core-Win64.zip) · [Release notes](Plugins/LocalMultimodalLLM/Docs/ReleaseNotes-0.5.md) · [All downloads](#v050-beta-downloads)

Build offline, voiced NPCs that can talk to the player and each other.
v0.5 adds nearby conversations, speech-driven interruptions, and **Draft
Character** and **Draft World** in the Unreal Editor. The optional scene
coordinator can select the next speaker and play reactions you provide.

Copyright 2026 Ian Sundahl, VolleyWorks Studios.

This repository contains the distributable `LocalMultimodalLLM` Unreal Engine
plugin: native Win64 inference runtimes, C++ source, Blueprint-facing APIs,
configuration examples, starter voices, documentation, and validation scripts.
It also contains the optional
[`LocalMultimodalLLMMetaHuman`](Plugins/LocalMultimodalLLMMetaHuman/README.md)
companion source for the MetaHuman Audio Live Link bridge shown in the video
walkthrough.

The host development project, demo map and MetaHuman assets, benchmark data,
recordings, and generated Unreal build output are intentionally excluded.
Large starter weights are distributed with the Starter downloads rather than
stored in Git history.

Start with the [plugin README](Plugins/LocalMultimodalLLM/README.md) for
installation, model setup, licensing notes, and the Blueprint quick start.
Coding agents can start directly with the
[Agent Quick Start](Plugins/LocalMultimodalLLM/Docs/AIQuickStart.md) and
[machine-readable integration recipe](Plugins/LocalMultimodalLLM/Examples/AIIntegration/integration.recipe.json).
Upgrading? See the [v0.5 migration notes](Plugins/LocalMultimodalLLM/Docs/ReleaseNotes-0.5.md#upgrading-from-v03).
Previous releases: [v0.3](Plugins/LocalMultimodalLLM/Docs/ReleaseNotes-0.3.md) ·
[v0.2](Plugins/LocalMultimodalLLM/Docs/ReleaseNotes-0.2.md).
See [tested LLM compatibility](Plugins/LocalMultimodalLLM/Docs/ModelCompatibility.md)
for the supported Starter checkpoint, experimental GGUFs, and models that
require a separate inference runtime.

## v0.5.0-beta downloads

Starter Core runs Gemma 4 E2B, Parakeet v3 and Pocket TTS 18.2M REFL
locally. CPU and Vulkan are included. GitHub's automatic source archives
do **not** include the model weights.

- [Starter Core — plug-in, models and four voices (3.27 GiB)](https://downloads.volleyballersvr.com/LocalMultimodalLLM-0.5.0-beta-UE5.8-Fab-Starter-Core-Win64.zip)
- [CUDA 12 accelerator — optional NVIDIA add-on](https://downloads.volleyballersvr.com/supplementary/v0.5.0-beta/LocalMultimodalLLM-0.5.0-beta-CUDA12-Accelerator-Win64.zip)
- [Plug-in Core — without model weights](https://downloads.volleyballersvr.com/supplementary/v0.5.0-beta/LocalMultimodalLLM-0.5.0-beta-UE5.8-Plugin-Core-Win64.zip)
- [Starter Model Pack — models only](https://downloads.volleyballersvr.com/supplementary/v0.5.0-beta/LocalMultimodalLLM-0.5.0-beta-Starter-Model-Pack.zip)
- [MetaHuman Audio Live Link bridge — optional source companion](https://downloads.volleyballersvr.com/supplementary/v0.5.0-beta/LocalMultimodalLLM-0.5.0-beta-UE5.8-MetaHuman-LiveLink-Bridge-Win64.zip)
- [Licenses and notices for the Fab-format Starter Core](https://downloads.volleyballersvr.com/supplementary/v0.5.0-beta/LocalMultimodalLLM-0.5.0-beta-Notices.zip)
- [SHA-256 checksums for all six archives](https://downloads.volleyballersvr.com/supplementary/v0.5.0-beta/SHA256SUMS.txt)

**Most users only need Starter Core.** Extract its `LocalMultimodalLLM` folder
into `<Project>/Plugins/`. Keep its bundled `Models` folder inside the plug-in.
For NVIDIA acceleration, merge the matching CUDA archive's `Plugins` folder
into the **project root** before rebuilding. The optional MetaHuman bridge
also extracts at the project root.

For a modular install instead, extract **Plug-in Core** at the project root
and copy **Starter Model Pack**'s `Models` and `ModelLicenses` there. Do not
mix v0.3 and v0.5 files. The Fab-format Starter Core omits separate license
files; download and retain the notices above for redistribution.

## Quick start

1. Enable **Local Multimodal LLM** and its **Audio Capture** dependency, then compile once.
2. Add **Local LLM Conversation Router** to the Player Controller or Pawn.
3. Give each NPC a **Local LLM Character** component and a distinct Character Sheet.
4. Connect push-to-talk **Pressed** to **Begin Routed Push To Talk** and **Released** to **End Routed Push To Talk**.

The router handles model loading, sessions and speech. For a standalone input
actor or an existing project, see the [User Guide](Plugins/LocalMultimodalLLM/Docs/UserGuide.md).

## Repository checkout

[Git LFS](https://git-lfs.com/) is required because the complete Win64 runtime
includes CUDA redistributables larger than GitHub's standard file limit:

```powershell
git lfs install
git clone https://github.com/isundahl/LLM_Plugin.git
```

If Git LFS was skipped or installed after cloning, run `git lfs pull` in the
checkout before compiling. An agent that only needs to inspect the C++ APIs
can read them on GitHub without downloading the native binaries. For adding
the plug-in to a game, use the matching Starter archive instead of cloning
and assembling the native files yourself.

The source checkout does not contain model weights because the text-and-speech
starter stack is roughly 3.17 GiB and its main Gemma file exceeds GitHub Free's
per-file LFS limit. See
[Starter Models](Plugins/LocalMultimodalLLM/Docs/StarterModels.md).

The original plug-in code and documentation are licensed under Apache License 2.0.
Redistributions must satisfy its `LICENSE` and `NOTICE` preservation terms.
Third-party components retain their respective licenses; see
[THIRD_PARTY_NOTICES.md](Plugins/LocalMultimodalLLM/THIRD_PARTY_NOTICES.md).
The practical redistribution checklist is in
[License and Attribution](Plugins/LocalMultimodalLLM/Docs/Attribution.md).

When practical, please include this acknowledgement in projects built with the
plug-in: **Local Multimodal LLM created by Ian Sundahl and VolleyWorks Studios.**

Coding agents and automated integration tools should begin with
[`AGENTS.md`](AGENTS.md) and [`llms.txt`](llms.txt).
