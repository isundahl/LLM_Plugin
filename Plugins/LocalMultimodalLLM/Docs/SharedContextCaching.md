# Delivered-turn caching and bounded decisions (v0.5 development)

Copyright 2026 Ian Sundahl, Volley Studios. Licensed under Apache 2.0.

October 12, 2026. This changes the native cache path on `juniper/v0.5`, not the
published v0.3 package. Gemma remains the default; no new weights or runtime
libraries are required. There are no new normal Blueprint settings.

## What is retained

The shared transcript still stores one immutable delivered entry with references
only in the histories of its actual listeners. Character facts and histories
remain isolated; this is not a globally omniscient conversation prompt.

Preparing a reply, finalizing a presentation receipt, and appending a heard NPC
observation now tokenize the canonical **committed** prompt. Only the exact
matching prefix of previously evaluated tokens remains eligible for reuse.
Current scene directions, temporary decisions, unplayed drafts, rejected text,
template differences, and interrupted suffixes cannot extend that prefix.
The next request checks its full token prefix again before inference.

The active native sequence is trimmed immediately. Inactive character snapshots
receive a reusable-prefix ceiling and are trimmed on restoration, avoiding a
GPU restore/save cycle for every listener when a receipt arrives. Old bytes can
remain in an inactive RAM snapshot until restoration/replacement; they are not
eligible context and must be removed before inference. This is semantic cache
safety, not secure physical erasure of diagnostic buffers.

World/character updates, reset, undo, model lifecycle and existing authoritative
invalidation paths remain intact. History pruning changes the canonical prefix;
there is no assumption that every update is append-only. If native partial
suffix removal is unsupported, the cache is cleared and the whole prompt is
evaluated safely. Fully cached prompts refresh their last logit row: restoring
KV state alone does not restore usable next-token logits.

One loaded model and one active native sequence still serve all NPCs. Inactive
NPC sequences use RAM snapshots. This does **not** implement physically shared
GPU KV pages across different character system prompts, multi-turn lookahead,
an eviction budget, or a background-priority scheduler.

## Decision harness

The opt-in maintainer probe now has separate contracts for next speaker, current
reaction state, and supported claims. It gives the current eligible roster and
delivered input priority over old examples, distinguishes drafts from played
speech, preserves private-knowledge boundaries and action authority, and bounds
input/options. Quoted data is JSON encoded; angle brackets are escaped so it
cannot create model role-control tokens. This does not make semantic prompt
injection impossible.

Decisions remain temporary prompt branches: no option code, classifier cue or
decision answer is stored in character/relationship memory or spoken. The probe
rejects pending presentations and tool-enabled sessions. Letter-code softmax is
not calibrated confidence. A direct true/false-code variant is separately tested
to distinguish reasoning errors from letter-remapping errors.

The diagnostic harness remains a maintainer probe. A separate opt-in
[scene coordinator](SceneCoordination.md) now connects bounded model choices to
the group router: the model selects responder/wait/end and authored reactions;
UE validates eligibility, audibility, player priority, cancellation, and actions.
Legacy groups remain round-robin with the option off. The new policy still needs
held-out semantic fixtures and in-scene presentation/queue/frame-time acceptance
before it becomes a default or released capability.

## Native evidence

The matched receipt test previously evaluated 1,835/1,875 tokens from scratch in
111/115 ms. The new run reused 1,665/1,686 tokens and took 17.1/17.6 ms, respectively.
Both preserved unchanged history during the decision; the intended Taro/Mira
choices were correct in these two handoff examples.

A separate three-NPC, 12-generated-turn test retained 1,119..1,563 tokens across
real receipt/listener updates. Its decisions took 33.9..41.5 ms, including session
restoration, a larger task cue and newly heard material. Three turns were
partially interrupted. Assertions check the exact committed prefix/marker,
inactive snapshot eligibility, receipt replay, normal undo/reset, and world
invalidation. These are native headless tests, not recordings or a game-frame
benchmark. Zero-audio interruption is also an explicit native check.

The 54 labelled scenarios, tested in both option orders, showed full-context
speaker selection improving from 28/40 to 34/40 with the task contract (13/20
versus 15/20 distinct scenarios correct in both orders). Full-context reaction
fell from 12/20 to 9/20 and grounded claims only rose from 26/48 to 28/48; these
are not improvements we can promote as reliable model capabilities. Direct
true/false tokens reached 27/48, so letter remapping is not the main failure.
Reaction and grounding remain insufficiently reliable. Repeated option orders are not
independent cases, and these development fixtures are not release qualification.
See the [original experiment](GemmaDecisionExperiment.md) for earlier baselines
and limitations.

Environment: existing Gemma 4 E2B QAT GGUF, native CUDA runtime, RTX 5090,
Ryzen 9 9900X, UE 5.8.2. No second model, model reload, live TTS overlap or CPU/
Vulkan performance qualification was introduced in these measurements.

Final Editor and Shipping builds passed. Final regression returned 40 success
statuses: 37 executed tests and three unrequested expensive experiments that
explicitly skip (the decision benchmark was separately run with its opt-in).
The 12-turn plus zero-audio cache checks passed on CUDA and Vulkan; Vulkan
decisions ranged about 42..59 ms on this same NVIDIA GPU, not a different-hardware
performance qualification. The clean staged Full profile passed distribution
validation (1,004.1 MB); the working checkout intentionally contains excluded
Unreal Intermediate/Binaries and is not itself a release archive. No publishing
or model-default change was performed.

Evidence is excluded local output:

- `Saved/Benchmarks/GemmaDecisions/20261012-175732.json`: task/legacy comparison
  and matched real receipt boundaries.
- `Saved/Logs/V05-SharedCache-Tasks-Regression.log`: 12-turn cache experiment
  plus regression suite.
- `Saved/Benchmarks/GemmaDecisions/20261012-180125.json`: direct boolean-code
  follow-up, which did not improve grounding.
- `Saved/Logs/V05-SharedCache-Final-Regression.log`: final CUDA regression,
  including zero-audio cancellation and boolean-code limit checks.
- `Saved/Logs/V05-SharedCache-Vulkan.log`: final native Vulkan cache checks.

Reproduce the native cache experiment with
`Automation RunTests LocalMultimodalLLM.Native.SharedContextCache`,
`-LocalLLMRunSharedCacheExperiment -LocalLLMDiagnosticBackend=cuda`.
Use `LocalMultimodalLLM.Native.GemmaDecisionExperiment` with
`-LocalLLMRunDecisionExperiment -LocalLLMDecisionTasks` for task/legacy comparison,
or `-LocalLLMDecisionWords` for the direct boolean-code follow-up.
The decision benchmark needs the existing excluded `focused-cases.json` fixture.
`LocalMultimodalLLM.Decision.TaskContracts` tests format/limit mechanics without
model weights.
