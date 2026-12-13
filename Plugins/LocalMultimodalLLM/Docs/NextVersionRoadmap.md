# Post-v1 expansion and refinement roadmap

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

This roadmap deliberately prioritizes reliability and a small core over accumulating providers and features. Complete the release gate before adding broad new capability.

## v0.5 next acceptance milestone (2026-10-18)

The next step is an end-to-end three-NPC test, not another broad model/prompt sweep.

- Implemented locally: combined default-on lore speech biasing, conservative
  exact-source name harvesting, sentence-first Pocket segmentation and matching
  streaming/final PCM timelines. See [speech reliability results](SpeechReliability-2026-10-18.md).
- Remaining release gates: physical microphone and noisy/quiet/rare-name input;
  three NPCs with player priority, silence backup, participant entry/exit and
  interruption; subjective voice/prosody and MetaHuman sync; clean packaged
  Win64 regression including the ordinary v0.3 single-recipient workflow.
- Floor/grounding: keep the current harness baseline, add held-out farewell,
  ambiguity, negation and action-result cases. The last 30/32 floor result is
  a small fixture score, not a universal guarantee. Critical game state remains
  authoritative and tool-validated; do not promote inferred speech to world truth.
- Keep background creative enrichment opt-in until false admissions, rejected
  useful details and refresh during long buffered scenes are better qualified.
- Later scope: multiple simultaneous scenes, speculative PCM/face buffering,
  complete conversation SaveGame persistence and trustworthy word-level alignment.
- Optional provider/weight upgrades follow the default-stack acceptance gate,
  not a release requirement. New Pocket weights still need compatible ONNX
  export and voice/latency qualification; they are not a drop-in file replacement.

No v0.5 public release, commit or upload is implied by these local tests.

The v0.5 development branch now has [bounded text-only scene rehearsal](SceneBuffers.md):
up to six conditional future entries for one group, with receipt-gated adoption
and tail invalidation. Multi-scene scheduling, speculative PCM/face buffering,
and conversation SaveGame persistence remain
separate work; this is not a published release.

The [character enrichment integration](CharacterEnrichment.md) adds opt-in
background creative points and receipt-only private continuity, plus automatic
scoped lore vocabulary collection. The development default now combines collection
and native Parakeet biasing in one switch, with conservative term caps and a
missing-tokenizer fallback. Real microphone accuracy qualification remains a gate.

The proposed next major feature milestone is [v0.5 prepared conversations and
player interruption](DevelopmentPlan-0.5.md). It combines chat/model and speech
vocabulary improvements, bounded multi-character dialogue preparation, and
presentation-aware interruption. These are proposed work, not v0.3 capabilities.

For v0.5, qualify exactly one dependent reply ahead before deeper buffering.
See the [offline simulation](LookaheadSimulation.md). A conversation director
that proposes NPC interruptions, overlap, or whole ambient scenes is a possible
v1 research mode, not a current capability or release commitment; private
character knowledge and game-owned player priority must remain protected.

See the [loaded-model decision benchmark](GemmaDecisionExperiment.md) before
adding a second resident decision model. It records cache, memory, accuracy and
real handoff limitations; no automatic decision-model dependency is enabled.

The [2026-10-13 fair pass](SceneFairPass-2026-10-13.md) identifies missing
persistent CPU-pool ownership as the main Gemma slowdown. Integrate and qualify
that ownership without another user setting. Gemma's matching assistant should
become an automatic generation default only after real speculative decoding and
acceptance/performance gates; it is not enabled merely by loading the sidecar.

The next cache step is implemented locally: [delivered-turn caching and decision
harness](SharedContextCaching.md). It preserves verified committed prefixes across
receipts/listener updates without changing model defaults or enabling autonomous
semantic scheduling. In-scene performance and decision reliability remain gates.

## v0.3 first-run reliability status

Development has started on a compatibility-preserving usability pass. The
initial changes add one plug-in-wide logging level, tolerate stale GPU flags on
the bundled CPU-only speech providers, suppress empty speech deltas, and make
automatic-recipient failures explain why each candidate was rejected. A
readiness summary, controller-input clarification, and UE 5.8 MetaHuman/body
diagnostics are now implemented. Clean Editor, Development, Shipping, archive
validation, and packaged Win64 launch gates pass; a signed-out download check
remains required after upload. New model providers are intentionally out of
scope.

## v0.2 beta status

The first v0.2 architecture milestone is implemented:

- one provider-neutral `Config.Voices` catalog for character voice IDs;
- request-level voice and reference resolution across Pocket, NeuTTS-2E, and Chatterbox;
- one shared Pocket sherpa-onnx model runtime for compatible components;
- decoded Pocket reference and native embedding caching across character switches;
- per-voice `Prewarm Voice By Id` state instead of one component-wide warm flag;
- built-in discovery/resolution for all four distributable Pocket starter voices;
- backward compatibility for v0.1 `VoiceId` plus `SpeakerReferencePath` setups.
- a reusable `Local LLM Conversation Router` that loads the shared model,
  discovers characters, creates their sessions, and freezes an automatic
  view/focus/proximity recipient for push-to-talk;
- a `Local LLM Character` component that binds a persistent level actor to its
  character sheet, session, stable voice ID, and actor-attached speech route;
- automatic validated-text-to-speech routing, removing manual `OnTextDelta`,
  request construction, and `Queue Speech` wiring from the Starter graph.

The two-character Quick Start acceptance test has exercised automatic spatial
routing, isolated sessions, alternating bundled Pocket voices, and automatic
speech output. The implementation shares one Pocket runtime for compatible
components and serializes synthesis through that shared runtime.

## Release gate: prove v1 outside the development project

### 1. Clean-project and packaged-build validation

- Install the plugin into a blank UE 5.8.1 C++ project.
- Test Editor and packaged Development/Shipping Win64 builds.
- Verify CPU fallback, NVIDIA CUDA, and Vulkan backend discovery on representative machines.
- Verify DLL staging without relying on developer PATH entries.
- Test model/projector/STT paths outside the source workspace.
- Add third-party notices, model-license instructions, and a versioned compatibility matrix.

This is the highest priority because a successful development-editor build does not prove a distributable plugin.

### 2. Minimal sample content

- One router Blueprint with only the two routed push-to-talk input calls.
- Two contrasting character-sheet assets.
- One world sheet.
- One safe movement/gesture tool example.
- One text-input/subtitle widget.
- A diagnostic panel showing model, backend, session, request, tokens, latency, violations, and errors.

Keep the sample independent of any particular character mesh or game genre.

### 3. Public API stabilization

- Freeze v1 names and defaults.
- Add migration handling for renamed guard fields and other serialized assets.
- Audit every Blueprint node for error behavior and invalid IDs.
- Add concise API comments and release notes.
- Keep test-only mock speech providers and the Python NeuTTS-2E and Chatterbox
  adapters unavailable in Shipping builds; revisit only if a separately
  packaged, licensed development/runtime module is needed.

## Recommended v1.1 work

### Ambient multi-character conversation routing refinements

The current baseline already freezes at most one primary from explicit target,
facing, conversation state, and proximity; emits scored
`OnParticipantHeardDialogue` alerts to every audible registered character; and
classifies non-primary listeners without triggering inference. Remaining work:

- Add an observation history role that records overheard dialogue without inference or relationship evidence.
- Score explicit names/aliases, conversational focus, facing, proximity, perceived loudness, and project wake priority.
- Scale hearing radius from calibrated loudness or an explicit whisper/normal/loud/shout override.
- Normalize ASR names against registered participants before routing or history; preserve raw and canonical transcripts separately.
- Strip a resolved vocative name from direct stored dialogue and attach structured addressee metadata to passive observations.
- Qualify the combined automatic lore speech-biasing default against greedy on real microphone audio, rare names, ordinary-word controls, noise and multilingual speech before release; preserve ordinary transcription when its tokenizer is missing.
- Propagate completed character replies through the same scored fan-out without response cascades.
- Preserve direct `SessionId` submission as a deterministic fallback.

The proposed Blueprint/API flow is detailed in [ConversationRouting.md](ConversationRouting.md), with ASR correction in [SpeechNormalization.md](SpeechNormalization.md).

### Production speech hardening

- Profile the implemented native `pocket-tts` sherpa-onnx provider on representative low-end CPUs.
- Keep the tested `sherpa-onnx-pocket-tts-int8-2026-01-26` bundle as the
  Starter default until a newer Pocket release has an official or independently
  reproducible sherpa-onnx export, audited redistribution terms, and equivalent
  Win64 streaming/cancellation tests. Upstream Pocket TTS has advanced beyond
  this export, but replacing a working Starter model with an unqualified
  community conversion would be a regression risk.
- Benchmark optional native sherpa-onnx alternatives without adding them to the
  default download: Supertonic or Kitten for a compact fixed-voice tier,
  Kokoro for a larger multi-speaker quality tier, and ZipVoice when zero-shot
  voice cloning is worth its additional model/vocoder complexity. Audit each
  model and voice license independently before redistribution.
- Prototype an optional native `audio.cpp` provider behind the existing TTS
  registry rather than replacing the proven providers immediately. Benchmark
  PocketTTS and Chatterbox parity, true time to first playable PCM, sustained
  real-time factor, voice-state reuse, cancellation, CPU/CUDA/Vulkan memory,
  packaged Win64 size, and symbol/backend coexistence with llama.cpp. Consider
  migration only if its Unreal-facing API can be pinned and its chunk delivery
  matches or improves the current sherpa-onnx Pocket path. Track NeuTTS-2E
  separately because it is not presently an audio.cpp-supported family.
- Define model/reference-voice installation and packaged-game staging policy.
- Bound and expose the existing voice-embedding cache based on measured memory.
- Harden the implemented Unreal procedural-PCM playback, interruption, and
  per-character queue path across packaged builds and audio-device changes.
- Expose timing/envelope data for facial animation without coupling the provider to a specific avatar system.
- Benchmark time to first audio, real-time factor, RAM, and CPU contention with llama.cpp.
- Evaluate a native Shipping implementation for NeuTTS-2E; keep its current
  Python sidecar limited to Editor/Development builds.

### Session persistence

- Versioned save structs for compacted memory, recent turns, relationship state, and character/world revision.
- Restore validation so stale or incompatible model/session data fails safely.
- Let projects choose whether dialogue memory is saved, regenerated, or discarded.
- Define how the one-turn rollback checkpoint interacts with save/load and executed game-side tool effects.

### Request scheduling

The v0.5 [live hybrid integration](LiveHybrid.md) includes a proposed bounded
ambient-conversation buffer: serial background rehearsal, independent concurrent
playback queues, player priority and invalidation of unplayed tails. Whole-scene
audio buffering and multi-scene playback are not yet implemented.

- Per-character queues and global priority.
- Interrupt/replace policies for player speech.
- Backpressure when several characters request inference simultaneously.
- Clear busy/queued lifecycle events for UI.

### Guard refinement

- Ship a larger adversarial test corpus without fitting prompts to individual expected sentences.
- Add configurable rule severities and rule IDs to event fields.
- Add Unicode/control-character normalization.
- Keep an optional semantic judge as a provider extension, not a core dependency.
- Measure false positives on normal roleplay, technical discussion, quoted text, and fictional AI characters.

## Recommended v1.2 work

### Embodied-character integration helpers

- Generalize the project-owned playback/MetaHuman bridge into a reusable
  optional integration package consuming TTS PCM, interruption, and tool events.
- Optional gesture intents mapped only to project allow-lists.
- Lip-sync/viseme adapter interface with no MetaHuman dependency in the core runtime.
- Example navigation and facing adapters that revalidate target, distance, permission, and pathing.

### Speech improvements

- Benchmark Parakeet variants and optional Whisper-family provider modules.
- Streaming STT where the runtime supports it, instead of repeated snapshot transcription.
- Device hot-plug recovery and clearer permission errors.
- Speaker-verification calibration tooling and ROC-style threshold reports from project samples.

### Model compatibility profiles

- Per-family chat/tool formatting adapters.
- Optional grammar-constrained tool JSON.
- Automated manifest validation against the installed llama.cpp ABI.
- Capability probes rather than trusting every manifest claim.
- Clear handling for models whose native tool format is XML or another schema.

## Larger v2 candidates

### Pluggable local, remote, and project-defined inference providers

Make the primary dialogue model optional behind the same provider boundary while
keeping character sessions, context assembly, memory, relationship guidance,
guards, tool authorization, and Unreal events owned by the plugin.

- Define an asynchronous `ILocalLLMInferenceProvider`-style interface for request
  submission, cancellation, streamed text deltas, structured tool calls, usage,
  errors, and capability discovery.
- Retain llama.cpp as the bundled local provider, but allow a project module to
  register its own native provider without modifying the plugin.
- Add an optional generic HTTP provider and an OpenAI-compatible protocol adapter;
  keep vendor-specific authentication and wire formats in separate adapters.
- Support per-project and optionally per-character provider/profile selection, so
  a developer can use a preferred hosted or self-hosted AI while preserving the
  same character-sheet and Blueprint workflow.
- Normalize provider-specific chat roles, tool schemas, finish reasons, token
  accounting, and streaming behavior into the plugin's existing events.
- Never serialize API secrets in character assets, config committed to source
  control, logs, or packaged client content. Accept credentials through a
  project-supplied secure resolver, and document that secrets in a client build
  cannot be made truly private without a developer-controlled relay service.
- Expose offline/timeout/rate-limit/fallback policies explicitly. Do not silently
  send local dialogue to a remote service or silently switch providers.
- Add conformance tests using a mock provider plus at least one local HTTP test
  server, including cancellation, malformed tool calls, partial streams,
  provider failure, and local fallback.

This is a moderate architectural change rather than a rewrite: most character
and gameplay systems can remain unchanged, but inference lifecycle code must be
separated cleanly from llama.cpp before promising a stable third-party provider
API. Target this for v2.0 after the v1 public API and packaged-build behavior are
stable.

### Speculative decoding and performance

- Implement and benchmark MTP/application-layer speculative orchestration.
- Measure actual end-to-end latency rather than decode throughput alone.
- Profile the implemented common-prefix KV reuse and RAM-backed character-session restoration with many characters; add an eviction budget if measured memory requires one.
- Dynamic context presets based on measured memory budget.

Do not enable MTP merely because a sidecar is present; require measurable wins and identical accepted behavior.

### Retrieval and authoritative knowledge

- Optional game-owned retrieval interface for lore and records too large for the character sheet.
- Separate retrieved evidence from world canon and player claims.
- Provenance IDs so generated answers can be traced during debugging.
- Never let the model write directly into authoritative retrieval storage.

### Multimodal production refinement

The current development API can already submit RGB images through a compatible
libmtmd projector. These items promote that optional path toward a polished,
tested Starter experience rather than introducing image submission from zero.

- Blueprint-friendly texture/render-target conversion instead of raw RGB-only input.
- Projector lifetime controls and memory diagnostics.
- Benchmarked use cases for vision before making projector loading a default.
- Audio-projector comparison against the STT-first route.

### Additional platforms and multiplayer

- Linux and additional GPU backend packaging.
- Platform microphone permissions and native runtime builds.
- Explicit server/client authority design.
- Per-player audio and speaker profiles only after a real multiplayer requirement exists.

## Features to resist until justified

- Arbitrary reflected `UFunction` execution.
- Broad console-command, actor-spawn, or property-write tools.
- A mandatory second guard model on every response.
- Loading separate primary LLMs for every character.
- Bundling several overlapping STT/TTS runtimes without benchmarks.
- Automatic vision/projector loading for characters that never inspect images.
- Treating generated dialogue, relationship scores, or compacted memory as authoritative game truth.

## Suggested next-session order

1. Run the user-guide acceptance test in a real UE scene.
2. Record failures, latency, VRAM/RAM, and Blueprint friction.
3. Fix release-blocking usability and packaging issues.
4. Harden native Pocket playback and generalize the proven project-owned
   MetaHuman/audio bridge without adding avatar dependencies to the core.
5. Add versioned session persistence.
6. Reassess MTP, richer animation integration, and retrieval only from measured needs.
