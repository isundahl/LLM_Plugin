# Creative conversation director (v0.5 offline prototype)

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

**Historical protocol:** the newer [background director demo](BackgroundDirector.md)
removes the help tag and character memory annotations, skips pre-greeting
planning, and tests director-owned memory extraction and opportunistic thinking.
The description below records the earlier experiment, not the new wire format.

This is a maintainer-only experiment, not enabled in the live demo or released
Starter. It supersedes the earlier fact-ID-selection/stalling proposal. The
[earlier measurements](ConversationBriefResults-2026-10-16.md) remain historical
evidence for that different design, not a test of the creative design below.
There is **no buy-time dialogue stage** in this prototype.

## Intended roles

The director uses the character, visible world context, delivered conversation,
current game time, time since the last visit and persistent developed canon to
write free-form **conversational points**. It can add plausible personal depth:
background relatives who need never appear in a level, harmless history, habits,
and mundane off-screen activities consistent with elapsed time. These are
deliberate story development, not failures merely because they were not authored
beforehand. There is no fixed fact-ID catalog or canned response menu.

The game supplies the creative leash. Hard state, existing character canon,
privacy and actual gameplay outcomes still take precedence. Inventing weeding
or a quiet rest is different from repairing a game-owned pump, producing
inventory, completing a quest, granting access or inventing player consent.
A schema/category check alone cannot prove a proposed story is defensible;
semantic consistency is an explicit evaluation criterion, not a solved validator.

The character speaks from its context and the current director plan. When it
needs new material, it returns a hidden **help request**, not spoken confusion
or filler. The director updates the plan against the actual conversation, then
the character retries. The offline prototype bounds this to one refresh/retry;
a second help request is reported as blocked, never an indefinite loop.

## Scheduling intention versus current test

An initial plan can be prepared when a conversation becomes likely. After an
NPC line is prepared, the director can refresh against that line while audio
plays and while the player composes/speaks their reply. It must not see the next
player line before that line exists. A transcript that changes the topic may
still require an on-demand refresh before a reply can start. No stalling line
is generated to cover that delay.

The same loaded model serializes inference: these are possible scheduling
windows, not simultaneous inference or token-level MTP. Live priorities,
cancellation, state snapshots and invalidation on player interruption need
separate integration. The experiment performs calls serially and does not
claim measured audio overlap, TTS onset or hidden wall-clock cost.

## Provisional ideas versus durable character facts

Director developments remain provisional until actually spoken. A draft can
change or disappear without changing the character's history. Once a permitted
development is spoken, preserve it as developed character canon and supply it
to subsequent director and character turns. Do not replace a previously named
sibling or career because a new plan proposes a different one.

The experimental wire envelope is JSON with `say`, `help`, and `remember`.
Only `say` is candidate audible dialogue. `help` is internal control and cannot
be combined with a spoken filler line. `remember` cites an exact full sentence
from `say` and a dynamically generated development key. Keys track new prose
proposals; they are not pre-existing fact IDs restricting what may be invented.

The prototype stores only the exact cited sentence after a simulated delivery
receipt reaches its end, not extra unspoken attributes in the director proposal.
It tests zero/partial delivery, scope, revision, expiry, memory cap and duplicate
promotion. A quote match does not prove the sentence expresses only its proposed
development; missing/incorrect model annotations also remain evaluation risks.
All generated spoken development must be captured before a real persistence
feature can be called reliable. The raw report retains omissions for review.

The current offline ledger is private, bounded to six entries and held in
memory, not a disk SaveGame or edited character data asset. It preserves old
keys instead of silently evicting/overwriting them. Recent-activity statements
retain their spoken game time so an old event need not become a current state.
Live persistence would use the game's SaveGame and renderer-delivery lifecycle.

The existing [DynamicLore](DynamicLore.md) character proposal path is NOT silently
widened: it still permits only private preferences, habits and opinions.
Family/backstory/recent-activity canon is a separate director-owned prototype.
No JSON/help envelope is connected to the live speech path, so these test
control messages cannot accidentally be sent to TTS by a new runtime hook.

## Reproduce

- Contract test: `LocalMultimodalLLM.CreativeDirector.Contracts`.
- Native test: `LocalMultimodalLLM.Native.CreativeDirector`, opt in using
  `-LocalLLMRunCreativeDirector -LocalLLMLiveModel=<model-id>`.
- Local serial runner: `Saved/Tools/RunCreativeDirectorExperiment.ps1 -Structured`.
- Complete final output: `Saved/Benchmarks/CreativeDirector-<model-id>-structured.json`.

The native probe runs a continuous 12-turn farmer conversation, with one game
hour since the last visit, later family/backstory recall, natural topic changes,
and a few hard-state questions. It refreshes after prepared spoken lines without
access to the next player turn. Gemma and Qwen use existing Q8/16K native
artifacts, seed 42, reasoning off and a 512-token structured-output cap.
The structured variant uses grammar-constrained greedy decoding, rather than
sampling from that configured seed. Grammar controls keys, field types and
bounded lengths only: story prose is free-form, not a menu or fact-ID selector.
The development-only native probe does not commit generated control text to
backend history and invalidates temporary generated KV rather than reusing
untracked output as a verified prefix. Its latency is not an optimized live
cache/scheduling measurement. Per-character transcript and canon are passed
explicitly as experimental data, not written into runtime SaveGame/assets.
All parsed spoken lines get simulated full delivery; separate contract tests
cover interrupted/unplayed promotion. The transcript is maintained explicitly
as test input, not claimed to be the live router's committed history.

Review creative usefulness, continuity, help-tag use, hard-state contradictions,
missing canon capture, malformed envelopes and every serialized timing. An
automation pass proves the probe executed, not that model behavior was correct.

See [the results and remaining failures](CreativeDirectorResults-2026-10-16.md).
