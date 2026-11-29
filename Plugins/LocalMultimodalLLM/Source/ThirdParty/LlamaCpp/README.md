# llama.cpp artifact layout

This directory is the Unreal external-module boundary for the pinned llama.cpp
build recorded in `Version.txt`. Never mix headers, import libraries, or DLLs
from different commits or build configurations.

```text
LlamaCpp/
|-- LlamaCpp.Build.cs
|-- Version.txt
|-- LICENSE
|-- Include/                 # llama, ggml, and MTMD public headers
`-- Lib/Win64/               # core import libraries only
```

The runtime payload uses Unreal's standard plugin binaries layout:

```text
LocalMultimodalLLM/Source/ThirdParty/LlamaCpp/Bin/Win64/
    |-- llama.dll
    |-- mtmd.dll
    |-- ggml.dll
    |-- ggml-base.dll
    |-- ggml-cpu-*.dll       # dynamically selected CPU variants
    |-- ggml-cuda.dll
    |-- ggml-vulkan.dll
    |-- cudart64_12.dll
    |-- cublas64_12.dll
    `-- cublasLt64_12.dll
```

The module enables `LOCAL_MULTIMODAL_LLM_WITH_LLAMA=1` when the core artifact
set is complete. CPU, CUDA, and Vulkan have separate feature definitions and
are staged only when each backend's complete runtime set is present. The module
loads the core DLLs from this directory explicitly; ggml discovers its CPU and
GPU backend modules there dynamically. Unreal records every DLL as a runtime
dependency so the directory is included in staged and packaged builds.

`nvcuda.dll` and `vulkan-1.dll` are supplied by GPU drivers and are not bundled.
The Unreal prerequisite installer supplies the Microsoft Visual C++ runtime.

## Maintainer rebuild

Close Unreal, then run from the project root:

```powershell
& .\Plugins\LocalMultimodalLLM\Scripts\RebuildLlamaCpp-Win64.ps1 `
  -SourceDirectory 'D:\amina-core\models\llama.cpp' -Install
```

The supplied checkout is read-only: the script clones its committed source into
`Saved/NativeArtifacts/LlamaCpp/<revision>/source`. Without `-SourceDirectory`,
it clones upstream. Builds and staged artifacts remain under that project-owned
directory. `-Revision` accepts a full commit hash; the default is pinned in the
script. No external checkout is fetched, switched, built, or installed into.
The script reuses the revision's incremental `b/` build, applies the maintainer
storage preflight, and refuses to accumulate another revision workspace without
review. See [storage policy](../../../Docs/MaintainerStorage.md).
To reuse the single owned workspace for a newer release, pass the previous
workspace name as `-ReuseWorkspaceFrom`, the public release tag as
`-UpstreamTag`, and its exact commit as `-Revision`. This imports into the
owned checkout, builds incrementally, and stages a separate matched candidate.
It does not install or delete either runtime. Verify the candidate before
promoting it and retiring redundant old files.

The script enables CPU variants, CUDA 12.8 (`GGML_CUDA=ON` and
`-allow-unsupported-compiler`), Vulkan, shared libraries, and the dynamic CRT.
A temporary drive mapping avoids Windows compiler path limits. `-Install`
replaces headers, import libraries, and runtime DLLs together, only after a
successful build, and keeps the previous set in a timestamped backup under
`Saved/NativeArtifacts/LlamaCpp`. Omit `-Install` for staging only.
An identical install creates no new copy or backup. A changed install stops if
a rollback already exists, so repeated upgrades cannot silently multiply them.

Use this script for upgrades; the legacy `BuildLlamaCpp-Win64.ps1` entry point
now stops with migration instructions instead of creating another tree or
switching an external checkout. A native build is not release qualification: recompile
Editor and Shipping, run the CPU/Vulkan/CUDA smoke matrix, character history and
cache tests, speech tests, and validate a clean distribution. API changes may
require adapter changes; never install new DLLs underneath an old Unreal binary.
Experimental model profiles and their weights do not enter Starter releases
automatically. Gemma's MTP assistant can run with the matching local
assistant weights; see the [integration notes](../../../Docs/GemmaMtp.md).
