# Fab listing worksheet

This is copy-ready publisher material for Local Multimodal LLM v0.3.0. Replace
only the fields marked `TODO` after the publisher account is approved.

## Product identity

**Title:** Local Multimodal LLM

**Publisher:** VolleyWorks Studios

**Category:** Tools & Plugins

**Distribution method:** Unreal Engine Code Plugin

**Engine version:** Unreal Engine 5.8

**Platforms:** Win64 development and Win64 packaged games

**Recommended launch license and price:** Standard license, Free

**Created with AI:** Yes

**Mature content:** No

**NoAI:** Off. This project is intentionally documented for discovery and use
by coding agents. The licenses embedded in the product remain authoritative.

## Short summary

Build private offline NPC conversations in Unreal Engine with local GGUF
inference, speech input/output, per-character memory, safe actions, and a
ready-to-run starter model stack.

## Description

Local Multimodal LLM is a native Win64 Unreal Engine code plug-in for private,
offline AI characters. It provides the runtime pieces needed to turn player
speech or text into locally generated, voiced NPC dialogue without requiring a
cloud inference service.

The Fab Starter Core download is self-contained and includes a preconfigured
Gemma 4 E2B text model, Parakeet speech recognition, Pocket TTS, four starter
voice references, CPU and Vulkan inference backends, and matching native DLLs.

### Core features

- Manifest-driven GGUF discovery and local llama.cpp inference
- One loaded model with isolated sessions and memory for multiple characters
- Automatic character registration, session creation, recipient selection,
  per-character voice selection, and spoken-response routing
- Streamed subtitles and sentence-level speech queuing
- Native push-to-talk or optional voice-activity detection
- Native Parakeet STT and Pocket TTS through sherpa-onnx
- Character sheets, grounded world context, compacted conversation memory,
  relationship criteria, and controlled dynamic lore
- Typed, allow-listed Unreal tool calls with explicit game-code validation
- Recipient routing based on explicit target, facing, active conversation, and
  proximity
- Configurable guard patterns, contextual speech vocabulary, rollback, and
  provider-neutral speech interfaces
- Blueprint-facing components plus a documented public C++ API
- Checksums, agent instructions, and a machine-readable integration recipe

### Minimal integration

Enable Local Multimodal LLM and Unreal's built-in Audio Capture plug-in and
compile the project once. Add one Local LLM Conversation Router to a persistent
manager, add one Local LLM Character component and character sheet to each NPC,
then connect push-to-talk Pressed and Released to the router. Model loading,
character registration, isolated sessions, voice selection, and speech queuing
are automatic with the Starter defaults.

### Important scope

This beta release supports Unreal Engine 5.8 on Win64. Starter Core includes
CPU and Vulkan; CUDA is a separate optional accelerator. CPU fallback works but
can be substantially slower. Vision has an experimental C++/Blueprint path but
requires a developer-supplied matching projector and is not part of the
preconfigured starter stack. MTP speculative decoding is not enabled in v0.3.

Local models remain nondeterministic. Games must keep authoritative state and
validate every mutating action in Unreal code. The MetaHuman characters,
environment, animations, facial-animation assets, Qwen, and NeuTTS shown in the
demonstration are integration examples and are not included in this product.
The walkthrough-compatible MetaHuman Audio Live Link bridge is maintained as a
separate optional source companion in the public repository; it requires
Epic's MetaHuman Live Link runtime and contains no MetaHuman character assets.

Third-party runtime, model, and voice usage is disclosed separately through
Fab's Third Party Software Declaration process.

## Technical information (copy this complete block into Fab)

**Features:** Local GGUF inference; streamed text; isolated multi-character
sessions and memory; native push-to-talk/VAD; Parakeet STT; Pocket TTS;
Blueprint-facing character sheets, relationship context, recipient routing,
grounded lore, rollback, and allow-listed Unreal tool calls.

**Code Modules:**

- `LocalMultimodalLLM` — Runtime
- `LlamaCpp` — External
- `SherpaOnnx` — External

**Number of Blueprints:** 0 (the supplied C++ components, events, functions,
data assets, and settings are exposed for use in customer Blueprints)

**Number of C++ Classes:** 13 reflected `UCLASS` types

**Network Replicated:** No

**Supported Development Platforms:** Windows: Yes; Mac: No

**Supported Target Build Platforms:** Win64

**Documentation Link:** https://github.com/isundahl/LLM_Plugin/blob/main/Plugins/LocalMultimodalLLM/Docs/UserGuide.md

**Example Project:** Not included

**Important/Additional Notes:** Unreal Engine 5.8 code plug-in. Requires
Unreal Engine's built-in Audio Capture plug-in for microphone
input. One source compile is required after installation. Starter Core includes
Gemma 4 E2B IT QAT Q4 GGUF, Parakeet TDT 0.6B v3 INT8, Pocket TTS
INT8 with four starter references, and CPU/Vulkan inference. Runtime network
access and Python are not required. CUDA 12 is a separate optional accelerator.
CPU fallback can be substantially slower. Vision is experimental and requires
a developer-supplied matching projector. The archive is approximately 3.32
GiB and includes no demo map or demonstration assets.

## Suggested tags

Select only tags that exist in Fab's picker:

- Blueprint
- Scripts
- Procedural
- MetaSounds, only if Fab treats the exposed audio-bus integration as eligible

Search phrases are already present naturally in the title and description:
local LLM, offline AI, NPC dialogue, AI characters, speech to text, text to
speech, function calling, character memory, and Unreal Engine.

## Public links

- Documentation: https://github.com/isundahl/LLM_Plugin/blob/main/Plugins/LocalMultimodalLLM/Docs/UserGuide.md
- AI-agent Quick Start: https://github.com/isundahl/LLM_Plugin/blob/main/Plugins/LocalMultimodalLLM/Docs/AIQuickStart.md
- Source: https://github.com/isundahl/LLM_Plugin
- Support: https://github.com/isundahl/LLM_Plugin/issues
- Privacy: https://github.com/isundahl/LLM_Plugin/blob/main/Plugins/LocalMultimodalLLM/Docs/Privacy.md
- Demonstration video: TODO: public YouTube URL
- Project File Link: TODO: direct no-login ZIP URL

## Version notes for reviewers

Version 0.3 beta update for Unreal Engine 5.8 Win64. The supplied project-file ZIP
contains exactly one self-contained code plug-in folder. It includes source,
Config, Content, Resources, native CPU/Vulkan and speech runtimes under the
clearly marked `Source/ThirdParty` folders, the approved
Gemma/Parakeet/Pocket starter weights, four starter voices, and checksums. All
plug-in assets are beneath the single `Content/LocalMultimodalLLM` pack folder.
Per Fab review requirements, the marketplace archive does not contain external
EULA, license, notice, privacy/policy, or conduct files; third-party usage is
declared through Fab's separate declaration form. It contains no password,
top-level `Binaries`, `Build`,
`Intermediate`, or `Saved` directory, CUDA payload, Python runtime, Python
sidecar provider source, PowerShell scripts, test recordings, maintainer
automation-test sources, MetaHumans, demo environment, PDBs, or
project-specific assets.

Expected SHA-256 for the submitted ZIP must match its adjacent `.sha256` file.
The direct download must work without a host login or access request.

## Media checklist

Fab requires a thumbnail and at least one gallery image. Gallery images must be
at least 1920x1080, JPEG or PNG, and less than 3 MB each.

Recommended order:

1. Product overview/title card
2. Live Taro conversation with relationship UI visible
3. Live Ada conversation with subtitles visible
4. A second character/session example
5. Optional architecture or Blueprint screenshot
6. Public demonstration video

Add this disclaimer to an image caption or the description:

> Demonstration environment, MetaHumans, animations, facial-animation setup,
> and optional model/provider stacks are not included.

## Third-party software declaration worksheet

Fab separately requires the publisher to submit its Third Party Software
Declaration form when **This product uses third party software** is selected.
Use the public source repository's `THIRD_PARTY_NOTICES.md` and the publisher's
model records as the declaration inventory. These records are not copied into
the Fab product archive. The v0.3 Starter Core submission includes:

- llama.cpp / ggml / libmtmd, pinned commit recorded in `Source/ThirdParty/LlamaCpp/Version.txt`, MIT license;
- sherpa-onnx `1.13.2`, Apache 2.0;
- ONNX Runtime, MIT;
- Gemma 4 E2B IT QAT GGUF, Apache 2.0;
- Parakeet TDT 0.6B v3 INT8, CC BY 4.0;
- Pocket TTS INT8 model assets, CC BY 4.0;
- four Voice-Zero reference recordings, CC0.

CUDA, NeuTTS, Chatterbox, EARS, Expresso, MetaHumans, and the demonstration
environment are not included in Starter Core. Complete Fab's form at
https://epicgames.formstack.com/forms/third_party_software_declaration_form and
retain the confirmation with the release records before resubmitting.

