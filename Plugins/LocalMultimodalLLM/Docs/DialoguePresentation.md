# v0.5 development: dialogue presentation and memory

Copyright 2026 Ian Sundahl, Volley Studios. Licensed under Apache 2.0.

This advanced path is under development on `juniper/v0.5`. The v0.3 starter
workflow still uses streamed generation and automatic character speech.
The router now coordinates push-to-talk interruption. Automatic segment-level
renderer receipts are available through the opt-in path below; neither this
branch nor its experimental workflow has been published as a release.

The first [group conversation scheduler](GroupConversations.md) uses this
presentation path automatically for its bounded tool-free NPC turns. It does
not yet implement advance preparation of multiple future turns.

## Router setup and interruption

Keep the existing two input calls: `Begin Routed Push To Talk` on Pressed and
`End Routed Push To Talk` on Released. `Interrupt On Push To Talk` defaults to
true, with **Use Soft Interruption** enabled by default. Pressed opens capture
but does not stop the reply. Sustained microphone activity above the soft gate
stops the previously focused character's inference, synthesis queue, procedural
playback, and companion MetaHuman facial PCM. The selected recipient stays frozen for transcription.
`Interrupt Current Dialogue` exposes the same operation for a game/UI action.
Silent presses/releases leave the reply alone. Disable the advanced **Use Soft
Interruption** option for the immediate "take the floor" button behavior, or
disable **Interrupt On Push To Talk** to disable both interruption modes.

**Interruption Sensitivity** is the one normal tuning slider: 0 requires
stronger/longer activity; 1 accepts quieter/shorter sustained activity. The
default is 0.5. The gate combines RMS level, a bounded adaptive noise floor,
and sustained activity; isolated clicks and silence do not trigger it. At
neutral motivation it typically needs about 200–300 ms of clear activity at
the default sensitivity. It is an energy-based speech-activity heuristic,
not recognition of words or semantic intent. Transcription sensitivity is
independent. A valid final transcript can still replace an unfinished reply
on submission when a short utterance did not cross the live gate.

NPCs expose a runtime-only **Thought Completion Motivation** value, default
0.5, for game logic to update from urgency/quest/conversation state. A higher
value raises the level and duration requirement, but cannot prevent sustained
clear speech from interrupting. It is not inferred by the LLM, has no required
Blueprint node or character-sheet setting, and does not reset automatically
between replies; the game owns it. The prepared-history rules below are
unchanged whichever interruption mode is used.

The router requests hardware echo cancellation when the selected capture
device advertises support. A software guard also compares microphone PCM to
recent **renderer-consumed** NPC audio across registered participants, at
different sample rates and plausible device delays. Matched playback is
excluded from both interruption evidence and manual transcription (replaced
with silence to preserve timing). This is a bounded correlation guard, **not
full acoustic echo cancellation**: reverberation, nonlinear speakers, mixing,
large device delays, and simultaneous player/NPC speech need live qualification.
Use headphones for the most reliable behavior. Raw microphone input remains
available only while routed PTT is held; there is no always-on barge-in yet.

For conservative interrupted history, enable the router's advanced
`Use Presentation Aware Dialogue` option. It requires tool-free dialogue and
automatic speech enabled on the router and character. It generates one whole
reply first, then plays independently mapped speech segments sequentially.
This adds initial generation latency and can introduce gaps between segments;
it is not the future multi-character lookahead scheduler.

Only a completely renderer-consumed segment advances history. Cutting a
segment midway omits that entire segment and the unspoken suffix, preserving
earlier completed segments, the checked player input, and an interruption
marker. Cancellation before audio preserves the player input and marker only.
An entirely unpresented **scene-direction** draft is different: cancellation
uses `Discarded`, restores its pre-draft checkpoint, and adds no dialogue or
interruption marker. This cannot erase a real player input or a reply whose
presentation has begun. The directed group's optional delayed Player-silence
backup uses this lifecycle while it is held privately.
This is deliberately conservative, not word-level alignment. Renderer
consumption is not proof of speaker-device audibility: device buffering,
muting, spatial attenuation, and listener range still need game-specific policy.

The normal streamed/tool-enabled workflow remains the default. PTT stops its
audio and inference, but a response already committed by that legacy path is
not retroactively shortened. Do not advertise accurate interrupted memory for
that path. Prepared dialogue rejects tool/developed-fact generation rather
than speculatively executing game actions.

Interruption does not undo a tool action already dispatched to Unreal, or
revoke its application-specific asynchronous completion. Keep that gameplay
pipeline authoritative; use the tool-free prepared path for this milestone's
presentation/history guarantees.

Always-on/VAD listening still exists separately. It does not trigger this
router interruption automatically. The soft detector is scoped to manual
routed PTT; always-on barge-in remains a future live/device-qualified feature.

## Prepare a reply without remembering it as spoken

Call `Prepare Dialogue For Session` on the Local LLM subsystem with a ready
session and canonical player text. It generates one tool-free response and
emits `On Dialogue Presentation Changed` with status `Ready`. The state carries
the original `GenerationRequestId`, character/session/dialogue IDs, player text,
generated text, presented prefix, and committed-message count.

Prepared output does not emit `TextDelta` or start automatic character TTS.
It does not add the new player/assistant exchange to history, compaction input,
or relationship evidence. Ordinary compaction of older committed history may
still occur while fitting the prompt. The draft's KV state is invalidated.

The first milestone permits only one pending draft per session. Other
characters remain available. Finish or interrupt the draft before submitting
another turn, compacting that session, or evaluating its relationship. A scene
with registered tools or enabled model-developed fact proposals must use the
ordinary dialogue path; prepared tool execution is deliberately unsupported.

## Report actual presentation

Call `Report Dialogue Presentation` with the session, original generation
request ID, a cumulative `FString::Len()` character count, and one status:

- `Presenting`: update the acknowledged prefix; keep the exchange provisional.
- `Completed`: confirm the entire reply and commit the exchange.
- `Interrupted`: commit the player message, only the acknowledged prefix, and
  an explicit interruption marker. Zero delivered characters is valid.

Character counts are UTF-16/TCHAR indices, not words, bytes, tokens, or seconds.
The count must never shrink or extend past the generated text, and it cannot
split a Unicode surrogate pair. A final receipt ends the pending draft. Later
receipts for that request are rejected and cannot restore unspoken content.

For example, given `A garden. The password is HIDDEN_NONCE.`, a final interrupted
receipt of 9 characters stores `A garden.` plus the interruption marker. The
password remains only in the diagnostic generated-text field, not in normal
history or relationship evidence. Generated text in the event must never be
used as a listener's observation or a persistent game-memory record.

For a text UI, confirm the prefix actually shown. For speech, report only text
whose independently mapped PCM was consumed by playback. TTS completion or
queued audio does not prove audibility. Do not infer words from elapsed-time
ratios. The opt-in router uses a consumed-PCM cursor and segment mapping.
Custom delayed playback should use `Play Audio Chunk For Request` with the
original TTS request ID; the optional MetaHuman companion does this already.
The legacy unscoped `Play Audio Chunk` node cannot provide automatic receipts.

Finalization emits `DialoguePresentationUpdated`, followed by `TurnCompleted`
for the original generation request. `Get Dialogue Presentation State` returns
the latest cached state after event delivery. History and relationship
evidence receive the same delivered text; the discarded suffix cannot remain
eligible for model-context reuse. The v0.5 native path retains a token-verified
committed prefix and trims inactive snapshots before inference, rather than
clearing every cache on every delivered turn. This is not secure byte erasure
of diagnostic buffers. See [delivered-turn caching](SharedContextCaching.md).

## Lifecycle behavior

Reset/undo invalidates the pending draft; late receipts fail. Undo of an
uncommitted draft restores its pre-generation checkpoint rather than erasing
the preceding committed exchange. Changing the character/world/tool context,
or unloading/reloading the model, finalizes a pending draft as interrupted at
its last acknowledged prefix. Destroying a session removes its state.

`Cancel` can finalize an already prepared reply at its acknowledged prefix.
Active prepared-inference cancellation preserves checked player input with an
interruption marker and no generated output. Worker cancellation is scoped to
the target request, so new submissions cannot clear the active cancellation
signal or cancel another character's request. Scheduling is still FIFO; no
background priority scheduler is implemented. A presentation receipt alone
does not stop audio or facial animation; use the router interrupt operation.

## Validation

`LocalMultimodalLLM.Presentation` covers receipt integrity, worker/session
isolation, and native Gemma deferred-history behavior. The native case requires
the compatible Starter Gemma model. Full editor and game build checks remain
required before v0.5 is released.

`LocalMultimodalLLM.Interruption` checks request isolation, renderer-consumed
PCM (excluding underrun silence), partial-segment boundaries, focus retention,
and delayed companion chunks after cancellation, soft activity/duration,
bounded motivation, echo rejection across sample rates, and silent/repeated
PTT capture. Live PIE and packaged tests
must additionally exercise PTT before audio, mid-segment, between segments,
after synthesis, repeated interruptions, silent capture, TTS failure, and the
MetaHuman bridge on real audio devices. No exact-word cutoff claim is made.
For soft interruption specifically, hold V without speaking, tap V, speak
over an NPC, alternate recipients, and use both headphones and speakers.
Check that holding silently neither stops the NPC nor transcribes its voice.
