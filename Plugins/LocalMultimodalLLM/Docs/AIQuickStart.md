# AI-agent quick start

This page is the shortest reliable route for a coding agent adding offline
spoken NPCs to an Unreal Engine 5.8 or 5.9 Win64 project. The adjacent
[`integration.recipe.json`](../Examples/AIIntegration/integration.recipe.json)
contains the same contract in machine-readable form.

## Install and compile

Match the package to the project's engine minor version. The standalone
v0.6 Starter targets UE 5.9. For UE 5.8, use the matching Fab build once
available or the [5.8 source instructions](ReleaseNotes-0.6.md#installing-on-ue-58).
Never reuse Unreal-generated binaries or intermediate files across versions.

1. Prefer the matching **Fab Starter Core** archive. Extract under
   `<Project>/Plugins/` and verify `<Project>/Plugins/LocalMultimodalLLM/LocalMultimodalLLM.uplugin`
   exists. Keep model and native files at their archive-relative paths.
2. Enable **Local Multimodal LLM** and **Audio Capture**.
3. Regenerate project files and compile the project once. Do not define native
   feature macros manually.

Fab Starter Core is self-contained; no clone or Git LFS is required. GitHub
is useful for inspecting the APIs and recipe. If building from a clone,
hydrate the native libraries with `git lfs pull` and supply the **matching**
model assets from [Starter Models](StarterModels.md). LFS pointers are not
usable DLLs or import libraries. The v0.5 model-only pack can also supply the unchanged weights for v0.6.

The assembled Starter package supplies working Gemma, Parakeet STT, and Pocket
TTS defaults in code. No `DefaultGame.ini` entries are required for this path.
Use **Project Settings > Plugins > Local Multimodal LLM** only to replace a
model, provider, or performance setting.

## Minimal Blueprint graph

1. Add one **Local LLM Conversation Router** component. Prefer the Player
   Controller or player Pawn for the smallest graph because it already owns
   input. A persistent conversation manager is also supported. Its defaults
   load the Project Settings model, discover characters, create sessions, use
   Parakeet STT, and queue generated speech automatically.
2. Add one **Local LLM Character** component to each persistent or spawned NPC
   actor and assign a **Local LLM Character Sheet** with a distinct display name.
   The starter voice works without setting a voice ID; pick a different
   `VoiceProfileId` only if the NPC needs a different voice.
3. Bind push-to-talk **Pressed** to `Begin Routed Push To Talk` and **Released**
   to `End Routed Push To Talk` on the router.

The router may live on the player/controller or on a standalone persistent
dialogue-manager actor. Merely placing the standalone actor in a level does
not grant it input. An input event inside that actor needs **Auto Receive Input
= Player 0** (or an explicit **Enable Input** call), or the player/controller
input graph must call the router functions. Automatic targeting uses Player
0's camera viewpoint by default. For VR, third-person, split-screen, or
custom-camera projects, assign the router's **Attention Source Actor**
explicitly to the intended camera/head actor.

In v0.5 the router also preloads STT automatically. Wait for
`Conversation STT preloaded` and the overall `Conversation system ready`
summary; there is no extra preload node to wire. A directed Ada/Taro group
retains its participants/transcript when autonomous speech goes quiet, so
player follow-ups use that same group until an explicit stop or participant exit.

That is the complete default graph. `Begin Routed Push To Talk` selects and
freezes the best ready recipient from view direction, conversational focus,
proximity, and hearing range automatically; it does not ask the player to
choose a character or session. The character component automatically creates
its isolated session and queues validated LLM sentences through
character-attached TTS. The compatible character speech components share one
Pocket model runtime.

`On Character Text` is optional for subtitles. `On Participant Heard Dialogue`
is optional for attention animation or debugging. Neither event needs to be
bound for normal spoken dialogue.

For a character spawned at runtime, either add the Local LLM Character
component to its class or call `Create Dialogue Participant(Actor, Sheet)` once.
The same call creates and tracks its session when the model is ready.

The lower-level `Local LLM`, `Local LLM Microphone`, `OnTextDelta`,
`Make Local LLM Text To Speech Request`, and `Queue Speech` APIs remain for
custom routers and audio systems; do not reproduce that plumbing in an ordinary
starter integration.

Only for gameplay actions, assign a Tool Set on **Local LLM Tool Executor** and
bind its **On Tool Call** event. Revalidate authority and game conditions before
invoking the action, then call **Complete Tool Call** or **Reject Tool Call**.
The ordinary spoken setup needs no tool or event wiring.

In v0.5, **Draft Character** and **Draft World** are optional editor shortcuts,
not integration steps. Agents can populate the data assets directly.

## Architectural rules

- Load one text model and retain one isolated session per character.
- Store authoritative world facts in game state and inject only relevant
  character/world context.
- Treat relationship scores as decision context, not dialogue that must be
  recited.
- Prefer push-to-talk; use VAD only for an opt-in always-listening mode.
- Never permit a model-generated function name or JSON object to execute
  arbitrary Unreal reflection.
- Handle failure through `OnStatusChanged`; CPU fallback is valid but should be
  surfaced because it can be slower.

## Completion checks

- `Get Available Models` contains `gemma-4-e2b-it-qat`.
- Model, STT, both character sessions, and required voices report ready.
- Two NPCs retain distinct names, memories, and relationship settings.
- Push-to-talk produces one final transcript and at most one normal responder.
- If tools were added, a permitted tool succeeds and an unknown tool is rejected.
- A packaged Win64 build runs without Python, developer tools, or network
  access.

In **Window > Developer Tools > Output Log**, a healthy startup includes an
`Inference backend ...` line, one `Created dialogue participant ... -> session
...` line per NPC, and a `Conversation system ready ...` summary. If pressing
the key produces no microphone or routing log at all, the input event is not
reaching the router; recheck its owner and Player 0 input. `No unambiguous
ready dialogue recipient is in view and hearing range` means the router is
running but declined recipient
selection; it does not by itself mean model loading failed. Check character
readiness, character sheets, range, camera direction, and ambiguity. Beginning
with v0.3, the warning lists the rejected candidates and reasons. Use
`Begin Push To Talk For Character` as a deterministic diagnostic.

Names such as Taro, Ada, and Dean in walkthroughs are demo characters, not
assets supplied by the core or companion plug-in. Integrators provide their
own NPC/MetaHuman actors and character sheets.

For configuration details and delegate semantics, continue with the
[User Guide](UserGuide.md).

