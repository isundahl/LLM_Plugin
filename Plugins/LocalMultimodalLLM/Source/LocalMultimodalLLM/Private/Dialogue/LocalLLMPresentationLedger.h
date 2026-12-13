// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once

#include "LocalLLMTypes.h"

/** Worker-owned, bounded to one prepared reply per session. No gameplay or audio clock access. */
class FLocalLLMPresentationLedger
{
public:
    void Begin(FLocalLLMDialoguePresentationState InState) { State = MoveTemp(InState); bValid = true; }
    void Reset() { State = {}; bValid = false; }
    bool IsPending() const
    {
        return bValid && (State.Status == ELocalLLMDialoguePresentationStatus::Ready ||
            State.Status == ELocalLLMDialoguePresentationStatus::Presenting);
    }
    const FLocalLLMDialoguePresentationState& GetState() const { return State; }
    bool ApplyReceipt(const FGuid& GenerationRequestId, int32 PresentedCharacters,
        ELocalLLMDialoguePresentationStatus Status, FString& OutError);
    FString GetAssistantHistoryText() const;

private:
    FLocalLLMDialoguePresentationState State;
    bool bValid = false;
};
