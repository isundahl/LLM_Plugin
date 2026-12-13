# Local Multimodal LLM: agent integration contract

This folder is a self-contained Win64 Unreal Engine 5.8 plug-in. A coding
agent integrating it into a game should start with `Docs/AIQuickStart.md` and
the machine-readable `Examples/AIIntegration/integration.recipe.json`.

## Safe default path

1. Place this entire folder at `<UnrealProject>/Plugins/LocalMultimodalLLM`.
2. Enable `LocalMultimodalLLM` and Unreal's `AudioCapture` plug-in.
3. Regenerate project files and compile once.
4. Add one `Local LLM Conversation Router` to a persistent player,
   controller-owned actor, or dialogue-manager actor. It loads the configured
   model and creates its microphone service automatically.
5. Add one `Local LLM Character` to each NPC and assign its character sheet.
   Registration, isolated sessions, voice selection, and character-attached
   TTS are automatic.
6. Connect push-to-talk Pressed/Released to `Begin Routed Push To Talk` and
   `End Routed Push To Talk`. A standalone manager must receive player input,
   or those calls should originate in the player/controller input graph.

The Fab Starter Core archive already includes the approved model files in
`Models/`. Source-only checkouts intentionally do not.

## Invariants

- Keep game state authoritative in Unreal code.
- Allow-list and validate every mutating tool call.
- Never manually define `LOCAL_MULTIMODAL_LLM_WITH_LLAMA`; Build.cs detects
  complete native artifacts.
- Keep separate sessions for characters while sharing one loaded model.
- Preserve `LICENSE`, `NOTICE`, `THIRD_PARTY_NOTICES.md`, `ModelLicenses/`, and
  the notices accompanying every redistributed model or voice.
- Vision is a development path, not part of the current Starter workflow.

When practical, please include this acknowledgement in credits or
documentation:

> Local Multimodal LLM created by Ian Sundahl and VolleyWorks Studios.
