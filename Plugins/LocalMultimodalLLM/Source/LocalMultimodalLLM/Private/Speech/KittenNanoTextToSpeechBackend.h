// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "ILocalTextToSpeechBackend.h"

TUniquePtr<ILocalTextToSpeechBackend> CreateKittenNanoTextToSpeechBackend();
