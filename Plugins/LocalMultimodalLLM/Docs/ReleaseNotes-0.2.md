# Local Multimodal LLM 0.2.0-beta release notes

Version 0.2 is the current Unreal Engine 5.8 Win64 beta. It keeps the v0.1
low-level Blueprint and C++ APIs while adding a substantially smaller default
graph for multi-character spoken dialogue.

## New default character architecture

- Add one **Local LLM Conversation Router** to a persistent player,
  controller-owned actor, or standalone dialogue-manager actor.
- Add one **Local LLM Character** component and character sheet to each NPC.
- The router loads one shared model, discovers registered characters, and
  creates one isolated session per character.
- Validated generated sentences are routed automatically to the matching
  actor-attached speech component. The default path no longer requires manual
  `Create Character Session`, `OnTextDelta`, TTS-request construction, or
  `Queue Speech` wiring.
- Routed push-to-talk selects and freezes at most one ready recipient using
  view direction, retained focus, proximity, hearing range, and an ambiguity
  margin. Explicit character targeting remains available.
- Nearby registered characters receive optional hearing/attention events
  without automatically starting additional inference or response chains.

A standalone router actor is supported. It uses Player 0's camera viewpoint by
default, but it must be enabled to receive Player 0 input if its own Blueprint
contains the push-to-talk key event. Set **Attention Source Actor** for VR,
third-person, split-screen, or custom-camera targeting.

## Multi-character Pocket TTS

- Pocket TTS supports request-level voice selection and per-character voice
  profiles while compatible components share one heavyweight native model
  runtime.
- Four bundled CC0 voice IDs resolve without manual reference paths:
  `pocket-caro-davy`, `pocket-bill-boerst`, `pocket-peter-yearsley`, and
  `pocket-stuart-bell`.
- Voice references and native embeddings are cached across character switches,
  and the selected character's voice can be prewarmed when addressed.
- Actor-attached speech components keep session, character, voice, spatial
  playback, and optional facial-animation routing together.

## Optional MetaHuman companion

`LocalMultimodalLLMMetaHuman` is an optional source companion that sends Local
LLM TTS PCM into a MetaHuman Audio Live Link subject. It is not a dependency of
the core plug-in and contains no Epic MetaHuman characters, maps, animations,
or model assets. See its adjacent README for setup and packaged-build testing.

## Starter and Shipping boundaries

- Starter Core remains the normal self-contained CPU/Vulkan package with
  Gemma 4 E2B, Parakeet STT, native Pocket TTS, and starter voices.
- The CUDA 12 archive remains an optional accelerator overlay.
- Python NeuTTS-2E and Chatterbox adapters are development-only and are not
  registered in Shipping builds. Native Pocket is the supported Shipping TTS
  path.
- Vision remains a development feature requiring a custom compatible manifest
  and matching projector; the v0.2 Starter profile does not include one.

## Compatibility and migration

Existing v0.1 manual graphs remain supported. `VoiceId` plus
`SpeakerReferencePath`, explicit session creation, direct `SessionId`
submission, `OnTextDelta`, manual TTS request construction, and `Queue Speech`
remain available for custom schedulers and non-character audio.

For a normal embodied NPC integration, migrate incrementally:

1. Add the router and one character component per NPC.
2. Move each NPC's stable identity and voice ID into its character sheet.
3. Replace manual session maps with the component's automatically assigned
   session.
4. Replace the manual text-delta-to-TTS graph with automatic character speech.
5. Keep custom subtitle, animation, tool-call, and diagnostic event bindings as
   needed.

## Expected startup diagnostics

A healthy Starter run logs the selected inference backend and then one
`Created dialogue participant <name> -> session <id>` entry per ready NPC.
The message `No unambiguous ready dialogue recipient is in view and hearing
range` means the router is running but automatic recipient selection declined
the request. It is not, by itself, evidence that the LLM failed to load. Check
participant readiness, unique character sheets, range, camera direction, and
ambiguity; use explicit per-character push-to-talk as a diagnostic.
