# Third-party notices

Local Multimodal LLM is copyright 2026 Ian Sundahl, VolleyWorks Studios, and is
licensed under Apache License 2.0. This inventory covers separately licensed
components and does not replace the plug-in's `LICENSE` and `NOTICE` files.

Local Multimodal LLM interoperates with third-party software and externally
provided model assets. This file is an inventory, not legal advice.

## Bundled native components

### llama.cpp / ggml / libmtmd

- Pinned source commit: `51ce9c11a6f2dfa895696c0048c4333e8953b728`
- Reported ggml version: `0.26.0`
- License copy: `Source/ThirdParty/LlamaCpp/LICENSE`
- Runtime: `Source/ThirdParty/LlamaCpp/Bin/Win64`

The development runtime includes CPU, Vulkan, and CUDA backend modules. CUDA
runtime redistribution must comply with the applicable NVIDIA terms.

### sherpa-onnx

- Pinned release: `1.13.2`
- License copy: `Source/ThirdParty/SherpaOnnx/LICENSE`
- ONNX Runtime notice/license files are retained beside the imported SDK
- Runtime: `Source/ThirdParty/SherpaOnnx/Bin/Win64`

## Development/demo assets not bundled

The source repository excludes large model weights. The assembled Fab Starter
plug-in does include the approved Gemma, Parakeet, Pocket, and four Voice-Zero
starter assets with their licenses under `ModelLicenses`. EARS recordings,
Python environments, Chatterbox, NeuTTS, MetaHumans, maps, animation packs, and
other demo assets are not included and retain independent terms.

### Pocket TTS model assets

- Pocket TTS source: MIT
- Upstream Pocket weights: Creative Commons Attribution 4.0
- Tested sherpa-onnx ONNX bundle: Creative Commons Attribution 4.0
- The gated model's acceptable-use and voice-cloning consent requirements also
  apply.
- Do not redistribute the downloaded bundle's example `test_wavs`; use a
  separately licensed and consented voice reference.

### Bundled Pocket reference voices

`Content/LocalMultimodalLLM/Voices/pocket-caro-davy.wav`,
`Content/LocalMultimodalLLM/Voices/pocket-bill-boerst.wav`,
`Content/LocalMultimodalLLM/Voices/pocket-peter-yearsley.wav`, and
`Content/LocalMultimodalLLM/Voices/pocket-stuart-bell.wav` come from the Voice-Zero selection in
Kyutai's `tts-voices` repository. Kyutai declares the Voice-Zero recordings
CC0. Attribution is not required, but this notice preserves provenance:

- https://huggingface.co/kyutai/tts-voices
- https://huggingface.co/kyutai/tts-voices/tree/323332d33f997de8394f24a193e1a76df720e01a/voice-zero

EARS and Expresso recordings are CC BY-NC 4.0 and are not bundled.

### Parakeet TDT 0.6B v3 model assets

- Model author: NVIDIA Corporation
- Base model: `nvidia/parakeet-tdt-0.6b-v3`
- Tested sherpa-onnx bundle: `sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8`
- License: Creative Commons Attribution 4.0
- The bundled CPU INT8 export is redistributed without modification.
- Upstream test recordings are used only for development validation and are
  not included in release archives.

### NeuTTS model assets

NeuTTS code and weights use the NeuTTS Open License v1.0. It permits
redistribution and limited commercial use, but commercial rights under that
license stop when the using legal entity reaches USD $5 million in annual
revenue. Such users require a separate license from Neuphonic. Include the
license and NOTICE material, retain applicable attribution, and identify
modified files.

Public distributions must retain all notices required by the selected runtime
profile, the plug-in's Apache 2.0 `LICENSE` and `NOTICE`, and the applicable
model and voice licenses.
# v0.5 development: embedded Pocket 18.2M

The development default embeds Kyutai Pocket v4.0.1 (MIT), with the pinned
xn-ptts inference implementation and its statically linked dependency closure.
See `Source/ThirdParty/PocketTts/UPSTREAM_LICENSE`, `DEPENDENCY_NOTICES.md`,
`DependencyLicenses/`, `Bridge/Cargo.lock` and `VERSION.json` for exact versions,
source links and retained license copies. The integration ABI wrapper is
Copyright 2026 Ian Sundahl, VolleyWorks Studios, Apache-2.0. Model weights remain
CC BY 4.0 with the separately preserved model/voice notices.

