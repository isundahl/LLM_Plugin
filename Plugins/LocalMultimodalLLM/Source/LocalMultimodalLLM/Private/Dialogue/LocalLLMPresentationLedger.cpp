// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#include "Dialogue/LocalLLMPresentationLedger.h"

bool FLocalLLMPresentationLedger::ApplyReceipt(const FGuid& GenerationRequestId,
    const int32 PresentedCharacters, const ELocalLLMDialoguePresentationStatus Status,
    FString& OutError)
{
    OutError.Reset();
    if (!IsPending() || State.GenerationRequestId != GenerationRequestId)
    {
        OutError = TEXT("The presentation receipt does not identify this session's pending reply");
        return false;
    }
    if (Status != ELocalLLMDialoguePresentationStatus::Presenting &&
        Status != ELocalLLMDialoguePresentationStatus::Completed &&
        Status != ELocalLLMDialoguePresentationStatus::Interrupted &&
        Status != ELocalLLMDialoguePresentationStatus::Discarded)
    {
        OutError = TEXT("Receipt status must be Presenting, Completed, Interrupted, or Discarded");
        return false;
    }
    if (Status == ELocalLLMDialoguePresentationStatus::Discarded &&
        (!State.bSceneDirection || State.Status!=ELocalLLMDialoguePresentationStatus::Ready ||
         !State.PlayerText.IsEmpty() || !State.PresentedText.IsEmpty() || PresentedCharacters!=0))
    {
        OutError = TEXT("Only an entirely unpresented scene-direction draft can be discarded");
        return false;
    }
    if (PresentedCharacters < State.PresentedText.Len() || PresentedCharacters > State.GeneratedText.Len())
    {
        OutError = TEXT("Presented character count must be a monotonic prefix of the generated reply");
        return false;
    }
    if (Status == ELocalLLMDialoguePresentationStatus::Completed &&
        PresentedCharacters != State.GeneratedText.Len())
    {
        OutError = TEXT("A completed receipt must confirm the entire reply; use Interrupted for a partial reply");
        return false;
    }
    // FString indices count TCHAR units. Never split a UTF-16 surrogate pair.
    if (PresentedCharacters > 0 && PresentedCharacters < State.GeneratedText.Len() &&
        State.GeneratedText[PresentedCharacters - 1] >= 0xD800 &&
        State.GeneratedText[PresentedCharacters - 1] <= 0xDBFF &&
        State.GeneratedText[PresentedCharacters] >= 0xDC00 &&
        State.GeneratedText[PresentedCharacters] <= 0xDFFF)
    {
        OutError = TEXT("The presentation prefix splits a Unicode character");
        return false;
    }
    State.PresentedText = State.GeneratedText.Left(PresentedCharacters);
    State.Status = Status;
    return true;
}

FString FLocalLLMPresentationLedger::GetAssistantHistoryText() const
{
    if (!bValid || IsPending()) return {};
    if (State.Status == ELocalLLMDialoguePresentationStatus::Discarded) return {};
    if (State.Status == ELocalLLMDialoguePresentationStatus::Interrupted)
    {
        return State.PresentedText + (State.PresentedText.IsEmpty() ? TEXT("") : TEXT("\n")) +
            TEXT("[The character's reply was interrupted. Its remaining words were not presented.]");
    }
    return State.PresentedText;
}
