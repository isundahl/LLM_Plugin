# Local Multimodal LLM MetaHuman bridge

Copyright 2026 Ian Sundahl, Volley Studios.

This optional Unreal Engine 5.8 Win64 plug-in streams the PCM produced by
`LocalMultimodalLLM` text to speech into Epic's real-time MetaHuman Audio Live
Link solver. It keeps the Blueprint component name used by the walkthrough:
**Local LLM MetaHuman Bridge** (`MetaHumanPocketAudioBridgeComponent`). Despite
the historical class name, the raw PCM bridge can consume any compatible TTS
provider exposed through `ULocalLLMTextToSpeechComponent`.

This is a companion integration, not a replacement for the core plug-in. It
contains no MetaHuman characters, animations, maps, models, or voice weights.

## Requirements

- Unreal Engine 5.8 on Win64;
- the `LocalMultimodalLLM` plug-in (Starter Core is the easiest base);
- Epic's **Live Link**, **MetaHuman Live Link**, and **MetaHuman Core Tech**
  engine plug-ins;
- a MetaHuman whose Face animation setup consumes an Audio Live Link subject.

The companion descriptor enables the required Epic plug-ins when this plug-in
is enabled. Restart Unreal and rebuild the project when prompted.

## Walkthrough-compatible setup

1. Extract the package into the Unreal project root. The result should be
   `<Project>/Plugins/LocalMultimodalLLMMetaHuman/` beside the core plug-in.
2. Enable **Local Multimodal LLM - MetaHuman Bridge** and restart Unreal.
3. Add **Local LLM MetaHuman Bridge** to the MetaHuman actor Blueprint.
4. Set `Character Id` to the same stable ID used by its Local LLM character
   sheet.
5. Give each MetaHuman a unique `Live Link Subject Name`, and select that same
   subject in the MetaHuman Face animation setup. The component registers the
   source at runtime; a separate source does not need to be created manually.
6. Leave `Text To Speech Component` empty to use or create the actor's existing
   Local LLM TTS component. With the v0.2 high-level character/router path,
   automatic generated dialogue will flow through that shared component.

The defaults retain the demonstrated Pocket voice, 20 ms facial-analysis
frames, solver warmup, and synchronized playback. `Audible Playback Delay
Milliseconds` is a per-project calibration control; zero is the default.

## Optional body idle helper

`Configure Bundled Body Idle` expects the standard UE 5.8 Manny and assembled
MetaHuman retargeting assets at their normal template paths. Disable it if the
project already owns body animation or does not contain those assets. You may
also assign `Body Idle Animation` explicitly.

## Packaging boundary

This integration depends on Epic's installed MetaHuman runtime modules. Test a
cooked Win64 build using the exact Unreal/MetaHuman version intended for the
game. The companion does not redistribute Epic MetaHuman code or content.

The source is licensed under the repository's Apache License 2.0. Preserve the
included `LICENSE` and `NOTICE` in non-Fab redistributions. When practical,
please credit: **Local Multimodal LLM created by Ian Sundahl and Volley
Studios.**
