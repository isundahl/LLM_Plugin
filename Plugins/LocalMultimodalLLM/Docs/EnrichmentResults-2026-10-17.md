# v0.5 enrichment integration qualification — October 17, 2026

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Local development results, not a release declaration. Setup and limits are in
[Character Enrichment](CharacterEnrichment.md).

Historical snapshot: the collection/biasing defaults and Pocket failure below
were subsequently addressed in the [October 18 speech pass](SpeechReliability-2026-10-18.md).
Its production-sized group regression passed; physical acceptance is still pending.

## Decisions and grounding

The initial letter-coded floor recheck regressed the frozen scene suite to
24/32. It was replaced with semantic `reply`/`wait`/`end` choices. On the same
loaded Gemma/native runtime, revised recheck: **30/32**, median **63.9 ms**;
verification-disabled baseline: **28/32**, median **63.2 ms**. These are sixteen
previously used scenarios in two roster orders, not independent blind trials.
No order disagreements. Remaining misses were final farewells interpreted as
another NPC turn; this check is not perfect conversational-floor reasoning.

Reports: `Saved/Benchmarks/SceneReliability/20261018-025453.json` (revised) and
`20261018-025516.json` (baseline). The rejected initial method is retained in
`20261018-025159.json`. Timings are cached offline selection on the maintainer's
hardware, not end-to-end player speech latency or a lower-end-hardware promise.

The eight fresh grounding outputs were retained for human semantic review. The
packet preserved several counts, intentions, attribution and private unknowns,
but still produced questionable boat-passage reasoning and offered an unsupported
inspection capability. Do not describe hallucinations as fixed. Report:
`Saved/Benchmarks/Grounding-gemma-4-e2b-it-qat-candidate-fresh-q8_0.json`.

## Memory, director and runtime

Focused receipt/privacy/scene/interruption/guard tests passed. Native maintenance
admitted the exact delivered quote “I enjoy humming quietly.” as a personal habit
without changing spoken history; deadline abort, unheard drafts, world invalidation,
undo and reset were checked. This simple maintenance job took about 270 ms,
not a broad creative-director quality or performance benchmark.

Earlier probes admitted an unsupported physical-condition point. The runtime now
uses neutral structured source facts, task-specific control instructions,
question-topic points and a separate review. It can also reject benign material
or produce no accepted brief. The final simple quote test admitted memory but
published no creative brief. This conservative integration remains opt-in;
larger false-admission, false-rejection and conversational-usefulness tests remain.

The real-worker/Pocket/audio-renderer test passed with enrichment enabled:
three buffered turns actually released, interruption discarded the future branch,
foreground audio recovered, and one background maintenance job completed. It uses
synthetic player activity/transcript injection, not a physical mic or MetaHuman.
Report: `Saved/Benchmarks/LiveLookahead-gemma-4-e2b-it-qat-buffered-directed.json`.

An earlier live attempt hit Pocket's unchanged eight-second synthesis guard.
That failure is preserved as `Saved/Logs/enrichment-live-duration-guard.log` and
`Saved/Benchmarks/Enrichment-live-duration-guard.json`. The final mechanics fixture
uses fixed speech seed 42, one-sentence replies and 48-character segmentation.
Production's 96-character setting and safety guard were not weakened. Passing
this fixture does not qualify arbitrary Pocket prose or resolve that model issue.

## Speech vocabulary

Automatic term collection, scoped private-lore isolation, refresh/removal, tag
activation, bounds, literal aliases and score-injection rejection passed.
Automatic terms never enable transcript body correction. Authored priority values
are preserved; authored terms get shortlist preference separately.

Greedy and experimental per-stream hotword paths both transcribed the existing
English/German/Spanish/French fixtures. The latter reported three submitted
hotwords per stream; the default reported zero, as expected. The matching NVIDIA
vocabulary was verified against all 8,192 token IDs. These fixtures do **not**
measure rare-name improvement or false bias. Native biasing stays opt-in pending
a representative rare-name/noise/silence/ordinary-word corpus.

Editor Development, Shipping and Full distribution validation are required gates.
The validation runner reuses one disposable stage and verifies bytes before
removing it. No new full model copies, Git commits, pushes or public uploads were
made for this integration. Physical scene/microphone acceptance remains next.
