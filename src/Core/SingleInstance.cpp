#include "Core/SingleInstance.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace snake {

namespace {

std::string sanitizeKeyToken(const std::string& raw) {
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : raw) {
        hash ^= c;
        hash *= 1099511628211ULL;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(hash));
    return std::string(buf);
}

#ifdef _WIN32
std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), n);
    return w;
}

std::wstring buildWinMutexName(const std::string& key) {
    return L"Local\\SnakeArena_Mutex_" + utf8ToWide(sanitizeKeyToken(key));
}

std::wstring buildWinPipeName(const std::string& key) {
    return L"\\\\.\\pipe\\SnakeArena_Pipe_" + utf8ToWide(sanitizeKeyToken(key));
}

bool sendWinPipeActivate(const std::wstring& pipeName) {
    AllowSetForegroundWindow(ASFW_ANY);
    for (int i = 0; i < 8; ++i) {
        if (WaitNamedPipeW(pipeName.c_str(), 80) || GetLastError() == ERROR_SEM_TIMEOUT) {
            HANDLE hPipe = CreateFileW(pipeName.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (hPipe != INVALID_HANDLE_VALUE) {
                const char msg[] = "ACTIVATE\n";
                DWORD written = 0;
                BOOL ok = WriteFile(hPipe, msg, sizeof(msg) - 1, &written, nullptr);
                FlushFileBuffers(hPipe);
                CloseHandle(hPipe);
                if (ok && written > 0) return true;
            }
        }
        Sleep(50);
    }
    return false;
}
#else
std::string buildPosixBase(const std::string& key) {
    return "/tmp/sa_" + std::to_string(static_cast<unsigned long>(::getuid())) + "_" + sanitizeKeyToken(key);
}

bool sendUnixActivate(const std::string& sockPath) {
    for (int i = 0; i < 8; ++i) {
        int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd < 0) return false;

        sockaddr_un addr{};
        addr.sun_family = AF_UNIX;
        if (sockPath.size() >= sizeof(addr.sun_path)) {
            ::close(fd);
            return false;
        }
        std::memcpy(addr.sun_path, sockPath.c_str(), sockPath.size() + 1);
        if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
            const char msg[] = "ACTIVATE\n";
            ssize_t wr = ::send(fd, msg, sizeof(msg) - 1, 0);
            ::close(fd);
            if (wr > 0) return true;
        } else {
            ::close(fd);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
}
#endif

} // namespace

struct SingleInstanceGuard::Impl {
    std::string key;
    std::atomic<bool> acquired{false};
    std::atomic<bool> activated{false};
    std::atomic<bool> stopRequested{false};
    std::function<void()> onActivate;
    std::mutex cbMtx;
    std::thread ipcThread;

#ifdef _WIN32
    HANDLE mutexHandle = nullptr;
    HANDLE firstPipe = INVALID_HANDLE_VALUE;
    std::wstring mutexName;
    std::wstring pipeName;
#else
    int lockFd = -1;
    int listenFd = -1;
    std::string lockPath;
    std::string sockPath;
#endif
};

std::string SingleInstanceGuard::defaultKey() {
    // Fixed canonical identifier: never derived from argv[0] or executable name.
    return "com.lkienkle11.snakearena.singleinstance.9E4B2F18";
}

SingleInstanceGuard::SingleInstanceGuard(const std::string& instanceKey)
    : impl_(new Impl()) {
    impl_->key = instanceKey.empty() ? defaultKey() : instanceKey;
#ifdef _WIN32
    impl_->mutexName = buildWinMutexName(impl_->key);
    impl_->pipeName = buildWinPipeName(impl_->key);
#else
    std::string base = buildPosixBase(impl_->key);
    impl_->lockPath = base + ".lk";
    impl_->sockPath = base + ".sk";
#endif
}

SingleInstanceGuard::~SingleInstanceGuard() {
    release();
    delete impl_;
    impl_ = nullptr;
}

bool SingleInstanceGuard::acquireOrActivateExisting(std::function<void()> onActivate) {
    if (impl_->acquired.load()) return true;

    {
        std::lock_guard<std::mutex> lk(impl_->cbMtx);
        impl_->onActivate = std::move(onActivate);
    }
    impl_->stopRequested.store(false);

#ifdef _WIN32
    for (int attempt = 0; attempt < 3; ++attempt) {
        HANDLE hMtx = CreateMutexW(nullptr, TRUE, impl_->mutexName.c_str());
        if (!hMtx) {
            // Fail open only if OS mutex API unexpectedly fails.
            impl_->acquired.store(true);
            return true;
        }
        DWORD err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS) {
            impl_->mutexHandle = hMtx;
            impl_->firstPipe = CreateNamedPipeW(
                impl_->pipeName.c_str(),
                PIPE_ACCESS_INBOUND,
                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
                PIPE_UNLIMITED_INSTANCES,
                64,
                64,
                0,
                nullptr);

            impl_->acquired.store(true);
            impl_->ipcThread = std::thread([this]() {
                HANDLE hPipe = impl_->firstPipe;
                impl_->firstPipe = INVALID_HANDLE_VALUE;
                while (!impl_->stopRequested.load()) {
                    if (hPipe == INVALID_HANDLE_VALUE) {
                        hPipe = CreateNamedPipeW(
                            impl_->pipeName.c_str(),
                            PIPE_ACCESS_INBOUND,
                            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
                            PIPE_UNLIMITED_INSTANCES,
                            64,
                            64,
                            0,
                            nullptr);
                    }
                    if (hPipe == INVALID_HANDLE_VALUE) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(50));
                        continue;
                    }
                    BOOL conn = ConnectNamedPipe(hPipe, nullptr)
                                    ? TRUE
                                    : (GetLastError() == ERROR_PIPE_CONNECTED ? TRUE : FALSE);
                    if (conn && !impl_->stopRequested.load()) {
                        char buf[64] = {};
                        DWORD read = 0;
                        if (ReadFile(hPipe, buf, sizeof(buf) - 1, &read, nullptr) && read > 0) {
                            impl_->activated.store(true);
                            std::function<void()> cb;
                            {
                                std::lock_guard<std::mutex> lk(impl_->cbMtx);
                                cb = impl_->onActivate;
                            }
                            if (cb) cb();
                        }
                    }
                    DisconnectNamedPipe(hPipe);
                    CloseHandle(hPipe);
                    hPipe = INVALID_HANDLE_VALUE;
                }
                if (hPipe != INVALID_HANDLE_VALUE) {
                    CloseHandle(hPipe);
                }
            });
            return true;
        }

        CloseHandle(hMtx);
        if (sendWinPipeActivate(impl_->pipeName)) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;

#else
    for (int attempt = 0; attempt < 3; ++attempt) {
        int fd = ::open(impl_->lockPath.c_str(), O_CREAT | O_RDWR, 0600);
        if (fd < 0) {
            impl_->acquired.store(true);
            return true;
        }
        if (::flock(fd, LOCK_EX | LOCK_NB) == 0) {
            impl_->lockFd = fd;
            ::unlink(impl_->sockPath.c_str());

            int srv = ::socket(AF_UNIX, SOCK_STREAM, 0);
            if (srv >= 0 && impl_->sockPath.size() < sizeof(sockaddr_un::sun_path)) {
                sockaddr_un addr{};
                addr.sun_family = AF_UNIX;
                std::memcpy(addr.sun_path, impl_->sockPath.c_str(), impl_->sockPath.size() + 1);
                if (::bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0 &&
                    ::listen(srv, 16) == 0) {
                    impl_->listenFd = srv;
                } else {
                    ::close(srv);
                }
            } else if (srv >= 0) {
                ::close(srv);
            }

            impl_->acquired.store(true);
            if (impl_->listenFd >= 0) {
                impl_->ipcThread = std::thread([this]() {
                    while (!impl_->stopRequested.load()) {
                        pollfd pfd{};
                        pfd.fd = impl_->listenFd;
                        pfd.events = POLLIN;
                        int pr = ::poll(&pfd, 1, 120);
                        if (pr > 0 && (pfd.revents & POLLIN)) {
                            int cli = ::accept(impl_->listenFd, nullptr, nullptr);
                            if (cli >= 0) {
                                char buf[64] = {};
                                ssize_t rd = ::recv(cli, buf, sizeof(buf) - 1, 0);
                                ::close(cli);
                                if (rd > 0 && !impl_->stopRequested.load()) {
                                    impl_->activated.store(true);
                                    std::function<void()> cb;
                                    {
                                        std::lock_guard<std::mutex> lk(impl_->cbMtx);
                                        cb = impl_->onActivate;
                                    }
                                    if (cb) cb();
                                }
                            }
                        }
                    }
                });
            }
            return true;
        }

        ::close(fd);
        if (sendUnixActivate(impl_->sockPath)) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return false;
#endif
}

bool SingleInstanceGuard::consumeActivationRequest() {
    return impl_->activated.exchange(false);
}

void SingleInstanceGuard::release() {
    if (!impl_ || !impl_->acquired.load()) return;
    impl_->stopRequested.store(true);

#ifdef _WIN32
    // Unblock ConnectNamedPipe cleanly by touching the pipe if waiting
    HANDLE hPoke = CreateFileW(impl_->pipeName.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (hPoke != INVALID_HANDLE_VALUE) {
        CloseHandle(hPoke);
    }
    if (impl_->ipcThread.joinable()) {
        impl_->ipcThread.join();
    }
    if (impl_->firstPipe != INVALID_HANDLE_VALUE) {
        CloseHandle(impl_->firstPipe);
        impl_->firstPipe = INVALID_HANDLE_VALUE;
    }
    if (impl_->mutexHandle) {
        ReleaseMutex(impl_->mutexHandle);
        CloseHandle(impl_->mutexHandle);
        impl_->mutexHandle = nullptr;
    }
#else
    if (impl_->ipcThread.joinable()) {
        impl_->ipcThread.join();
    }
    if (impl_->listenFd >= 0) {
        ::close(impl_->listenFd);
        impl_->listenFd = -1;
        ::unlink(impl_->sockPath.c_str());
    }
    if (impl_->lockFd >= 0) {
        ::flock(impl_->lockFd, LOCK_UN);
        ::close(impl_->lockFd);
        impl_->lockFd = -1;
    }
#endif
    impl_->acquired.store(false);
}

bool SingleInstanceGuard::notifyExisting(const std::string& instanceKey) {
    const std::string key = instanceKey.empty() ? defaultKey() : instanceKey;
#ifdef _WIN32
    return sendWinPipeActivate(buildWinPipeName(key));
#else
    return sendUnixActivate(buildPosixBase(key) + ".sk");
#endif
}

} // namespace snake
