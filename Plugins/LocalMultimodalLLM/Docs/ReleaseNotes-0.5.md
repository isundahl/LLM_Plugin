# Local Multimodal LLM v0.5.0 Beta

**Unreal Engine 5.8 · Win64 · Offline at runtime**

NPCs can now start conversations with each other. The player can listen
without joining, speak up, or interrupt. The existing one-router Blueprint
setup still works. [Downloads and installation](../README.md#public-v050-beta-archives)

## Conversations

- **Auto Start Nearby Conversations** is on by default. NPCs that notice
  each other can greet in passing or start a short exchange if they stay
  nearby. Turn it off for scripted encounters only. **Start Group
  Conversation** accepts a roster, topic and turn limit.
- The optional **Use Scene Coordinator** lets the loaded model choose an
  NPC, leave the floor to the player, or end the exchange. It can select
  reactions from animations and short cues you supply. A bystander who
  hears the exchange is not automatically a speaker.
- **Use Soft Interruption** listens for sustained speech after push-to-talk
  begins. Turn it off for immediate button-press interruption. The optional
  presentation-aware path tracks confirmed speech segments, not exact words.
  Stopping ordinary streamed dialogue does not rewind committed history.
- Two-person replies use direct question/answer roles. Group replies keep
  earlier speakers labeled. Optional lookahead can prepare a follow-up during
  playback; provisional dialogue does not count as heard.

See [group setup](GroupConversations.md), [scene decisions](SceneCoordination.md)
and [presentation and interruption](DialoguePresentation.md).

## Authoring and memory

- **Draft Character** and **Draft World** suggest sheet content locally in
  the editor. Review before applying. Applying is undoable and does not save
  the asset. Existing fields are preserved unless you request a bio rewrite.
- **Conservative Memory Retention** keeps a bounded set of delivered personal
  quotes by default. It does not edit sheets or persist a SaveGame.
- [Background Character Enrichment](CharacterEnrichment.md) is an optional
  creative planner. Its suggestions, encounter decisions and scene choices
  are experimental. Models can misattribute details or end a conversation
  early. Script required story beats and validate gameplay actions in Unreal.

## Models and speech

- Gemma 4 E2B IT QAT remains the Starter model. New loads default to
  [16K context and Q8 KV cache](ContextAndCache.md). Explicit settings are
  preserved. The updated llama.cpp runtime uses persistent worker pools.
  A matching [MTP assistant](GemmaMtp.md) is optional and not bundled.
- The router preloads Parakeet v3. Automatic lore speech biasing uses names
  and selected vocabulary from game data to help recognition.
- [Pocket TTS 18.2M REFL](Pocket18M.md) replaces the former January ONNX
  default. The native CPU implementation keeps the provider ID, four starter
  voice IDs and PCM interface. No Python or cloud service is required.

## Upgrading from v0.3

1. Close Unreal and back up custom configuration, models, voices and assets.
   Replace the old plug-in folder with the v0.5 Starter Core folder under
   `<Project>/Plugins/`. Avoid duplicate project and engine installations.
2. Use only matching v0.5 models and add-ons. If a project or component
   explicitly points at the January Pocket ONNX model, reset that override
   to use the new default. Check existing router overrides for soft
   interruption and automatic nearby conversations.
3. Regenerate project files if needed and rebuild once. Verify
   `Conversation system ready` in the Output Log. Keep the existing routed
   push-to-talk bindings and character sheets.
4. For NVIDIA acceleration or MetaHuman lip sync, install the corresponding
   optional v0.5 overlay at the project root before rebuilding. The bridge
   needs Epic's MetaHuman Live Link plug-ins and your own character assets.

The Starter download includes CPU and Vulkan, not CUDA, a vision projector,
the demo map, MetaHumans or reaction assets. Keep the matching license and
notice files with redistributed builds. See the [User Guide](UserGuide.md)
and [packaging guide](Packaging.md).

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Original code and documentation:
Apache License 2.0. Third-party assets retain their own terms.
