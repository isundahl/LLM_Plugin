# Proposed v0.5: prepared conversations and player interruption

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

This is a development proposal, not a description of released capabilities.
The release number is provisional. The goal is natural multi-character dialogue
with a small setup surface, responsive player input, and accurate memory of
what was actually presented.

## Three workstreams

1. Chat/model improvements and accessible scene vocabulary.
2. Coordinated multi-character conversations with bounded advance preparation.
3. Player interruption with presentation-aware conversation history.

Implement history/presentation accounting before enabling advance preparation.
Model changes can be evaluated independently against the v0.3 baseline.

The [loaded-Gemma decision experiment](GemmaDecisionExperiment.md) tests
one-token bounded choices with no second model. Primed cache reuse is fast, but
full roleplay context reduced decision quality and existing presentation/listener
updates still invalidate KV state. This is diagnostic work, not a router feature;
keep timing/eligibility authoritative in Unreal and qualify cache-preserving
history updates before relying on the best-case timings.

The first development milestone adds the opt-in [dialogue presentation API](DialoguePresentation.md):
one tool-free prepared response per session, monotonic presentation receipts,
and final history/evidence commitment of the delivered prefix. The second
development milestone adds request-scoped cancellation, router PTT interruption,
stale TTS callback rejection, companion PCM flushing, and opt-in conservative
renderer-confirmed segment receipts. The next iteration makes sustained
microphone activity the default trigger while routed PTT is held, with one
sensitivity slider, a neutral game-owned motivation input, and best-effort
renderer-reference echo rejection. Immediate button cutoff remains optional.
Live/device acceptance, word alignment,
multi-turn lookahead, and priority scheduling remain future gates.

The next local milestone adds [explicit bounded group conversations](GroupConversations.md):
round-robin tool-free spoken turns, labeled passive observations of delivered
NPC segments, ephemeral scene direction, renderer/history-acknowledged handoffs,
and scoped interruption/context invalidation. This first scheduler prepares
one turn at a time. Dependency overlays and advance text/PCM buffering remain
the following milestone, not an implemented zero-latency capability.

Group validation (2026-10-11): Editor and Shipping builds pass. The broader
automation run now passes 32/32, including the two group tests and extended
native history test. The relationship sensitivity case below passed in this
run without a test change; its earlier two failures remain an intermittent
model-quality concern, not a claimed fix. Real-scene group/audio acceptance
is still outstanding.

Added locally on 2026-10-12: [model-owned scene coordination](SceneCoordination.md)
is now opt-in on the same router. A bounded joint plan chooses the next responder,
player wait/end, and authored listener transitions with a scene-wide audio budget.
The selected private NPC session writes its reply. No UE semantic fallback is
used. This next-turn director is distinct from whole-scene choreography and
multi-turn lookahead; native mechanical checks do not qualify semantic quality
or live presentation. Existing v0.3 defaults are unchanged.

Validation note (2026-10-11): soft-interruption Editor and Shipping builds,
all five interruption automation tests, and clean Full distribution validation
pass. The broader suite returns 29/30 successful results in two runs: the
native `RelationshipEvaluatorSensitivity` case for a suspicious character's
minor contradiction returns neutral trust instead of the expected decrease.
Do not weaken that test or treat this branch as release-qualified until that
model-quality discrepancy and real-device soft-interruption acceptance are
reviewed.

## What v0.3 actually supplies

- One loaded LLM with serialized inference and isolated character sessions.
- Automatic recipient selection and per-character speech queues.
- Hearing delegates for player transcripts; passive history and automatic
  NPC-to-NPC exchanges are not implemented in the reusable router.
- A Blueprint speech-vocabulary asset and subsystem setters. The normalizer
  applies exact, complete-span `KnownAsrVariants` when `bAllowBodyCorrection`
  is enabled and the entry's activation tags are active.
- `SpokenAliases` and `PronunciationHints` are exposed fields, but the current
  normalizer does not consume them. The router does not automatically collect
  these fields into a recognizer vocabulary or reroute by spoken name.
- Parakeet defaults to greedy decoding. The adapter accepts modified beam
  search but does not wire hotword data into its recognizer configuration.
- `Cancel`, `CancelSpeechSynthesis`, and `StopSpeechPlayback` are separate
  low-level controls. The router's centralized speech-event handler is reserved
  for future interruption policy.
- Completed generation commits the full assistant response to history and
  relationship evidence. Playback has no text-to-consumed-audio history receipt.
  Cancellation during inference aborts the pending turn; neither behavior
  reconciles an interrupted, partially played response.
- One-turn undo is available, but removing an entire player/assistant exchange
  is not a substitute for preserving the player's input and the spoken prefix.

Relevant implementation boundaries are the conversation router, character and
TTS components, inference worker, and backend session/history code.

## Chat/model and vocabulary work

Evaluate candidate dialogue models using the existing roleplay/tool/relationship
benchmarks plus the multi-character cases below. Measure response quality,
time to first validated sentence, sustained generation, VRAM/RAM, session-switch
cost, and game-frame contention. Keep model choice manifest-driven; qualify a
larger optional profile separately from the low-memory Starter default.

Evaluate llama.cpp upgrades and compatible speculative decoding/MTP separately.
The upstream runtime supports several speculative mechanisms, but the plug-in
does not currently execute them. Verify the matching native ABI, model support,
memory cost, and measured improvement before adding an accelerator. Preparing
future conversation turns is a separate scheduling feature, not MTP decoding.

Make a speech-vocabulary asset assignable directly on the router. Automatically
contribute registered character names and explicit aliases, with scene/quest
tags limiting active lore terms. Preserve manual subsystem setters for custom
integrations. Do not require extra Blueprint wiring for the normal path.

Distinguish post-transcription correction from recognition-time bias. Add a
provider capability contract for hints and prototype hotwords only against the
pinned Parakeet/sherpa model and runtime. Sherpa hotwords require modified beam
search and appropriate tokenization; expose whether hints were actually used.
The development default now combines collection and native biasing under one
switch; qualify rare-name accuracy, ordinary-word false corrections, silence,
multilingual speech and latency before publishing that default. Missing matching
tokenizer falls back to ordinary transcription. See `CharacterEnrichment.md`.

Use explicit address cues for name-based rerouting and preserve the frozen
push-to-talk target when no clear addressed name is found. Common names such
as May or Will must not hijack ordinary grammar. Surface ambiguity to the game.
Refer to [Speech Normalization](SpeechNormalization.md) for the existing policy.

## Shared conversation scheduler

Add a conversation coordinator inside the existing high-level router path.
An explicit group has a conversation ID, participant IDs, permitted turn policy,
and a bounded end condition. Hearing alone never schedules an automatic reply.
Keep private character sessions and add structured observations for lines a
listener actually heard; never merge everyone's private knowledge.

The next milestone is exactly **one provisional reply ahead of the audible
speaker**, not a prewritten chain. While Ada's validated line plays, generate
Taro's response using an ephemeral view of Ada's full expected line. That view
must not enter Taro's committed history. Promote Taro's reply only after Ada's
matching complete presentation receipt and a fresh eligibility/revision check.
Only then may Mina's follow-up be prepared. First qualify text-only lookahead;
silent bounded PCM preparation is a separate integration gate. Initial startup,
short lines, slow inference, and TTS underruns still incur latency.

The temporary next-speaker context is that NPC's own private sheet and heard
history plus the expected parent speech, never all private character sheets.
This assumption is valid only for a candidate that will hear the entire parent.
If the parent is cut off, discard the prepared response even if it looks usable;
regenerate from confirmed heard speech and current player input. Do not try to
repair an already generated reply with string substitution.

Validate single-speaker output before promotion: a character reply must not
replay a multi-speaker script or copy expected-parent role labels into its
own speech. The full-runtime canary simulation produced such copied labels
despite roleplay instructions. Reject/retry these drafts before any subtitle,
TTS, facial PCM, or listener-history dispatch. Syntactic checks are not a
substitute for semantic identity/grounding qualification.

Keep the test's fixed turn order separate from production next-speaker selection.
Semantic selection now belongs to the opt-in model scene coordinator, using the
public delivered conversation and offered participant/reaction states. Unreal
validates eligibility and authoritative actions rather than deciding semantic
relevance. The model can wait/end or select no reaction. Hearing alone does not
force every NPC to respond. Qualify this policy before making it a default.

Fail closed on empty or failed model output: never synthesize it or commit it
as dialogue, and yield/end the autonomous exchange rather than generate filler.
An explicit validated no-contribution result is a later improvement; an empty
generation alone is not reliable evidence of an intentional model decision.
For the initial fixed-order prototype, also yield on an exact repeated own line
rather than looping. This is a conservative stop, not semantic novelty detection;
later relevance-based selection may choose another eligible contributor instead.

Each provisional turn carries conversation/turn/request IDs, speaker and
addressees, a parent-turn dependency, participant/world revisions, validated
text, optional PCM, presentation progress, and a cancellation generation.

Lifecycle:

```text
Planned -> Generating -> TextReady -> AudioPreparing -> Ready -> Presenting
                                                            -> Presented
                                                            -> Interrupted
Any provisional state -> Invalidated
Text-only: TextReady -> Ready -> Presenting -> Presented/Interrupted
```

Use provisional history overlays to generate replies from earlier drafts.
Never write planned dialogue to committed history, durable memory, listener
observations, relationship evaluations, saves, or gameplay state. The active
speaker may have a private plan; listeners cannot know its unspoken contents.
On presentation, commit the delivered content to the speaker and only eligible
listeners. Recheck audibility as the scene changes.

Player speech, world/participant changes, destroyed actors, model changes, or
tool results invalidate affected drafts and dependent descendants. Validate
revisions again before playback. Late callbacks must be rejected using IDs and
cancellation generations even if a provider cannot stop immediately.

Minimum lookahead contract: one slot; conversation, parent and generation IDs;
bound candidate character/session IDs (never reroute a ready reply to another NPC);
external-context revision; base heard-transcript revision; complete expected
parent text; candidate readiness and complete-hearing eligibility. Verify the
expected parent receipt IDs and resulting transcript revision. The offline
text simulation uses one full-line receipt; live segmented audio will require
all of its mapped parent-segment receipts, not an assumed revision increment
of one per spoken turn. Any unexpected
history update, player-floor acquisition, actor/hearing change, or failure
invalidates the slot. A promoted slot is one-shot. Late completion callbacks
must not resurrect an invalidated slot. Limit a draft to 4096 characters and
generation to the model's configured bound; never queue unbounded descendants.

See [one-reply lookahead simulation](LookaheadSimulation.md) for the offline
prototype and scope. Its synthetic playback window is not measured TTS audio.

Native integration must preserve the existing pending-history mutation guard.
Add a narrow matching-parent confirmation/barrier for the provisional child;
do not accept unrelated observations beneath its snapshot. Add explicit
discard-before-presentation semantics for scene candidates, without inserting
fake spoken-history interruption entries. The existing presentation API's
interrupted-zero-prefix marker is conservative but is not the final lifecycle
for background plans. Qualify both operations before live lookahead playback.

## v1 candidate: optional conversation director

Keep whole-scene orchestration as a possible v1 mode, not a v0.5 dependency.
A director could propose speaker order, dramatic cutoffs, and deliberate
overlap from public scene information. Individual speakers may still roleplay
from their private profiles; an opt-in authored ambient scene writer is another
possibility. Do not default to exposing all private knowledge to one writer.
Any proposed overlap/cutoff still needs game-owned player priority, audibility,
action validation, and reliable presentation accounting. Exact overlapping
speech, acoustic intelligibility, and mid-word history are separate acceptance
gates. This is a research candidate, not a promised v1 release feature.

Player transcription and replies take priority over background preparation.
The worker still uses a FIFO; this branch now has request-scoped cancellation.
Implement priority handling before relying on background planning preemption.
Do not let submitting a new request clear an active request's cancel signal.
Bound LLM work, queued PCM, provider queues, and per-session cache use. Share
the existing model runtimes rather than loading a model per participant.

Future lines cannot execute mutating tools. A planned action reaches a commit
barrier, is revalidated and executed by Unreal, and its actual result becomes
input for subsequent planning. Interrupting speech never undoes a real action
that already occurred. Tool-free conversational exchanges are the first scope.

## Interruption and presentation receipts

Provide one high-level interrupt operation that coordinates inference, queued
synthesis, playback, subtitles, facial PCM, and history. For push-to-talk,
pressing the button opens capture; sustained speech cuts off the current
conversation speaker without waiting for transcription. Immediate button
cutoff remains an optional mode. Future scheduling must clear dependent prepared turns.
Retain conversation focus so the player can address the interrupted speaker.

Keep three distinct representations: generated text, ready-to-present text/PCM,
and presented text. Audible history must follow playback consumption, not
synthesis completion, bytes enqueued, or a wall-clock duration estimate.
Text-only integrations supply a presentation receipt from the UI; incremental
display commits the visible prefix, while showing the whole line commits it.

For speech, associate text spans with PCM sample ranges and a consumed-frame
cursor. Allow a short fade while recording the actual cutoff. Word-level
cutoffs require trustworthy TTS alignment or a separately validated aligner.
Parakeet input-audio timestamps cannot timestamp generated Pocket speech.
Do not estimate spoken words by multiplying text length by elapsed-time ratio.

Initial fallback: commit only fully played, independently mapped speech
segments; retain a structured partial-segment receipt and an interrupted marker
for the segment cut midway. Label this as conservative segment-level accounting.
It is not exact word-level history. Smaller segments trade precision for
synthesis overhead/prosody and need measurement. Exact audible-prefix history
remains a separate acceptance gate requiring reliable alignment.

After interruption, retain the original player message, delivered assistant
prefix, and interruption metadata. Drop the unspoken suffix and dependent
drafts from context and relationship evidence. Rebuild/invalidate affected KV
state so hidden discarded tokens do not influence the next answer. Already
compacted memory must never have included unpresented dialogue.

Implement push-to-talk interruption first. Always-on voice interruption needs
echo/feedback protection so NPC output does not interrupt itself; reuse the
existing microphone suppression policy until that path is explicitly enabled
and tested. An optional game/UI interrupt action should work without a mic.

## Small developer-facing setup

Retain one router, one character component per NPC, assigned sheets/voices, and
the two push-to-talk calls. Add a directly assignable speech vocabulary and an
optional group-conversation entry point accepting participants and a topic.
Default group conversations have one audible speaker at a time, bounded turns,
and player interruption enabled. Put queue budgets and provider-specific tuning
behind advanced settings. Group participation must be deliberate; registering
NPCs must not start endless background conversations.

## Delivery and acceptance order

1. Add presentation receipts and separate committed/provisional history.
2. Add request-scoped cancellation and integrated push-to-talk interruption.
3. Add passive observations and an explicit, bounded group turn scheduler.
4. Add bounded text/PCM preparation and dependency invalidation.
5. Simplify vocabulary configuration and qualify optional recognition hints.
6. Qualify model/runtime improvements against the baseline, then package.

Shared transcript foundation is now implemented locally: renderer-confirmed
NPC segments use immutable batch entries and per-listener references; prompt
formatting and compaction retain NPC rather than player provenance. Scene
directions use a separate non-player wrapper. Delivered-turn committed-prefix
reuse is now implemented in the native per-character cache path; see
[SharedContextCaching.md](SharedContextCaching.md). This is not globally shared
GPU KV pages, dependent lookahead, or ambient whole-scene planning. Optional
model next-speaker/reaction selection is separately documented in
`SceneCoordination.md`. See `GroupConversations.md` and the implementation
follow-up in `ThreeWayGemmaResults-2026-10-11.md` for boundaries and validation.

Required cases include interruption before audio, mid-segment, between
sentences, and after inference has already completed; cancelled callbacks;
multiple interruptions; silence after pressing push-to-talk; TTS failure;
world/participant changes during preparation; UI-only presentation; and
listeners entering/leaving hearing range. Confirm that no NPC recalls the
unspoken suffix, no speculative tool executes, and unrelated conversations
are not cancelled. Measure interruption delay, playback gaps, queue bounds,
memory and frame time on CPU, Vulkan, and CUDA paths.

Retain the ordinary v0.3 single-recipient workflow and packaged Win64 tests as
regression gates. Run distribution validation and clean Editor, Development,
Shipping and optional MetaHuman companion builds before publishing. This plan
does not itself change runtime behavior or the currently submitted v0.3 release.

## Upstream references

- [Sherpa-onnx hotwords](https://k2-fsa.github.io/sherpa/onnx/hotwords/index.html)
- [llama.cpp speculative decoding](https://github.com/ggml-org/llama.cpp/blob/master/docs/speculative.md)

Upstream main can change; pin and test the actual revisions used by a release.
