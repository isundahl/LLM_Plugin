# Tested LLM compatibility

**Last checked: November 27, 2026.** This is a record of exact checkpoints
tried with Local Multimodal LLM, not a guarantee for every GGUF with the
same model name. **Gemma 4 E2B IT QAT remains the supported Starter
default.** Development results below do not change the published packages.

## Checks and support levels

- **Starter:** the exact default checkpoint ships in the Starter packages.
- **Native, experimental:** loaded and exercised in the stated development
  build of the Unreal plug-in. This is not a packaged-game, performance or
  dialogue-quality certification.
- **External only:** ran in a separate inference runtime. It is not a working
  drop-in for `Load Model By Id` in the current plug-in.
- **Not selected:** tested, but not recommended for the dialogue workflow.

| Exact checkpoint | Compatibility | Dialogue recommendation |
| --- | --- | --- |
| Gemma 4 E2B IT QAT `UD-Q4_K_XL` | **Starter.** Win64; CPU/Vulkan and optional CUDA. | Current default. Known integration baseline, not a guarantee of reliable autonomous group dialogue. |
| NVIDIA Nemotron 3.5 Bolt E4B `UD-IQ3_XXS` | **Native, experimental.** UE 5.8 development; CUDA, 43/43 layers offloaded, 16K/Q8 KV. Not bundled or verified on a published build. | Loaded and completed the native replay; did not improve autonomous group progression there. |
| AtomicChat Ternary Bonsai 2.5 27B Uncensored `PTQ1_0` | **External only.** Native GGUF load rejected tensor type 143 before generation. The exact file ran with the [PrismML llama.cpp fork](https://huggingface.co/AtomicChat/Ternary-Bonsai-2.5-27B-Uncensored-GGUF/blob/main/README.md). | Some of the most distinct character voices in the comparison, but inconsistent factual grounding. Not a drop-in Starter replacement. |
| NVIDIA Nemotron Labs Dory 1.0 4B `Q5_K_M` | **External only.** Tested on the [NVIDIA-documented branch](https://huggingface.co/nvidia/NVIDIA-Nemotron-Labs-Dory1.0-4B-GGUF), two internal loops, no emitted reasoning text. | **Not selected.** Repeated and reassigned other characters' lines even after removing a redundant template delimiter. |
| Qwen 3.5 4B `UD-IQ3_XXS` | **Native, experimental** on an earlier development runtime. | Tested in character, scene and lookahead replays. Not a default; do not assume parity with Gemma on floor decisions. |
| Qwen 3.5 9B `uncensored-Q4_K_M`, Qwen 3.8 27B `UD-Q4_K_M` | Tested in development dialogue probes; no current package qualification. | Larger candidates used to compare attribution and prompt formats, not promoted. |
| MiniCPM5 2.6B `Q4_K_M` (file named `MiniCPM5-2B-Q4_K_M.gguf`) | **Native, experimental** on an earlier development runtime. | Text smoke and floor benchmark ran; not selected as a Starter model. Exact architecture and checkpoint matter. |
| Ling Tiny `IQ4_XS` | **Native, experimental** on an earlier development runtime with the Bailing role formatter. | Text smoke and floor benchmark ran; not selected for Starter dialogue. |

## How to read the dialogue results

An editor smoke pass checks that the model loads and can generate. It
does not prove who should speak next, whether NPCs remember who said what,
or whether a conversation reaches a useful decision. The external comparison
used two scenes at two seeds, the same speaker turns and facts, native chat
templates, and thinking disabled. Bonsai had one full pass; Bolt made
grounded progress in one replay but emitted speaker labels; Dory had no
full passes. This tiny sample does not rank general intelligence.

A follow-up used the Win64 UE 5.8 development build and native llama.cpp
revision `171527522610`, CUDA, 16K context, Q8 KV, no reasoning or MTP,
the normal group-reply prompt, native floor decisions, and text-only
presentation receipts. Across the same two scenarios and two seeds, E2B
and Bolt each handled all four named input turns mechanically and each
passed **0/4** full scenes on editorial review. Bolt ended both autonomous
scenes after a single reply. No audio, packaged-game, or animation
qualification is implied. Bonsai did not load, so it gets no native
dialogue score rather than a zero.

For a custom GGUF that your build supports, use
[the custom model setup](../README.md#using-other-models), keep the original
weights and notices, and add a separate, correctly configured manifest.
Check the actual backend, the template's non-reasoning setting, and the
delivered output in your scene. Installing a manifest cannot add support
for an architecture or tensor type the native library does not implement.
Don't replace the bundled DLLs with a third-party executable's DLLs:
the adapter, headers and runtime must match. See [Starter Models](StarterModels.md)
for the published bundle and redistribution guidance.
