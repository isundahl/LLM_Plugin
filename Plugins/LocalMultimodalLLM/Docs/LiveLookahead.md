# Experimental one-reply-ahead group playback

Copyright 2026 Ian Sundahl, Volley Studios. Licensed under Apache 2.0.

Local `juniper/v0.5` work, not the published v0.3 Starter. This connects the
prepared-dialogue primitives to the actual group router, native model worker,
Pocket synthesis, and procedural audio renderer. It is not a whole-scene script.

The newer opt-in [bounded text rehearsal](SceneBuffers.md) extends this to up to
six conditional future turns in one directed group. The default remains one
future reply. PCM/TTS and multiple independent scenes are not buffered yet.

## Smallest scene test

Keep the existing router, registered character components/sheets/voices, and
routed V press/release calls. Enable the advanced router setting **Use Group
Reply Lookahead**. It defaults off while live acceptance is in progress.
Start the existing explicit group with two or three NPCs and a short topic.
No draft/history/speech nodes need to be added to the Blueprint.

With **Use Scene Coordinator** off, the existing fixed speaker order is useful
for isolating handoff mechanics. With it on, the model still chooses NPC /
Player / End, optional reactions, and a Player-silence backup. Lookahead does
not replace that semantic choice with Unreal ranking rules or start a group
merely because characters are nearby.

## What overlaps

After A's complete validated text is available, the router can request the
next plan and prepare one distinct NPC's reply while A's Pocket audio is being
synthesized/played. Work that finishes before A's first PCM is also useful;
there is no requirement to delay it until playback starts. Inference remains
serialized through one loaded model, on the existing below-normal worker.
Foreground commands have queue priority; player cancellation signals preempt
the owned speculative model request. This is not two simultaneous LLM streams.

The next character uses its own private profile/history plus one verified,
ephemeral expected-parent observation. A conditional director request labels
that parent separately from delivered speech. A plan or candidate can never
execute just because it was generated.

For the first milestone, an audible prerecorded reaction is a sequential
boundary: plan it ahead, but generate the response after that clip's delivery.
The current NPC is excluded from next-speaker and silence-backup choices;
`A -> Player -> A` is allowed. Silent reactions can coexist with the next prepared reply.
No speculative PCM/TTS/MetaHuman buffering is implemented. Initial startup,
short lines, slow hardware, and TTS synthesis can still produce a gap.

Gemma now uses the selected presentation-first hybrid for both ordinary and
conditional plans. Reactions stay held for the handoff; confirmed audible cues
are followed by an 80 ms non-blocking audio-release gap. See
[live hybrid details and buffering proposal](LiveHybrid.md).

## Promotion and interruption

There is one future slot, dependent on exact parent request/session/text,
conversation identity, eligibility, and scene/context state. The router holds
the relevant listeners' parent receipts while the child is provisional;
bystanders still observe actually completed segments normally.

Before releasing the child, the native worker verifies the parent's **full
renderer-confirmed presentation** and atomically adds that heard observation
to the actual listener histories. Only that narrowly matching parent is allowed
under the child's pending snapshot. Ordinary arbitrary history mutation remains
rejected. The checkpoint is rebased so cancellation/undo of the child cannot
erase the now-real parent. An unpresented child can then be discarded without
adding an interruption marker or retaining a speculative KV suffix.

On interruption, discard the future slot and publish only independently
confirmed parent segments. Do not estimate words from elapsed audio time.
Stop, context/member changes, invalid scripts, failed generation/confirmation,
and stale callbacks cannot promote the old candidate. Known speaker-label
scripts are rejected structurally; that check is not a general semantic or
grounding guarantee. A failed speculative path falls back to a fresh ordinary
turn rather than playing an unverified draft.

Player gets no animation catalog. A selected Player floor remains reserved;
an optional prepared backup obeys the existing response grace period. V held
silently blocks a handoff; actual utterance submission discards the future.
Releasing V while STT is pending does not grant the NPC a new turn. Failed STT
does not count as the player choosing silence. See [player-floor rules](SceneCoordination.md).

The director also receives automatic public distance/facing cues. Player must
have a real attention viewpoint within shared hearing range to be offered a
turn; looking away alone is not exclusion. Context and current speech remain
the primary semantic evidence, not a code-authored proximity ranking.

## Maintainer real-time probes

`LocalMultimodalLLM.Presentation.NativeLookaheadParent` checks the actual native
overlay, premature/stale/replayed confirmation, interruption, and committed
KV/history boundaries. `-LocalLLMLiveModel=<manifest-id>` selects Gemma or Qwen.

`LocalMultimodalLLM.Live.GroupLookahead` requires `-LocalLLMRunLiveLookahead` and
an enabled audio device: **do not pass `-NoSound`**. Use `-AudioMixer
-AllowCommandletAudio -NullRHI` for a transient game world with real native
Pocket and renderer consumption. Add `-LocalLLMLiveDirected` to exercise the
model coordinator instead of fixed order. These are development-only tests,
excluded from customer staging and Shipping code.

The probes inject sustained sample activity and canonical player text at the
router boundary; they do not open a physical microphone or qualify STT, echo
cancellation, the rendered demo, spatial attenuation, or MetaHuman lip sync.
Reports distinguish a child ready before first PCM from one ready during PCM.
They are integration observations, not a held-out model-quality benchmark or
measurements of what a human heard through a physical speaker.

Still test in the actual demo with V, real STT, movement, context changes,
the optional MetaHuman bridge, and both model selections before release.

See the [Gemma/Qwen integration results](LiveLookaheadResults-2026-10-15.md)
for observed overlap, cancellation checks, and remaining quality limitations.
