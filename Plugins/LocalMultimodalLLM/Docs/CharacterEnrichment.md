# v0.5 character enrichment and automatic lore vocabulary

Copyright 2026 Ian Sundahl, Volley Studios. Licensed under Apache 2.0.

Development-branch integration, not a published Starter update.

## Defaults and setup

- **Automatic Lore Speech Biasing** is on in Project Settings > Local Multimodal
  LLM > Audio. One switch collects a conservative vocabulary and applies native
  Parakeet hints. Register sheets normally; no new Blueprint scan is needed.
- **Conservative Memory Retention** is on by default under Conversation. It
  retains a bounded private set of semantically admitted, actually delivered
  personal quotes. It does not generate suggestions, invent facts, modify the
  character-sheet asset or write SaveGame data. Restart Play after changing it.
- **Background Character Enrichment** remains experimental and off by default.
  This separately enables the creative director's conversational suggestions.
  Enable it under Conversation (advanced) and restart Play. Both paths use the
  existing loaded model and target-verified Gemma assistant when available;
  thinking remains disabled. Turning retention off does not enable creativity.
  Suggestions are nondeterministic and can be ignored or mistaken. Use them
  for in-character color, not for required story beats or gameplay actions.
  Script anything that must happen in Unreal; the game remains authoritative
  about which actions are possible and what actually happened.
- The old separate experimental **Use Vocabulary Hints** checkbox is hidden.
  The project switch overrides its stale serialized value. Turning the switch
  off disables collection and native biasing together; authored transcript
  normalization remains independently available for custom integrations.

## Decisions and grounding

The Gemma presentation-first coordinator rechecks a proposed Player/End choice
with a small, model-owned floor question when an NPC reply is eligible. If the
model changes that result to NPC reply, it chooses the eligible NPC again.
Unreal masks availability; it does not decide dialogue meaning with keywords.
This adds latency to Player/End paths and does not guarantee correct decisions.

Spoken generation now receives the bounded evidence packet from the grounding
experiments: exact game facts, attributed heard claims and returned tool outcomes,
preserving identity, negation and promise-versus-result. Full authored context
still applies. This reduces confusion; it cannot prove generated prose is true.

## Default private continuity and optional background director

No maintenance call delays the initial greeting. After a final presentation receipt,
coalesced maintenance inspects that character's authored context, recent delivered
history and private continuity. Dialogue, STT and lookahead commands preempt it
cooperatively; a native decode/evaluation cannot stop in the middle of one call.

At most two complete delivered quotes per attempt pass through a conservative
semantic yes/no gate and category check. Admission keeps the **exact quote and
turn/world provenance**, not a generated paraphrase. Only harmless personal
family/backstory/habit/recent-activity continuity is eligible. Mixed quotes with
unsupported consequential claims are rejected whole. Unspoken tails, other
people's facts, intentions, quests, inventory, authority, skills and action results
cannot be promoted through this path.

Only with **Background Character Enrichment** enabled, the director proposes question-topic conversational points, harmless personal depth and an
acknowledgement/correction of earlier errors. A compact brief must parse and pass
a separate semantic safety check. Proposals are not memories or world events;
only actual later delivery makes a personal detail eligible for admission.
Authored facts always win. An enabled explicit `ProposeDevelopedFact` tool policy
takes precedence over automatic personal-continuity admission.

Limits: eight pending receipt excerpts, six personal quotes, four short brief
fields; four-second cooperative budget and five-second retry backoff. Refresh
after the first delivered turn, every third delivered turn, or a world change.
Remaining evidence is processed in later jobs. A full ledger does not evict an
established detail to invent a replacement. Reset/undo/profile replacement clears
continuity; world updates invalidate briefs. Nothing is written to sheets,
authoritative DynamicLore or SaveGame. Semantic admission remains fallible even
in conservative mode; disable retention when a project needs wholly authored
continuity. Creative suggestions remain opt-in.

The group's starting topic is still explicitly supplied to **Start Group
Conversation**. Creative briefs are per-character conversational possibilities;
they are not an automatic group-topic picker or a whole-scene scheduling mode.
This revision adds no extra negative-rule text to the normal dialogue prompt.
Only admitted exact quotes enter its existing bounded private-memory section.

Maintenance currently waits for its character's pending presentation and any
native scene rehearsal buffer to finish. It cannot mutate an already prepared
branch or run simultaneously on the same llama context. Refresh during a long
buffered conversation is deferred. This is not a whole-scene orchestrator.

## Automatic vocabulary scope

The subsystem scans **registered plug-in data**, not every Unreal asset: public
participant names, the target's own character fields, world fields/facts and that
session's visible scoped runtime lore. Work is amortized once per session across
startup ticks and invalidated on sheet/lore updates. Speech requests freeze their
own vocabulary snapshot. Private lore is not promoted into a global lexicon.

Literal registered names and proper-name spans are collected lexically, not
through an LLM. Long lowercase words and isolated sentence-initial words are
not automatically treated as lore. This deliberately favors missed hints over
biasing ordinary language; explicitly author important lowercase jargon.
Per session: 65,536-character whole-field scan budget, 64 retained candidates.
Native hints include at most 32 automatic terms, with authored entries first;
the total limit is 128 terms/aliases and 4,096 characters. Explicit vocabulary is the override for
important terms in large projects. `Get Speech Vocabulary For Session` exposes
the combined list. All authored activation tags must be active.
`Clear Speech Vocabulary` clears authored entries; turn off Automatic Lore
Speech Biasing to exclude generated candidates as well.

Automatic entries never enable body correction or invent pronunciation/ASR
variants. They cannot silently rewrite ordinary words into names or change the
frozen recipient. Biasing is not retraining Parakeet.

## Native hotwords

[sherpa-onnx hotword documentation](https://k2-fsa.github.io/sherpa/onnx/hotwords/index.html)
requires a transducer, modified beam search and matching BPE vocabulary. With
Automatic Lore Speech Biasing enabled, sanitized terms go to the pinned per-stream
C API. Missing `bpe.vocab` warns and falls back to ordinary greedy transcription,
rather than preventing speech input. Full Debug logs report
candidate/submitted counts; unsupported providers explicitly report no support.
Changing decoder, padding or hint settings now reloads the recognizer.

The local `bpe.vocab` is NVIDIA's `tokenizer.vocab`, renamed without byte changes,
from [Parakeet v3 revision 8c598315](https://huggingface.co/nvidia/parakeet-tdt-0.6b-v3/tree/8c598315b7fcac4cb543490489a111c2e040d7ea).
All 8,192 piece IDs were checked against this export's `tokens.txt`.
SHA-256: `41130ff456706304a1adec782ccc9e003c4d417e8e324353d281be958cac4e17`.
Preserve NVIDIA's CC BY 4.0 notice. No ONNX weights were downloaded or changed.

An [open upstream beam-search fix](https://github.com/k2-fsa/sherpa-onnx/pull/3657)
describes empty/hallucinated NeMo TDT output. A successful load or a few fixture
transcripts does not qualify hotword mode. Compare rare names, ordinary-word
false bias, silence, noisy/multilingual audio and latency before shipping it.
This development branch now opts into native hints by default when the tokenizer
is installed. The pinned v1.13.2 decoder already contains the blank-frame advance
guard mentioned in that report; other scoring differences remain. An open PR is
not proof that all its claims apply to our binary. The release still needs real
microphone/noise/rare-name evaluation; synthetic smoke tests are not a WER claim.

## Validation

On November 5, 2026, all 19 enrichment, group-conversation and scene automation
tests passed with the effective defaults: retention on, creative enrichment off.
The native worker automatically admitted the exact delivered sentence
`I enjoy humming quietly.` without a manual enrichment call and reported one
private quote, no creative brief and no pending receipts. The native maintenance
test also checked unheard-draft exclusion, cancellation atomicity, unchanged
spoken history, and undo/reset. These tests use simulated presentation receipts;
they do not establish semantic admission accuracy for arbitrary dialogue or
cross-session persistence. Test log: `Saved/Logs/retention-defaults.log`.

Tests: `LocalMultimodalLLM.Enrichment`, existing vocabulary, scene, interruption
and guard suites. Native maintenance opts in with `-LocalLLMRunEnrichment`;
Parakeet tests use `-LocalLLMTestVocabularyHints` for the experimental path.
Maintainer runner: `Saved/Tools/RunEnrichmentChecks.ps1`, modes `focused`, `native`,
`beam`, `quality`, `live`. Reports/logs stay under Saved; canonical weights are
reused. Simulated receipts do not replace physical microphone/TTS acceptance.

See [the qualification results and known gaps](EnrichmentResults-2026-10-17.md)
before treating these experimental integrations as release-ready.
See also [the subsequent speech-default and duration fixes](SpeechReliability-2026-10-18.md).
