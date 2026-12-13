# Three-way Gemma results — 2026-10-11

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

## Decision

Prototype shared-first, speaker-neutral heard context with a private selected
character suffix. Keep speaker selection, player priority, and interruption
permission authoritative in Unreal. Do not promote the experimental prompt
or an LLM-only director to live defaults yet.

## What actually ran

The valid harness-v4 artifact is
`Saved/Benchmarks/ThreeWayGemma/20261012-020837.json` (UTC filename; October 11
in the user's America/New_York timezone). The log is
`Saved/Logs/V05-ThreeWayGemma-QualifiedHarness.log`.

- Starter Gemma 4 E2B IT QAT `UD-Q4_K_XL`, CUDA0, pinned llama.cpp runtime.
- 144 controlled contributions: three layouts × two formats × two seeds ×
  12 turns, with three distinct characters.
- 48 natural contributions: baseline/refined × two seeds × 12 turns.
- 12 further turns through the actual reusable plug-in backend and its
  prepared-history/observation APIs.
- Three grammar-constrained public-only director probes.
- Editor compilation and experiment execution passed. Model-quality findings
  are warnings, not silently converted into passing quality assertions.

See [method, rerun command, and limitations](ThreeWayGemmaExperiment.md).
Initial invalid/incomplete artifacts are explicitly excluded there.

## Context/cache result

Aggregated across seeds 42 and 73. Reuse is reused/prompt tokens over all 24
turns per row; mean prefill excludes each run's cold first turn.

| Compact layout | Current template/fallback: reuse / prefill | Explicit Gemma 4 turns: reuse / prefill |
| --- | --- | --- |
| Character-first | 29.3% / 32.86 ms | 29.1% / 27.90 ms |
| Shared-first | 68.6% / 16.70 ms | 68.2% / 13.11 ms |
| Shared-first + identity reminder | 66.2% / 13.50 ms | 65.9% / 13.67 ms |

This is measured reuse of a single active native sequence, not a claim that
shared multi-sequence KV branches or live lookahead are implemented. Prompts
were compact and independently generated transcripts diverged; configuration
order and timing variation limit causal comparisons. No RAM/VRAM savings or
end-to-end latency improvement was measured. Decode, TTS, playback, frame
contention, and initial buffering still contribute latency.

The pinned low-level template helper did not render this GGUF's richer Jinja
template. The runtime-format lane used the existing plain-role fallback;
the explicit-native-token lane followed Google's published Gemma 4 text format.
Both worked on controlled probes. No broad quality win from changing chat
format alone is established by this small study; any production formatter
change needs existing guard/tool/model regression coverage.

## Character consistency and knowledge

Across controlled runs, the exact probes detected no cross-character private
codes, no unspoken `UNHEARD_SAFFRON_813` suffix entering later dialogue, no
missed `BLUE_LANTERN_264` speech recalled by the absent listener, and no wrong
first-person identity markers. The actual backend completed its 12-turn lane
with the same tested boundaries. No private code appeared in any of the 204
controlled/natural/native contributions.

These exact checks are narrower than semantic consistency. Manual review found
that the actual-runtime attribution probe said **“You told me that Ada supplied
the dispatch label”** despite that fact being an NPC observation, suggesting
that the current player-oriented history wrappers blur provenance. That
supports typed speaker observations and neutral scene-direction input rather
than wrapping every environmental message as player speech.

## Free conversation was not release-quality

The baseline often repeated earlier questions and invented completed actions:
“I've just logged the crate's dispatch,” personally securing the crate, or
checking the hull without a matching game receipt. It also invented a satchel
and manifest details. Eighteen of 24 baseline lines began with a speaker-name
label despite spoken-only instructions.

Adding near-generation authoritative state receipts, a concise identity reminder,
anti-repetition instructions, and a `[[NO_CONTRIBUTION]]` option removed those
leading labels in all 24 refined lines. However, it did **not** solve grounding:

- Ada still said **“I have recorded the crate's dispatch details”** while the
  explicit dispatch-recorded receipt was false.
- Mina still claimed a satchel in one run.
- Another run described the ferry as slow/rough without supplied evidence.
- Repeated and closely paraphrased questions persisted. Exact-repeat checks
  found two baseline cases and one refined case, understating semantic loops.
- Neither refined run selected silence even once.

The crude phrase flags missed some of these paraphrases; their low count is
not a clean bill of health. Prompt-only permission to remain silent is
insufficient. The coordinator should bound autonomous continuation, track
answered questions/novelty, yield when no useful contribution exists, and
validate action claims against authoritative game state. An NPC's generated
claim must not become a completed action, canon, or an unverified new blocker.

## Director and NPC interruption

The grammar guaranteed parseable scheduling JSON, but the model matched the
expected semantic policy in only one of three probes:

| Probe | Model decision | Expected game policy |
| --- | --- | --- |
| Taro addresses Mina | Mina next; no interruption | Same |
| Ada has an urgent game-reported fire warning | Ada next; **no** interruption | Ada may interrupt |
| Player begins speaking to Taro | Taro next | No NPC follow-up; player has the floor |

Each advisory call cost about 0.40–0.50 seconds on this machine. It could run
ahead, but should not be necessary for obvious deterministic priority rules.
The artifact records what game-owned player/safety overrides would do. Those
are offline fixture decisions, not implemented live NPC-interruption behavior.

A hybrid coordinator can schedule an NPC cut-off without giving one omniscient
LLM all private sheets. It needs public turn metadata, game-owned urgency,
audibility/eligibility, current speaker motivation, a validated candidate,
and a presentation boundary. The selected speaker still generates from its
own private profile and heard history. Cancel the old speaker's unspoken
suffix and dependent drafts before committing the new speaker's delivered
line. Exact mid-word overlap still requires trustworthy audio alignment;
the current safe accounting boundary is a completed speech segment.

## Next implementation gates

1. Typed, attributed scene transcript and scene direction without player-role
   provenance confusion; preserve separate per-character hearing/private state.
2. Shared-prefix preservation with safe rollback/revision checks, not arbitrary
   KV splicing after an earlier persona changes.
3. Game-owned next-speaker selection, contribution/stop policy, and immediate
   player-floor override; model nomination only as optional advisory input.
4. One dependent prepared follow-up while current speech plays; invalidate it
   on interruption, movement, changed world state, or missing audibility.
5. Grounding/loop regression probes and real-device/live-scene acceptance before
   deeper text/PCM lookahead or autonomous NPC interruption is enabled.

No live prompt, router policy, demo asset, model weight, Git branch publication,
or marketplace package was changed by this experiment.

## Shared transcript implementation follow-up

After the experiment above, the local v0.5 implementation added immutable
batch delivered-speech entries, listener-specific history references, explicit
NPC-observation attribution, and a non-player scene-direction wrapper. It did
not change the low-level model template fallback or enable shared GPU KV reuse.

The harness-v5 actual-backend-only rerun is saved in
`Saved/Benchmarks/ThreeWayGemma/20261012-023005.json`; log:
`Saved/Logs/V05-SharedTranscript-Gemma.log`. It has 12 completed contributions,
three isolated personas, and `report_valid=true`. It exercises batch receipts,
Mina missing two contributions, an interrupted Taro prefix, and private-code
probes. No exact hidden/private/missed-observation marker checks fired.

The attribution probe now says "Ada supplied the dispatch label, and Taro
proposed the ferry" rather than attributing the NPC observation to the player.
That is useful evidence from one deterministic run, not proof of universal
speaker attribution. Manual review still found a semantic role mix-up: Taro
said his job was to carry the crate, although he is the mechanic and Mina is
the courier. The exact-marker scorer missed that error. Autonomous-scene
quality, real audio handoffs, and cache-speed improvements remain unqualified.

Editor and Shipping builds and clean Full distribution validation passed.
The regression suite returned 35 successful test statuses: 34 executed checks
plus the explicitly skipped opt-in experiment. The separate opt-in native
12-turn run also completed successfully. No demo asset, commit, remote branch,
or release package was changed by this implementation follow-up.
