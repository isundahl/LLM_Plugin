# November 5 live-demo follow-up (v0.5 development)

The captured run accepted three player contributions, but selected End after
the final two. Both NPCs remained eligible. Its last accepted transcript was
`Anything on the smart plan, Taro?` — imperfect transcription still left an
addressed question. The log alone cannot diagnose the STT acoustics.

## Replay and bounded safeguard

`LocalMultimodalLLM.Native.SceneDemoRegression` now optionally accepts
`-LocalLLMSceneReplayLog="<captured log path>"`. It rebuilds the heard-segment
transcript and replays each accepted player input in both roster orders. The
three original contributions selected Reply in all six cases even **before**
the new safeguard. The final question selected Taro. This does not reproduce or
prove the cause of the live failure: the transcript does not contain the exact
complete request (including world context and spatial state).

The runtime now independently confirms a proposed Player Close, with reversed
option labels and without feeding back the provisional answer. Ordinary Reply
choices incur no additional decision call. Unreal still does not classify
speech by keywords or force an NPC semantic choice. This is a precaution, not
a guarantee that the live failure is fixed.

Normal logs identify `harness=gemma-player-intent-v1`, Reply/Close and the chosen
responder. For a further missed reply, temporarily enable:

```text
Log LogLocalMultimodalLLM Verbose
```

A Player Close also logs its encoded public scene snapshot at Verbose. This
contains dialogue and public world/participant data, not private character
sheets. Review before sharing. Restore `Display` after testing. A Close with
no corresponding player-intent diagnostic needs investigation of the selected
model architecture/harness or the running binary, rather than another prompt
rewrite.

## Topic and profile comparison

`-LocalLLMTestAuthoredTopics` adds four-turn, alternating-speaker comparisons
using the actual Ada and Taro character-sheet assets. These are offline text
trials with simulated delivery receipts, not a live lookahead/audio test.

The loaded Taro profile reports CharacterId `Taro`, Role `Tourist`, and the
backstory about visiting from 2026 and seeking his lost time-traveling gun.
Neither the asset nor that biography was changed. The demo Blueprint still
contains `Discuss how to organize today's work at the station.` That premise
elicits mail-sorting dialogue despite the tourist profile.

A lost-device search topic exposed invented sightings, locations and memories.
Changing the topic alone does not fix grounding. The focused alternative tested
for the demo's **Start Group Conversation > Topic** was:

> Ada asks Taro, a visitor from 2026, to explain one everyday technology from his home year. They compare that technology with how the station communicates.

Taro discussed smartphones, but Ada incorrectly offered to explain them to him
and later treated him as the questioner. This is a role/knowledge-ownership
failure, not evidence that a new topic has solved character consistency. Do not
treat this sample as a qualified replacement for the demo topic.

The tests do not rewrite the Blueprint, character sheets or map. Repetition,
identity drift and unsupported detail remain semantic quality risks, not
properties proven by passing mechanical automation.

Reports: `Saved/Benchmarks/SceneDemoRegression.json`; native replay and topic
logs under `Saved/Logs/nov5-*.log`. The suite includes 38 floor/identity cases
when the captured three-input log is supplied, plus separately recorded prose
samples. Existing scene/group mechanical tests and Editor/Shipping builds
were also run. These results are not microphone-quality or latency benchmarks.

## November 11 grounding follow-up

Generated dialogue with authoritative grounding now distinguishes tool-free
speech from tool-enabled replies. A prepared reply can discuss plans or
established ongoing actions, but should decline a new unsupported action
without inventing an excuse. A tool-enabled reply should request a matching
listed action and speak from the actual result. This is prompt guidance;
Unreal still validates and executes tools, and speech alone changes no state.

The recent evidence packet retains short authored backstories. The topic
frames the discussion rather than assigning a new occupation. NPC handoffs
ask speakers to preserve the plan's order, responsibilities and conditions
when agreeing, and to label changes as new proposals.

The native demo regression records unsupported-action replies and a replay
of Ada's parcel-order proposal in its JSON report. Prose samples still need
manual assessment; the replay does not prove general semantic reliability.

Verbose core logging now prints `STT active hotwords` for the list submitted
to the recognizer. Review the list for private game terms before sharing.
No bias score or transcript substitution changed. The existing synthetic
speech qualification checks that bias can help a lore phrase without
injecting names into its ordinary-word and silence controls. It cannot
reproduce the user's microphone misrecognition of Taro as Carl.
