// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "CoreMinimal.h"

class ILocalTextToSpeechBackend;

TUniquePtr<ILocalTextToSpeechBackend> CreateChatterboxTurboTextToSpeechBackend();
