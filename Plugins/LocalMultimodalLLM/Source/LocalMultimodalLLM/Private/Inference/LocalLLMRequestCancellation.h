// Copyright 2026 Ian Sundahl, VolleyWorks Studios. SPDX-License-Identifier: Apache-2.0
#pragma once
#include "CoreMinimal.h"
#include "Misc/ScopeLock.h"

/** Cancellation is request-scoped. Submitting unrelated work never clears a stop signal. */
class FLocalLLMRequestCancellation
{
public:
    void Register(const FGuid& Id) { FScopeLock Lock(&Mutex); Pending.Add(Id); }
    void Cancel(const FGuid& Id) { FScopeLock Lock(&Mutex); Cancelled.Add(Id); }
    void Begin(const FGuid& Id, bool bMaintenance = false) { FScopeLock Lock(&Mutex); Active = Id; bActiveMaintenance = bMaintenance; }
    void PreemptMaintenance() { FScopeLock Lock(&Mutex); if(bActiveMaintenance && Active.IsValid())Cancelled.Add(Active); }
    void End(const FGuid& Id)
    {
        FScopeLock Lock(&Mutex);
        if (Active == Id) { Active.Invalidate(); bActiveMaintenance=false; }
        Cancelled.Remove(Id);
        Pending.Remove(Id);
    }
    bool IsCancelled() const
    {
        FScopeLock Lock(&Mutex);
        return Active.IsValid() && Cancelled.Contains(Active);
    }
    // A foreground Cancel can overtake its background job. Keep the stop signal
    // until that queued job has actually run/retired, not merely until Cancel ran.
    void Forget(const FGuid& Id) { FScopeLock Lock(&Mutex); if(!Pending.Contains(Id))Cancelled.Remove(Id); }
private:
    mutable FCriticalSection Mutex;
    FGuid Active;
    bool bActiveMaintenance=false;
    TSet<FGuid> Cancelled;
    TSet<FGuid> Pending;
};
