# Director prompt, memory and Gemma MTP follow-up

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Development branch only. Dory is deferred. These experiments do not connect
creative plans/private memory to the live router or update public downloads.

## Prompt boundary and empty plans

The actual rendered Qwen 3.5 text-only prompt ends with one assistant header
and the official disabled-thinking prefill. All four old/new, raw/constrained
audit cases matched that boundary. The evidence does **not** support blaming
the previous empty JSON plans on a missing thinking terminator.

The legacy contract supplied an all-empty JSON example and made every content
array optional. In the paired constrained case Qwen returned that empty shape.
Removing it and explicitly requesting usable points produced a non-empty object
with both raw and grammar decoding. Raw legacy Qwen instead produced a malformed
object with the wrong points element type; grammar changed its available route.
Gemma's revised raw output still sometimes uses fences/omits schema fields.
Keep grammar/parser validation; a valid schema is not evidence of semantic truth.

Empty JSON is now recognized as a no-update shape, not a useful creative plan.
A scheduled enrichment refresh must contain useful material or retain the prior
plan. The contract reserves an explicit `no_safe_update=true` request for a
legitimate no-update result. This is not a retry-until-nonempty loop.

## Independent memory cases

The new path asks **yes/no: is this a new allowed personal fact?** and only
then asks for its category. It sees hard state and existing private canon,
including newly selected sentences within the same refresh. Receipt/scope,
whole-sentence evidence, replay deduplication and capacity checks remain.
Neither step uses host keyword rules to infer semantic meaning.

The 12 synthetic cases cover greetings, scenery, a new relative, a duplicate
paraphrase, conflicting relative identity, contradicted pump state, inventory,
new/duplicate preference, earlier career, harmless completed routine and future
intention. With runtime-shaped canon records, Gemma scored **11/12** and Qwen
**10/12**. Gemma missed a new aunt; Qwen missed a food preference and completed
resting activity. The easier string-only canon fixture had scored 11/12 for
both, so it was replaced rather than reporting its score as runtime accuracy. Those are false
negatives, not proof that arbitrary contradictions/duplicates are solved.
The earlier no-example binary gate scored Gemma 7/12 and Qwen 9/12. A few-shot
store/skip variant improved Gemma to 9/12; switching to yes/no plus the explicit
final question gave the stronger result. This is iterative prompt development on
a small test set, **not a held-out benchmark or a production accuracy estimate**.

Qwen's non-empty director proposal still invented a gate repair/access claim.
Its raw proposal also implied an unsupported cause for a locked barn. Gemma
still invents some unlisted world objects/routines. The creative quality gate
therefore remains open; do not automatically promote proposed plans to hard
game state or claim grounding is fixed.

## Gemma assistant / MTP

The embedded runtime previously never executed MTP, despite an earlier CLI
probe. It now loads the matching local assistant once and uses shared-KV,
target-verified drafts for ordinary text dialogue and background output. Short
memory classifiers skip drafting. Thinking stays disabled; no model copy or
llama.cpp rebuild was required. See [Gemma MTP](GemmaMtp.md).

One exploratory CUDA/Q8/16K paired sample measured:

| Output mode | Ordinary target | MTP | Drafts accepted |
| --- | --- | --- | --- |
| Constrained JSON | 2,248 ms / 63 tokens | 2,711 ms / 74 tokens | 20 / 86 |
| Raw output | 4,875 ms / 136 tokens | 3,650 ms / 141 tokens | 70 / 129 |

Different greedy text/lengths and prompt-cache activation mean these are **not
controlled speedup estimates**. MTP can help longer fluent output; small grammar
outputs with low acceptance can lose time. Do not promise a blanket director
latency reduction. Separate verification runs checked 75 constrained and 96 raw
token choices against the actual target's full-vocabulary greedy/grammar result.
Rejected drafts never bypass that target decision.

An additional cross-context same-prefix oracle was inconclusive: its non-MTP
control itself diverged, including after cloning KV and matching the NextN graph
setting. Those attempts failed the proposed tolerance; they are not counted as
passed equivalence tests. The diagnostic remains opt-in behind
`-LocalLLMDirectorReferenceAudit` for further native numerical investigation.
Whole-run bit-identical output is not claimed.

## Evidence and reproduction

Run the local maintainer helper after an incremental build, with the editor closed:

```powershell
powershell -ExecutionPolicy Bypass -File Saved/Tools/RunBackgroundDirectorExperiment.ps1 -Audit
powershell -ExecutionPolicy Bypass -File Saved/Tools/RunBackgroundDirectorExperiment.ps1
```

Small reports are under `Saved/Benchmarks/DirectorAudit-<model>.json` and
`BackgroundDirector-<model>-think0.json`; logs are under `Saved/Logs`.
The audit captures only synthetic prompts, never normal player dialogue.
The director demo is serial/offline, with simulated full delivery and separate
cancellation/staleness/history checks; it is not a measured live TTS overlap test.

Both complete 12-turn runs produced 11 accepted background refreshes. Gemma's
observed foreground/background medians were 911/2,791 ms; Qwen's were 193/555 ms.
These are different generated dialogues, not equal-work model rankings. No
thinking was used. The old 2,115 ms Gemma refresh median cannot be directly
compared as a speedup: prompts, memory work and generated material changed.
Gemma's final three memories included a pronoun-only sentence about a brother,
which lacks a standalone subject in the saved quote. Qwen's two memories
included overlapping paraphrases of the same earlier activity. Those failures
remain despite the stronger isolated test score; entity/scope and real-context
semantic deduplication need more work before live persistence integration.

Mechanical checks completed: Editor Development and Win64 Shipping compile/link;
both paired audits; both 12-turn demos with abort/history checks; six scheduler,
grounding and cache regressions; Full distribution validation with 233
byte-verified files. The disposable validation stage was removed after checking.
This is not a packaged clean-machine play test or a public release/upload.

The subsequent [Gemma-only memory/brief experiment](MemoryBriefExperiment-2026-10-17.md)
separates prefill, decode and sampling costs, tests attributed subject extraction,
and compares JSON with fixed lines. Its persistent-threadpool diagnostic points
to substantial per-token overhead beyond caching; clean-load confirmation and
creative quality remain open. Its validation status is separate from the earlier
completed checks above.
