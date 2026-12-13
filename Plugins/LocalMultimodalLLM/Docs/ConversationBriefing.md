# Pre-conversation briefing experiment (v0.5 development)

Copyright 2026 Ian Sundahl, VolleyWorks Studios. Licensed under Apache 2.0.

**Historical experiment, superseded:** the intended design is now the
[free-form creative director](CreativeDirector.md), not fact-ID selection.
The stalling/re-brief branch below is retained only as an old measurement;
it is not part of the current plan or enabled in live dialogue.

This is a maintainer-only offline experiment, not a new default, Blueprint
requirement, live approach trigger or released conversation-director feature.
It uses the already loaded primary model, not another model or token-level MTP.

## Candidate design

Before the player speaks, a director sees a fallible approach hint and the
facts already visible to the intended NPC. It selects up to six existing fact
IDs and three authored conversational-angle IDs. Code rejects malformed output,
unknown/duplicate IDs, excess entries, extra fields, free-form scripts and
invented summaries. The character receives the original game-owned fact text,
not a generated rewrite. A world-revision or character-scope mismatch discards
the whole brief. Developers must increment the revision when relevant state
changes; this prototype does not discover unreported changes automatically.

The brief is an incomplete, optional attention aid. It cannot create a player
intention, establish an action result, share another character's private facts,
or enter conversation history as spoken dialogue. The full authoritative
context remains available; a prediction must not box the character into the
wrong topic. Facts in this small fixture catalog are known to Ada, including
explicit statements of what she does not know.

Three offline paths are compared:

1. Normal grounded response, with no brief.
2. Response with the pre-conversation brief.
3. Optional strict/re-brief candidate: a one-slot model decision chooses
   Answer or Rebrief after the actual player question. On Rebrief it generates
   a short meaningful bridging candidate, rebuilds the brief using the actual
   question, and prepares a final response. An invalid brief falls back to
   ordinary grounded dialogue, not repeated retries or indefinite stalling.

"Strict" names the experimental routing policy, **not guaranteed truthful
free-form speech**. The parser constrains director IDs, not the semantics of
the final answer. The model's decision can miss a topic change or unnecessarily
re-brief a question that was already answerable. Those are measured failures,
not decisions silently corrected by a fixture's expected answer.

## Player-floor and latency boundary

No bridging draft is played in this test. If a live bridge asks the player a
question, the system must yield the floor and invalidate/revise the pending
continuation when their answer arrives. It must not immediately speak a canned
answer over that invitation. A pre-generated bridge cannot know a completely
unanticipated concern; generating one after transcription has its own latency.

The loaded model serializes requests. We measure initial briefing, priming,
topic decision, bridging generation, re-briefing and final generation separately.
The sum after transcription is reported without pretending computation was
hidden by simultaneous audio, approach time, microphone activity or TTS. Live
scheduling, priority/cancellation and actual perceived latency remain separate
experiments. No extra NPC audio, claim verifier or runtime API is enabled here.

## Reproduce and interpret

`LocalMultimodalLLM.Brief.Contracts` checks deterministic parsing, scope,
revision and provenance rules. Opt in to
`LocalMultimodalLLM.Native.ConversationBrief` with
`-LocalLLMRunBriefExperiment -LocalLLMLiveModel=<model-id>`.
The small local runner is `Saved/Tools/RunConversationBriefExperiment.ps1`.

Both installed Gemma and Qwen are compared at Q8/16K, seed 42, reasoning off,
192-token generation cap and the same two-sentence character target. Sixteen
questions were frozen before running: eight development and eight validation.
They are independent questions, not a claimed continuous 16-turn scene. Mode
order alternates per question. Initial briefing sees no actual player question
or scoring rubric; a refresh may see the question but never its rubric.

`Saved/Benchmarks/ConversationBrief-<model>.json` retains every raw director
output, rejection, route, unplayed bridge, response and timing. A mechanical
automation pass proves execution and history isolation, **not grounding quality**.
Review all replies for factual errors, wrong-topic fixation, unnecessary
refusals, meaningful versus generic questions, commitments and repeated stalls.
Do not tune on the validation set and then present it as untouched evidence.

The earlier [grounding packet experiment](Q8ContextResults-2026-10-16.md) was
not reliably better. This briefing proposal must earn promotion independently.

See [the measured results](ConversationBriefResults-2026-10-16.md): the first
comparison and a development-only focused revision did not earn promotion.
`-LocalLLMBriefFocused -LocalLLMBriefDevelopmentOnly` reproduces the focused
development run and writes a separate report; it is not a fresh validation set.
