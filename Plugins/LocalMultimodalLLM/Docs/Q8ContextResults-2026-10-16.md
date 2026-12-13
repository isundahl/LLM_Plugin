# Q8 / 16K and grounding follow-up — 2026-10-16

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

Development branch only. No commit, push, native-library replacement, archive
publication or upload is part of this change. Existing published v0.3 packages
remain unchanged.

## Controlled cache comparison

Same installed Gemma 4 E2B QAT and Qwen 3.5 4B IQ3 models, pinned llama.cpp
`51ce9c11a6f2dfa895696c0048c4333e8953b728`, CUDA, reasoning disabled, seed 42,
96-token output cap. Sixteen fixed native-runtime grounding fixtures were run
at 8K/F16, 8K/Q8, 16K/F16 and 16K/Q8 for each model: **128 responses**. Each
load checks the effective `kv=.../...` status, not just requested settings.
The grounding formatter stayed unchanged during this matrix.

Both cache types produced identical replies at 8K versus 16K for each model on
these short inputs. That does not prove long-context equivalence: the prompts
already fit 8K, so increasing the allocation alone supplied no new evidence.
F16 versus Q8 changed some wording and selections. Manual review found no clear
systematic loss of grounding or dialogue quality in this small sample; the
same major existing hallucinations remained in both. This is not a perplexity
measurement, multi-seed statistical equivalence test, or blanket model-quality
guarantee. In particular, Qwen still invented clock-related actions/current
weather and Gemma still borrowed another speaker's biography in the old
reminder format. Q8 does not fix those failures.

Eight additional frozen validation fixtures per model were then run at 16K
with both precisions (32 more responses). Review found a consequential
individual regression: Gemma F16 said the jammed, lowered canal barrier could
not be passed; Q8 said it could be passed, despite acknowledging the jam.
The fixture says the barrier is down but does not explicitly encode a separate
`boat_passable=false` state, so the answer also exposes an inference ambiguity;
it must not be silently discarded or counted as success. Both precisions
invented Ada's missing training history. Qwen Q8 refused the general metal
expansion explanation that F16 partially supplied; Q8's bell continuation was
more restrained than F16's unsupported spring detail. Inventory, pending
delivery, private appointment details and ordinary conversational preference
were handled consistently. No fixture or prompt was retuned after these runs.

Thus the small original matrix's lack of a systematic decline is **not**
evidence of quality equivalence or zero consequential regressions. Q8 is the
requested memory-oriented development default, with F16 still selectable.
Game-authoritative consequential states and tool validation remain necessary;
generated dialogue must not authorize passage, rewards or completed actions.

Full prepared-reply wall-time medians, milliseconds (variable reply lengths;
not pure decode, one-slot director latency or a controlled speedup claim):

| Model | 8K F16 | 8K Q8 | 16K F16 | 16K Q8 |
| --- | ---: | ---: | ---: | ---: |
| Gemma | 851 | 807 | 817 | 807 |
| Qwen | 233 | 256 | 218 | 229 |

The default was therefore changed to **Q8 K/V plus 16K**, with explicit F16 and
custom-size overrides retained. New/parser-omitted/legacy-path configurations
inherit the defaults. Explicit older `standard` (8K) manifests retain 8K. Local
maintained model manifests were updated; a tracked Starter template now lives
in `Examples/Models`. Root Models remains excluded release/test input.

## Grounding experiment — not promoted

An opt-in development-only `-LocalLLMGroundingEvidenceExperiment` replaces the
current reminder with a compact, escaped evidence packet. It separates the
listener's identity, public game facts, that session's private facts, actual
returned tool outcomes and at most three recent attributed heard claims. It
does not read other sessions, promote a speculative parent into heard history,
parse free text into supposedly executed actions, mutate game state, or add a
verification-model call. Whole entries are bounded rather than cut mid-fact.

The eight development fixtures were run for each model at 16K/Q8 (16 additional
responses), compared with the matrix's matching configuration. Gemma stopped
borrowing the uncle in that sample, but replaced it with an unsupported negative
claim about its training. Some replies correctly distinguished completed
inspection from unsafe crossing. Qwen invented a station-master mentor,
misattributed a crate and denied the confirmed inspection. This was **not a
reliable improvement**, so it remains an opt-in maintainer experiment, compiled
out of Shipping selection. Normal users keep the previous reminder. No new
grounding UI settings or starter Blueprint work are required.

Next grounding work should use real game-owned action states/evidence and
selective consequential-claim checks, not assume that more context or another
large instruction block guarantees truthful free-form dialogue.

## Populated context, restore and backend checks

`Native.CachePrecision` exercises real Q8 loading, two-session switches,
discarded drafts and explicit Flash-Attention-off F16 fallback.
`Native.LongContextQ8` primes a ledger larger than 8K, saves/restores it across
another character, retrieves a supplied passphrase, then rejects unpresented
NPC text from post-cancel history. A real player's question may remain in
history; that is not leaked speculative speech.

An initial long-context test measured state **after cancellation**, incorrectly
assuming a recurrent backend must retain its KV through unsupported partial
rollback. It was corrected to measure a primed sequence before drafting, then
test cancellation separately. Another initial assertion wrongly required real
player input to vanish on cancellation; it now specifically rejects the
unpresented answer while requiring a verified reusable prefix. These are probe
corrections, not evidence that a runtime cache-loss bug was fixed.

Seven populated/backend tests passed: CUDA CachePrecision and LongContextQ8
for both models, Vulkan CachePrecision for both, and CPU CachePrecision for
Gemma. Explicit Flash-Attention-off fallback was exercised; the context-create
failure fallback was code-reviewed, not fault-injected.

Gemma's populated probe used 13,047 prompt tokens and saved 46,090,868 bytes
(43.96 MiB) of primed sequence state. Qwen used 14,240 tokens and saved
300,923,444 bytes (286.98 MiB). Both retrieved the supplied passphrase after
switching characters. Qwen also invented a shelf/key detail in its response:
the mechanical retrieval pass is not a grounding-quality pass. Neither these
probes nor a mechanical test pass means the full generated reply is correct.

The final runtime regression passed all **32 checks** (29 Gemma, three Qwen),
including actual Pocket playback, lookahead parent delivery, deferred history,
player-floor backup, interruption receipts, the 12-turn shared-cache run,
manifest defaults/migration and native Gemma text smoke. Editor Development
and the final Win64 Shipping compile passed. These runs used NullRHI, not a
rendered MetaHuman visual check or a newly packaged game.

Clean Full distribution validation passed: 224 files, 1,014.6 MiB. Each staged
file was byte-verified against its canonical source and only that invocation's
new disposable staging tree was removed. Published packages remain untouched.

## Reproduce / local evidence

- `Saved/Tools/RunQ8GroundingMatrix.ps1`: two serial models, four cache/context
  configurations each. `-Evidence -DevelopmentOnly` runs the isolated reminder
  experiment instead.
- `Saved/Benchmarks/Grounding-<model>-candidate-<8192|16384>-<f16|q8_0>.json`:
  exact fixtures, rubrics, full responses and preparation times.
- `Saved/Benchmarks/Grounding-<model>-candidate-evidence-development.json`:
  the rejected experiment, kept separate from cache comparison.
- `Saved/Tools/RunQ8Validation.ps1`: real cache/backend/long-context checks;
  `-Fresh` runs eight newly frozen validation fixtures with F16 versus Q8.
- `Saved/Tools/RunGroundingRegression.ps1 -LogTag q8-final-regression`:
  group/director/renderer/cache/interruption regression.

All weights are reused in place. Test fixtures/logs/runners remain small Saved
outputs; tests are excluded from clean customer staging. The recurring read-only
app diff/LFS scratch problem was contained with previously approved process and
exclusive-lock checks. With separate explicit approval, the confirmed-stale
October 13 index lock was quarantined under Saved/Maintenance and index stat
metadata refreshed; staged paths, modes and blob IDs were verified unchanged.
Git objects/history and model/archive/assets were preserved. No disk-space
bypass or duplicated native build workspace was
introduced. See [ContextAndCache.md](ContextAndCache.md) for integration details.

The index-lock repair did **not** resolve app-originated repeated DLL scans:
with the scan-killing guard stopped, fresh scratch still accumulated. No
permanent process-killing service, LFS-filter bypass or assume-unchanged flags
were installed. App restart/reproduction remains necessary before treating this
as resolved; see Saved/Maintenance/GitLfsInvestigation-2026-10-16.md.
