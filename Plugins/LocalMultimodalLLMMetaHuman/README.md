# Local Multimodal LLM MetaHuman bridge

Copyright 2026 Ian Sundahl, VolleyWorks Studios.

This optional Unreal Engine Win64 plug-in streams the PCM produced by
`LocalMultimodalLLM` text to speech into Epic's real-time MetaHuman Audio Live
Link solver. It keeps the Blueprint component name used by the walkthrough:
**Local LLM MetaHuman Bridge** (`MetaHumanPocketAudioBridgeComponent`). Despite
the historical class name, the raw PCM bridge can consume any compatible TTS
provider exposed through `ULocalLLMTextToSpeechComponent`.

This is a companion integration, not a replacement for the core plug-in. It
contains no MetaHuman characters, animations, maps, models, or voice weights.

## Requirements

- Unreal Engine 5.8 or 5.9 on Win64, with a matching build of both plug-ins;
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
   sheet. This ID routes the correct character's generated speech; it is not a
   Live Link subject.
5. Give each MetaHuman a unique `Live Link Subject Name`, and select that exact
   same subject in the MetaHuman Face animation setup. The literal name is your
   choice, but both ends must match. The component registers the source at
   runtime; a separate source does not need to be created manually.
6. Leave `Text To Speech Component` empty to use or create the actor's existing
   Local LLM TTS component. With the v0.2 high-level character/router path,
   automatic generated dialogue will flow through that shared component.

The defaults retain the demonstrated Pocket voice, 20 ms facial-analysis
frames, solver warmup, and synchronized playback. `Audible Playback Delay
Milliseconds` is a per-project calibration control; zero is the default.

UE 5.8 MetaHumans may show a single Live Link path rather than the separate
ARKit and Live Link branches visible in older templates and walkthroughs. Use
the existing route that feeds the Face animation; do not recreate the obsolete
branch. A successful bridge startup names the registered subject in
`LogMetaHumanPocketBridge`.

## Spawned MetaHumans

A bridge already on the spawned actor Blueprint works the same way as a placed
one. To attach the bridge after spawning, call **Add Runtime MetaHuman Bridge**
with the actor, its unique Live Link subject name, and the stable ID from its
Character Sheet. Set the actor's Face setup to consume that same subject. The
node assigns both IDs before registration, even if the actor has already
begun play. It returns the component; **Is Bridge Ready** reports whether the
Live Link source initialized.

Leave **Bridge Class** empty to preserve the actor's body animation and project
TTS settings. To use different bridge defaults, create a Blueprint subclass
of **Local LLM MetaHuman Bridge** and pass it as the Bridge Class. Don't add a
second bridge if the actor class already has one.

## Optional body idle helper

Facial lip sync and body animation are separate systems. A working Live Link
face does not automatically give the character an idle body pose.

`Configure Bundled Body Idle` runs at BeginPlay and expects the standard UE 5.8
Manny source mesh, `MM_Idle`, and the male/female medium-narrow MetaHuman
retarget AnimBP at their normal template paths. Disable it if the project
already owns body animation. For a different MetaHuman body type or custom
animation stack, assign the advanced `Body Idle Source Mesh`, `Body Idle
Animation`, and `Body Idle Retarget Anim Instance Class` overrides as one
compatible set. The log reports the exact Body mesh and assets selected, or the
specific asset/setting that could not be resolved. Do not invoke body-idle
initialization from a Construction Script.

The companion contains no Taro, Ada, Dean, or other MetaHuman asset; those are
walkthrough/demo characters supplied by the integrating project.

## Packaging boundary

This integration depends on Epic's installed MetaHuman runtime modules. Test a
cooked Win64 build using the exact Unreal/MetaHuman version intended for the
game. The companion does not redistribute Epic MetaHuman code or content.

The source is licensed under the repository's Apache License 2.0. Preserve the
included `LICENSE` and `NOTICE` in non-Fab redistributions. When practical,
please credit: **Local Multimodal LLM created by Ian Sundahl and Volley
Studios.**
