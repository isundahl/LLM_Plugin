# Local Multimodal LLM 0.3.0-beta release notes

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache License 2.0.

v0.3 is a compatibility-preserving first-run reliability release. The default
router/character Blueprint architecture introduced in v0.2 remains unchanged.

## Implemented

- Added a plug-in-wide **Quiet / Normal / Full Debug** logging control under
  Project Settings > Plugins > Local Multimodal LLM > Diagnostics. It covers
  the core, router, microphone, character, and optional MetaHuman bridge logs.
- Empty or whitespace-only streamed text fragments no longer produce a false
  speech-queue warning.
- Automatic recipient-selection failures now describe the registered
  characters' readiness, hearing range, distance, facing/proximity score,
  minimum-score failure, or ambiguity instead of emitting one generic message.
- The bundled CPU-only Parakeet and Pocket providers now ignore a stale
  **Use GPU** checkbox with a warning and continue on CPU. This setting is
  independent from Vulkan/CUDA acceleration for the primary dialogue model.
- The router emits one concise readiness summary after all discovered
  participant sessions are ready, including the lazy STT provider and number
  of automatic character speech routes.
- Clarified that the recommended router owner is the input-owning Player
  Controller/Pawn, while a standalone manager must explicitly receive Player 0
  input or be called from the player input graph.
- Updated the UE 5.8 MetaHuman instructions for its single Live Link route and
  clearly separated dialogue `Character Id`, face `Live Link Subject Name`, and
  body animation responsibilities.
- Added optional body-idle source-mesh and retarget-AnimBP overrides plus
  precise resolved-asset and failure diagnostics for non-walkthrough
  MetaHuman body types.
- Upgraded the Starter speech recognizer to the CPU INT8 sherpa-onnx export of
  Parakeet TDT 0.6B v3. It adds automatic recognition of 25 European languages,
  punctuation, and capitalization while retaining the same native offline
  provider and approximately the same disk/RAM footprint.

## Release validation

- All 22 `LocalMultimodalLLM` automation tests pass, including the native
  Gemma benchmark, Parakeet v3 multilingual recognition, Pocket TTS, router,
  Blueprint-surface, and speech-routing coverage.
- Clean Unreal Engine 5.8 Editor Development, Game Development, and Game
  Shipping builds pass for the core plug-in. The optional MetaHuman companion
  also passes Editor Development and Game Shipping compilation in the host
  project.
- A clean Full source candidate passes `ValidateDistribution.ps1`.
- The extracted Fab candidate was installed into a clean minimal C++ host,
  compiled for Editor Development and Game Shipping, cooked, staged, archived,
  and launched successfully. The staged package contained the approved Gemma,
  Parakeet v3, Pocket, llama/Vulkan, and sherpa runtime payloads.
- The public direct-download link must still be checked while signed out after
  the final archive is uploaded.
