# Conversation-brief experiment results — 2026-10-16

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

## Outcome

The bounded director mechanism executes correctly, but **neither automatic
briefing nor the strict stalling/re-brief path is promoted to live defaults**.
This is not evidence that every briefing design fails; this tested design did
not establish a reliable grounding benefit or a latency win worth its costs.
No new starter settings/nodes, runtime behavior, model files or native DLLs
were changed. No commit, push, archive or upload was made.

## Method and retained evidence

Installed Gemma 4 E2B QAT and Qwen 3.5 4B IQ3, pinned existing llama.cpp runtime,
CUDA, Q8 K/V, 16K, seed 42, reasoning disabled, 192-token cap. The character
target is two concise sentences. See [the design](ConversationBriefing.md).

The initial comparison froze 16 independent questions, eight development and
eight validation, before any run. Each model answered all questions in three
modes: normal grounding, optional pre-conversation brief, and strict/re-brief
candidate. That is **96 final replies**. Mode order alternated per question.
The initial director saw the approach hint and fact catalog, never the actual
question or rubric. A refresh could see the actual question, never its rubric.

After reviewing those results, one focused harness revision was tested on
**only the original eight development questions**: 48 further final replies.
The revised initial request discourages unrelated travel facts; refresh removes
the obsolete approach hint and places the actual question last. The topic gate
receives an explicit selected-fact JSON boundary. These are development results,
not a second untouched validation score. The original validation was not rerun
or renamed as new evidence. No aggregate keyword-based accuracy score is used.

Across both comparisons there were 144 final replies, 10 additional unplayed
bridging candidates and 14 director outputs. All director outputs passed the
ID/schema checks, which did not guarantee relevant selection or truthful final
dialogue. Every raw output and timing is preserved in:

- `Saved/Benchmarks/ConversationBrief-<model>.json`
- `Saved/Benchmarks/ConversationBrief-<model>-focused-development.json`

All modes share the same explicit source facts. In particular, the canal fact
now explicitly says boat passage is BLOCKED. Its improvement over the earlier
ambiguous "barrier down" fixture cannot be attributed to director briefing.

## Semantic findings

- Initial Gemma selected canal and bridge facts; Qwen also selected ferry and
  repair limitations. Focused selection narrowed this to canal only for Gemma,
  and canal plus limitations for Qwen. These are valid IDs but not necessarily
  a complete answer kit: Gemma omitted the repair-time unknown.
- Gemma's delivery answer improved from an unsupported plan to check delivery
  status to a direct statement that delivery remained pending. Many other
  correct answers were already correct without a brief.
- Missing biography remained a failure: Gemma invented station apprenticeship
  in both normal and brief modes, and added Taro as mentor in the initial strict
  mode. The current world explicitly says training history is unknown.
- Both models sometimes mixed the separate canal winch and broken bridge rail.
  A focused Qwen brief reply said repairs were underway despite the source
  saying none had started. Valid director IDs did not prevent this contradiction.
- Qwen retained its unwanted general-knowledge refusal. Briefing also sometimes
  redirected a friendly-chat preference question into canal/bridge facts, or
  falsely said Ada did not know who Taro was. Gemma generally remained more
  natural on these general/opinion questions in this sample.
- The initial gate chose Rebrief only once for Gemma and three times for Qwen,
  missing several questions whose local facts were absent from the brief.
  Focused Gemma still chose Rebrief only for the private appointment; its gate
  treated other world facts as available despite the selected-fact boundary.
  Focused Qwen re-briefed five of eight questions, including unnecessary refreshes
  for repair time and authority already covered by its selected F2.
- Initial Gemma's appointment refresh selected old travel facts rather than
  the appointment fact. The focused revision selected F8 correctly. Qwen also
  selected relevant F4/F5/F8 on several refreshes. This improvement in selection
  was not a general solution for final-answer accuracy.
- Bridging did not reliably meet the desired nonbinding, meaningful behavior.
  Some bridges simply answered the question and then the final answer repeated
  it. Qwen introduced promises to ask/check, a future Taro inspection, or asked
  why bandages were needed after the player had asked only for their count.
  Those are not accepted as successful latency-hiding conversational additions.

The gate still sees the full NPC context as well as the restricted selection;
its failure to respect that logical boundary is a limitation of this tested
architecture, not something corrected using expected fixture labels. An
isolated brief-only coverage classifier would be a distinct future experiment,
with its own cache-switching cost, rather than a demonstrated fix here.

## Measured costs

Median post-transcription full-draft wall time in milliseconds, initial 16
questions (variable reply lengths; not first token, TTS onset, or pure decode):

| Model | Normal | Brief | Strict/re-brief |
| --- | ---: | ---: | ---: |
| Gemma | 1,064 | 1,100 | 1,290 |
| Qwen | 293 | 298 | 499 |

Initial director generation cost about 541 ms for Gemma and 137 ms for Qwen;
focused generation cost 418 ms and 114 ms. These costs could potentially occur
before player input in a live scheduler, but are not declared free or hidden.
Per-session priming is also separately recorded. Original strict gate medians
were about 123 ms and 188 ms, not the previously measured 32-ms different
decision workload.

On the focused eight development questions, normal/brief/strict medians were
1,223/1,055/1,299 ms for Gemma and 274/269/854 ms for Qwen. Different generated
lengths and one sequential run do not establish a speedup.

For Gemma's initial appointment question, normal preparation took about 996 ms;
strict mode took 131 ms gate + 1,087 ms bridge + 654 ms director refresh +
1,327 ms final reply = 3,200 ms. Even the proposed bridge was ready later than
the ordinary complete answer in that case. Focused strict reduced the sum to
2,704 ms but still did not show an advantage. Focused Qwen clinic strict took
about 843 ms versus an ordinary reply in roughly 274 ms.

All work here is serial, with no audio playback, TTS generation, live player
interruptions or approach-time overlap. A bridge question must yield the floor;
the subsequent offline draft is not authorization to talk over a player answer.

## Engineering validation and recommendation

Both native comparisons completed on both models; deterministic contract tests
passed on all runs. Tests reject invalid IDs/extra free-form fields and verify
scope/revision invalidation and no committed speculative bridge/director text.
Editor Development and Win64 Shipping builds passed. The first build required
ordinary include-order and string-concatenation corrections, then compiled.
These are execution/contract checks, not semantic-quality passes.
Clean Full distribution validation passed with 226 byte-verified files;
maintainer experiment sources were excluded, and only that invocation's new
disposable stage was removed. Existing weights, archives and native artifacts
were reused in place. Recurring app-originated LFS scratch was cleaned only
under the previously approved stale/exclusive-lock policy; no permanent Git
filter bypass, process-killing service, staging or history changes were made.

Keep the prototype opt-in. Do not make every topic change stall, and do not
promise that a selected fact list binds free-form dialogue. A useful next
candidate should demonstrate a concrete gain on unseen questions, including
misleading approach hints, without adding needless questions or replacing
natural uncertainty with new claims. Gameplay remains authoritative.
