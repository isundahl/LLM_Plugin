// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef int32_t (*local_pocket_pcm)(void*, const float*, uint32_t, uint32_t);
uint32_t local_pocket_abi_version(void);
int32_t local_pocket_create(const char*, uint32_t, void**, char*, size_t);
void local_pocket_destroy(void*);
int32_t local_pocket_prewarm(void*, const char*, float, char*, size_t);
int32_t local_pocket_synthesize(void*, const char*, const char*, float, float, int32_t,
    local_pocket_pcm, void*, char*, size_t);
#ifdef __cplusplus
}
#endif
