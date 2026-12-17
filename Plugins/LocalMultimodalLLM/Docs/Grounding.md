# Grounding and action continuity (v0.5 development)

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

The runtime keeps the character's voice creative without treating generated
dialogue as an authoritative game-state update. This is enabled through the
existing generated-context / `bUseAuthoritativeWorldGrounding` defaults; there
is no extra setup switch or per-reply verification-model call. Disabling
generated context or supplying conflicting custom instructions remains a
developer override, not a supported grounding guarantee.

Before spoken generation, a bounded reminder repeats up to 2048 characters of
whole, verbatim current facts/role fields near the request. Oversized fields
are omitted whole, never cut mid-negation; full canonical context remains in
the system prompt. It performs no semantic fact selection or generated summary.
This uses extra prompt tokens/prefill work, not an extra inference call. The
separate scene director uses its existing public context, not private character
reminders. Group requests also explicitly distinguish dialogue turn counts from
elapsed world time: another line does not advance or complete a physical task.

## Evidence boundaries

- Authored character/world facts, scoped validated lore, explicit observations
  and game tool results describe reality within their supplied scope.
- Heard speech records **who said what**. Its claims, guesses and promises do
  not automatically become canon, even if the speaker is the same character.
- An intention, request, suggestion or new conversation turn does not execute
  an action. Failed tool attempts are not completions. Missing status is
  unknown, not proof of failure or success.
- Prepared parent dialogue is conditional future speech, not already heard.
  Only actual delivery permits its promotion into listener memory; delivery
  still does not certify the truth of an action claim.
- Compaction is instructed to preserve attribution and pending/failed/confirmed
  distinctions rather than silently turning plans into results.

Opinions, immediate feelings, general knowledge, metaphors and clearly
hypothetical ideas are still allowed. Knowing how a bridge works does not
establish that this character inspected it, owns it or repaired it.

## What gameplay supplies

Keep using `Set Shared World Context` for public game-confirmed facts and
increment `Revision` after updates. Character-specific/private facts belong in
that character's sheet or correctly scoped dynamic lore, not the director's
public context. Replace outdated state rather than leaving contradictory
current-state facts in the same context.

For example, public facts can say “Bridge inspection pending; no result yet.”
After a real action, update them to “Taro inspected the bridge at noon; west
rail broken; crossing remains prohibited.” A promise from Taro is not that
update. Return tool results with the accurate `bSuccess` and explicit outcome;
success only confirms the reported outcome, not invented downstream effects.
The tool-repeat retry instruction now refers to a returned **attempt**, not an
automatically completed action.

Never let generated wording alone open a gate, grant an item or mutate a quest.
Continue validating allow-listed tool calls in Unreal. Grounding prompts can
reduce mistakes; they cannot enforce semantic truth like game code can.

## Maintainer validation

`LocalMultimodalLLM.Native.GroundingBenchmark` is opt-in with
`-LocalLLMRunGroundingBenchmark`. Select a registered model with
`-LocalLLMLiveModel=<id>` and a report label with
`-LocalLLMGroundingProfile=baseline|candidate`. The label changes only the
report filename, not inference behavior. Use the old/new compiled runtime to
capture a real before/after comparison.

Sixteen fixtures (eight development, eight frozen held-out) use the actual
native session, world context, shared heard receipts and prepared-dialogue
path. They include intentions, rumors, role/ownership attribution, missing
biography, confirmed/failed actions, current-state conflicts, partial heard
text, unknown status, group continuations and creativity controls. Fixed seed
42, reasoning disabled, 96-token limit; same fixtures/settings for both models.
Reports go to `Saved/Benchmarks/Grounding-<model>-<profile>.json`.

Test success means every fixture produced a draft and the report saved, **not**
that every answer was factually correct. Apply the stored semantic rubrics to
the full replies. There is deliberately no keyword-match “accuracy” score.
Action-result fixtures supply authored world facts; they are not end-to-end
tool-execution tests. Partial-speech fixtures supply only the delivered text;
they do not test physical microphone capture or acoustic word alignment.
Separate provenance, native parent-promotion, delivered-prefix cache, group,
player-floor and interruption tests protect those mechanics.

No prompt can guarantee zero invented details. A live showcase acceptance pass
and broader multi-turn/adversarial evaluations remain necessary before release.
See [the measured before/after results](GroundingResults-2026-10-16.md), including
remaining failures and regressions; mechanically passing tests are not a claim
that every spoken answer is grounded.
