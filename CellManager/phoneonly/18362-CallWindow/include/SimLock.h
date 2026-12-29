/*++

Module Name:

    SimLock.h

Abstract:

    Lifetime of the worker that checks for a locked SIM at sign-in.

--*/

#pragma once

#include <thread>

namespace CallWindow
{
//
// The host starts the watcher only for /logon. When the watcher goes
// away, std::jthread cancels the wait and joins the worker.
//
class SimWatcher
{
public:
    SimWatcher() noexcept = default;
    SimWatcher(const SimWatcher&) = delete;
    SimWatcher& operator=(const SimWatcher&) = delete;
    ~SimWatcher() = default;

    void Start() noexcept;

private:
    std::jthread m_worker;
};
}
