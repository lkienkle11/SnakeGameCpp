#pragma once

#include <functional>
#include <string>

namespace snake {

// Process-wide OS single-instance guard backed by a fixed application key
// (completely independent of executable filename, bundle name, or process name).
// On Windows: Named Mutex + Named Pipe.
// On macOS / Linux: POSIX flock() lockfile + AF_UNIX domain socket.
class SingleInstanceGuard {
public:
    explicit SingleInstanceGuard(const std::string& instanceKey = defaultKey());
    ~SingleInstanceGuard();

    SingleInstanceGuard(const SingleInstanceGuard&) = delete;
    SingleInstanceGuard& operator=(const SingleInstanceGuard&) = delete;

    // Attempts to become the primary instance.
    // Returns true if lock was acquired; returns false if another instance is active
    // (after signaling it to restore/show/focus its window).
    bool acquireOrActivateExisting(std::function<void()> onActivate = nullptr);

    // Returns true once per activation request sent by secondary launches.
    bool consumeActivationRequest();

    // Releases lock and shuts down the activation IPC listener.
    void release();

    // Sends an activation signal directly to an active instance for the given key.
    static bool notifyExisting(const std::string& instanceKey = defaultKey());

    static std::string defaultKey();

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace snake
