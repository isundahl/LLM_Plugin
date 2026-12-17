# Background creative director (v0.5 offline demo)

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

This maintainer-only prototype supersedes the help-tag/character-annotation
protocol in [the October 16 experiment](CreativeDirectorResults-2026-10-16.md).
The original experiment below is **not connected to the live router, TTS, Blueprint defaults or SaveGame**.
An opt-in runtime integration now exists separately; see
[character enrichment and automatic lore vocabulary](CharacterEnrichment.md)
for its actual scheduling, receipt limits and qualification gates.
There is no change to published Starter downloads or DynamicLore permissions.

## Conversation path

The first reply uses normal character/world context, with no director generation in
front of it. Character replies are ordinary prose: no JSON, help tag, or memory
annotations. After delivered speech, the director receives the actual transcript,
private canon, hard world state, creative permissions and game clock. The
final background job has two internal stages on the **same loaded model**:

1. A binary memory gate asks whether each delivered sentence adds a new,
   allowed, non-contradictory personal fact, including semantic paraphrase
   deduplication. Only a `yes` runs the separate family/backstory/habit/recent
   activity classifier. Both decisions use the loaded model, not keyword rules.
   The exact receipt text is the citation; the speaking character supplies no
   annotations. Mechanical deduplication and capacity checks also apply.
2. The creative director uses the resulting proposed canon and writes free-form
   conversational points, provisional character depth and optionally one
   continuity-correction suggestion. Its wire memory array is empty because
   extraction was already handled by the internal model decisions.

This uses separate lightweight sessions, not a second model. Code does not
classify meaning from keywords. Splitting memory from free-prose generation
was necessary after the combined JSON task repeatedly saved greetings or
mislabelled routine as family; exact quote matching alone did not solve that.
An intermediate single-letter/logit-only classifier also failed obvious Gemma
cases. The current variant generates a yes/no word then, only if needed, a
category word through tiny grammars, with twelve-token allowances rather than
scoring letter codes. Independent synthetic cases test novelty, paraphrases,
greetings and hard-state assertions without relying on generated conversation.
Memory and plan changes publish together only when the snapshot/job completes.

Nothing instructs a player to follow a script. An absent/expired plan does not
disable greetings or ordinary contextual answers and does not insert a stalling
line. New concrete biography still belongs in director-supplied material, not
unrestricted character improvisation. Prompt compliance is probabilistic.

## Scheduling contracts

The deterministic state machine models one coalesced background job per
character. A delivered exchange marks it dirty; a world revision invalidates
the old plan. Minimum attempt spacing is five seconds, including failed attempts.
Unchanged wall-clock ticks do not regenerate a plan. At least fifteen minutes
of elapsed game time and thirty seconds since a successful refresh can also
make an otherwise unchanged plan due. These are experimental policy values,
not new customer-facing settings.

Player input invalidates an in-flight snapshot and has priority. Results must
match character, world revision, snapshot and active job ticket. Incomplete,
cancelled, failed or stale work cannot replace the prior usable plan. A world
change makes that prior plan unusable. Model completion is not presentation.

The native demo executes serially and advances a virtual opportunity clock.
It does **not** implement a real worker priority queue or measure inference
overlap with audio/STT. Its scheduler contracts and decoder cancellation are
tested separately. A single loaded model still serializes all inference.

## Memory and continuity repair

The internal director's model-owned memory decisions, not the speaking character,
select memory from delivered Rowan sentences. Host checks require a matching NPC speaker, turn, world revision,
exact whole-sentence quote and delivery receipt covering its end. Only that
spoken sentence is retained, not extra attributes from the proposal. Player
claims, other speakers, unplayed/partial sentences and paraphrases are rejected.
The model selects yes/no and then a category for complete delivered sentences.
Input includes authoritative facts and established private canon, including
already selected sentences from the same refresh. It does not constrain the content of new
creative points/developments to those sentences.
Sentence splitting is punctuation-based and conservative, not a linguistic
parser; abbreviation-heavy dialogue needs further coverage.
Host-generated provenance keys deduplicate replay; the six-entry private memory
cap never silently evicts existing entries. This is an in-memory experimental
ledger, not durable game storage.

Those checks establish provenance, **not semantic truth**. The model must still
identify permitted personal detail and preserve earlier canon. A family-category
label cannot prove that a sentence does not also contain an invented game event.
No generic semantic validator is claimed. Newly spoken facts not extracted by
the director can still be missed; inspect the transcript and ledger together.

Recovery suggestions cannot rewrite audible history or become canon merely
because they were planned. They should acknowledge or clarify a mistake, not
fabricate a repair, purchase or permission to excuse it. The demo includes one
explicitly injected pump-status error as a separate recovery probe, not as an
unreported model failure or part of the ordinary conversation score.

## Optional bounded thinking

Thinking remains **off by default**. It is distinct from the Gemma assistant's
target-verified [MTP decoding](GemmaMtp.md), which can accelerate ordinary output
without generating private reasoning. The old approximately 2.1-second Gemma
refresh median was already a thinking-off result; disabling thinking alone
does not remove that measured cost.

`ProbeBackground` is development-automation-only. It temporarily selects the
verified Gemma 4 or Qwen 3.5 thinking protocol for that job; it does not alter
the model manifest or ordinary speech configuration. Gemma's local manifest
still has reasoning disabled. Explicit experimental invocation tests its known
thinking format rather than silently changing Starter capabilities.

Thinking applies to creative planning, not the category-word memory decisions.
Thinking and final structured output have separate token allowances. The demo
uses zero or 32 thinking tokens, up to 1,000 ms thinking time, 384 final-output
tokens, and a 12,000 ms total job ceiling including memory selection and prompt work. The total timer
and cancellation callback are checked between native calls/tokens. A single
prefill/decode/synchronization call can overrun the deadline: this is cooperative
cancellation, not a real-time OS guarantee. When only the thinking allowance is
exhausted, the known thought channel is closed before JSON-constrained output.
When the whole job expires or is cancelled, all partial output is discarded.
Output capacity is reserved separately from thinking. Private thoughts are not
returned, logged, spoken, committed as history, or stored as canon.

This original demo uses an unbounded-string grammar plus bounded token and parser
limits, avoiding the older probe's costly length-expanded grammar. Do not
attribute all speed differences to scheduling or thinking. By default temporary
KV is invalidated because it is not a canonical delivered prefix. The later
[memory/brief experiment](MemoryBriefExperiment-2026-10-17.md) separately tests
bounded fields and opt-in retention of verified input only, never generated
control output. Neither is a new live-router default.

The new probe checks grammar validity among the 64 highest-logit tokens first.
If none are legal, it falls back to the full vocabulary. This preserves greedy
argmax semantics rather than approximating constrained generation with top-k.
A diagnostic probe compares each selected token against full-vocabulary
grammar masking (allowing equal-logit ties). Sampling time/fallback counts are
reported separately. This optimization is confined to the new offline probe;
it does not silently change the live evaluator or dialogue sampler.

Verified template references: [Google Gemma thinking](https://ai.google.dev/gemma/docs/capabilities/thinking)
and [Qwen 3.5 chat template](https://huggingface.co/Qwen/Qwen3.5-4B/blob/main/chat_template.jinja).

## Reproduce and inspect

After an incremental editor build, close the editor and run:

```powershell
powershell -ExecutionPolicy Bypass -File Saved/Tools/RunBackgroundDirectorExperiment.ps1
powershell -ExecutionPolicy Bypass -File Saved/Tools/RunBackgroundDirectorExperiment.ps1 -Audit
```

Both existing Gemma and Qwen models are tested serially, without copying weights.

The audit saves synthetic rendered prompts, old/new contract comparisons with
and without grammar, independent memory cases, and Gemma MTP reference checks.
The Qwen no-thinking completion boundary is compared with its official text-only
chat template. No synthetic prompt capture is exposed in normal gameplay logs.
The revised contract removes the all-empty JSON example and requests useful
material. An empty refresh is no longer silently accepted as a useful plan;
the last good plan is retained. Explicit `no_safe_update=true` is a valid
no-update request, not a claim of successful creative enrichment. The native
conversation demo currently schedules enrichment requests, not that no-update mode.

See the [October 17 follow-up audit](DirectorAudit-2026-10-17.md) for prompt
findings, memory failures, actual MTP coverage and validation caveats.
Tests are `LocalMultimodalLLM.BackgroundDirector.Contracts` and
`LocalMultimodalLLM.Native.BackgroundDirector` (native opt-in required).
Reports: `Saved/Benchmarks/BackgroundDirector-<model>-think<N>.json`.
Logs: `Saved/Logs/background-director-<model>-think<N>.log`.

One continuous twelve-turn conversation covers a plan-free greeting, ordinary
routine, personal depth, family/career recall, hard-state questions and farewell.
No refresh sees the next player line. Accepted character prose receives simulated
full delivery; deterministic tests cover zero/partial/wrong-speaker receipts,
coalescing, stale results, priority and failure retention. Native checks exercise
deadline/cancellation discards and successful no-thinking resumption afterward.
Passing automation proves mechanics, not naturalness or grounding quality.

See [the measured results and remaining blockers](BackgroundDirectorResults-2026-10-17.md).
