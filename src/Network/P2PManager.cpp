#include "Network/P2PManager.hpp"
#include "Core/I18n.hpp"
#include "Core/Utf8Utils.hpp"
#include "Core/VersionInfo.hpp"
#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/UdpSocket.hpp>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <nlohmann/json.hpp>
#include <random>
#include <set>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#endif

namespace snake {

namespace {

constexpr const char* kLanMulticastGroup = "239.255.77.88";
constexpr int64_t kDisambigWindowMs = 300;

using Clock = std::chrono::steady_clock;

int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               Clock::now().time_since_epoch())
        .count();
}

std::string toLowerAscii(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

bool containsAnyToken(const std::string& hayLower, const std::vector<const char*>& tokens) {
    for (const char* t : tokens) {
        if (hayLower.find(t) != std::string::npos) return true;
    }
    return false;
}

bool isLinkLocalOrLoopbackHostOrder(uint32_t ipHost) {
    uint8_t a = static_cast<uint8_t>((ipHost >> 24) & 0xFF);
    uint8_t b = static_cast<uint8_t>((ipHost >> 16) & 0xFF);
    if (a == 127) return true;
    if (a == 169 && b == 254) return true; // APIPA 169.254.0.0/16
    return false;
}

struct NicEndpoint {
    std::string ip;
    std::string broadcast;
    int priority = 50; // lower = better (0 physical Wi-Fi/Eth, 50 other, 100 virtual)
};

std::string generateUniqueRoomUid(unsigned short port) {
    std::random_device rd;
    uint64_t r1 = (static_cast<uint64_t>(rd()) << 32) ^ static_cast<uint64_t>(rd());
    uint64_t t = static_cast<uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
    uint64_t val = r1 ^ (t * 0x9E3779B97F4A7C15ULL) ^ (static_cast<uint64_t>(port) << 16);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%08llX-%04X",
                  static_cast<unsigned long long>(val & 0xFFFFFFFFULL),
                  static_cast<unsigned int>((val >> 32) & 0xFFFFU));
    return std::string(buf);
}

std::string generate6DigitCode(const std::set<std::string>& avoidCodes) {
    std::random_device rd;
    std::mt19937 rng(rd());
    std::uniform_int_distribution<int> dist(100000, 999999);
    for (int attempt = 0; attempt < 32; ++attempt) {
        std::string cand = std::to_string(dist(rng));
        if (avoidCodes.find(cand) == avoidCodes.end()) {
            return cand;
        }
    }
    return std::to_string(dist(rng));
}

std::optional<sf::IpAddress> parseIPv4String(const std::string& s) {
    unsigned int a = 0, b = 0, c = 0, d = 0;
    if (std::sscanf(s.c_str(), "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return std::nullopt;
    if (a > 255 || b > 255 || c > 255 || d > 255) return std::nullopt;
    return sf::IpAddress(static_cast<uint8_t>(a), static_cast<uint8_t>(b),
                         static_cast<uint8_t>(c), static_cast<uint8_t>(d));
}

std::string ipv4UintToString(uint32_t hostOrderIp) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%u.%u.%u.%u",
                  (hostOrderIp >> 24) & 0xFF,
                  (hostOrderIp >> 16) & 0xFF,
                  (hostOrderIp >> 8) & 0xFF,
                  hostOrderIp & 0xFF);
    return std::string(buf);
}

#ifdef _WIN32
std::string wideToUtf8Lower(const wchar_t* ws) {
    if (!ws || !*ws) return "";
    int needed = WideCharToMultiByte(CP_UTF8, 0, ws, -1, nullptr, 0, nullptr, nullptr);
    if (needed <= 1) return "";
    std::string out(needed - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws, -1, out.data(), needed, nullptr, nullptr);
    return toLowerAscii(std::move(out));
}
#endif

std::vector<NicEndpoint> enumerateNicEndpoints() {
    std::vector<NicEndpoint> list;
    std::set<std::string> seenIps;

#ifdef _WIN32
    ULONG bufLen = 15000;
    std::vector<uint8_t> buf(bufLen);
    auto* addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG ret = GetAdaptersAddresses(AF_INET, flags, nullptr, addrs, &bufLen);
    if (ret == ERROR_BUFFER_OVERFLOW) {
        buf.resize(bufLen);
        addrs = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
        ret = GetAdaptersAddresses(AF_INET, flags, nullptr, addrs, &bufLen);
    }
    if (ret == NO_ERROR) {
        const std::vector<const char*> virtTokens = {
            "wsl", "vethernet", "hyper-v", "vmware", "vmnet", "virtualbox", "vbox",
            "docker", "zerotier", "tailscale", "hamachi", "radmin", "tap", "tun", "loopback"
        };
        for (auto* ad = addrs; ad != nullptr; ad = ad->Next) {
            if (ad->OperStatus != IfOperStatusUp) continue;
            if (ad->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            std::string fname = wideToUtf8Lower(ad->FriendlyName);
            std::string desc = wideToUtf8Lower(ad->Description);
            bool isVirtual = containsAnyToken(fname, virtTokens) || containsAnyToken(desc, virtTokens);
            int prio = isVirtual ? 100 : (ad->IfType == IF_TYPE_IEEE80211 ? 0 : 10);

            for (auto* ua = ad->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
                if (!ua->Address.lpSockaddr || ua->Address.lpSockaddr->sa_family != AF_INET) continue;
                auto* sin = reinterpret_cast<sockaddr_in*>(ua->Address.lpSockaddr);
                uint32_t ipHost = ntohl(sin->sin_addr.s_addr);
                if (ipHost == 0 || isLinkLocalOrLoopbackHostOrder(ipHost)) continue;

                std::string ipStr = ipv4UintToString(ipHost);
                if (!seenIps.insert(ipStr).second) continue;

                std::string bcastStr;
                uint8_t prefix = ua->OnLinkPrefixLength;
                if (prefix > 0 && prefix < 32) {
                    uint32_t mask = 0xFFFFFFFFu << (32 - prefix);
                    uint32_t bcast = (ipHost & mask) | (~mask);
                    bcastStr = ipv4UintToString(bcast);
                }
                list.push_back({ipStr, bcastStr, prio});
            }
        }
    }
#else
    struct ifaddrs* ifaddr = nullptr;
    if (getifaddrs(&ifaddr) == 0) {
        const std::vector<const char*> virtPrefixes = {
            "utun", "awdl", "llw", "bridge", "docker", "br-", "veth", "virbr",
            "vmnet", "vbox", "tun", "tap", "tailscale", "zt", "anpi", "ap"
        };
        for (struct ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
            if (!(ifa->ifa_flags & IFF_UP) || (ifa->ifa_flags & IFF_LOOPBACK)) continue;
            auto* sin = reinterpret_cast<sockaddr_in*>(ifa->ifa_addr);
            uint32_t ipHost = ntohl(sin->sin_addr.s_addr);
            if (ipHost == 0 || isLinkLocalOrLoopbackHostOrder(ipHost)) continue;

            std::string ipStr = ipv4UintToString(ipHost);
            if (!seenIps.insert(ipStr).second) continue;

            std::string ifName = ifa->ifa_name ? toLowerAscii(ifa->ifa_name) : "";
            bool isVirtual = containsAnyToken(ifName, virtPrefixes);
            int prio = isVirtual ? 100 : ((ifName.rfind("en", 0) == 0 || ifName.rfind("wl", 0) == 0) ? 0 : 20);

            std::string bcastStr;
            if (ifa->ifa_netmask && ifa->ifa_netmask->sa_family == AF_INET) {
                auto* maskSin = reinterpret_cast<sockaddr_in*>(ifa->ifa_netmask);
                uint32_t maskHost = ntohl(maskSin->sin_addr.s_addr);
                if (maskHost != 0 && maskHost != 0xFFFFFFFFu) {
                    uint32_t bcast = (ipHost & maskHost) | (~maskHost);
                    bcastStr = ipv4UintToString(bcast);
                }
            }
            list.push_back({ipStr, bcastStr, prio});
        }
        freeifaddrs(ifaddr);
    }
#endif

    std::sort(list.begin(), list.end(), [](const NicEndpoint& a, const NicEndpoint& b) {
        if (a.priority != b.priority) return a.priority < b.priority;
        return a.ip < b.ip;
    });
    return list;
}

struct NativeUdpSocket : public sf::UdpSocket {
    sf::SocketHandle nativeHandle() const { return getNativeHandle(); }
};

void configureUdpSocketMulticastAndBroadcast(NativeUdpSocket& sock,
                                             const std::vector<std::string>& localIps,
                                             bool joinMulticastGroup) {
    auto handle = sock.nativeHandle();
#ifdef _WIN32
    if (handle == INVALID_SOCKET) return;
    SOCKET nativeSock = static_cast<SOCKET>(handle);
    BOOL yes = TRUE;
    setsockopt(nativeSock, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&yes), sizeof(yes));
    DWORD loopVal = 1;
    setsockopt(nativeSock, IPPROTO_IP, IP_MULTICAST_LOOP, reinterpret_cast<const char*>(&loopVal), sizeof(loopVal));
    DWORD ttl = 4;
    setsockopt(nativeSock, IPPROTO_IP, IP_MULTICAST_TTL, reinterpret_cast<const char*>(&ttl), sizeof(ttl));
    if (joinMulticastGroup) {
        struct ip_mreq mreq{};
        inet_pton(AF_INET, kLanMulticastGroup, &mreq.imr_multiaddr);
        mreq.imr_interface.s_addr = htonl(INADDR_ANY);
        setsockopt(nativeSock, IPPROTO_IP, IP_ADD_MEMBERSHIP, reinterpret_cast<const char*>(&mreq), sizeof(mreq));
        for (const auto& ipStr : localIps) {
            struct in_addr ifAddr{};
            if (inet_pton(AF_INET, ipStr.c_str(), &ifAddr) == 1) {
                mreq.imr_interface = ifAddr;
                setsockopt(nativeSock, IPPROTO_IP, IP_ADD_MEMBERSHIP, reinterpret_cast<const char*>(&mreq), sizeof(mreq));
            }
        }
    }
#else
    if (handle < 0) return;
    int nativeSock = static_cast<int>(handle);
    int yes = 1;
    setsockopt(nativeSock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
    unsigned char loopVal = 1;
    setsockopt(nativeSock, IPPROTO_IP, IP_MULTICAST_LOOP, &loopVal, sizeof(loopVal));
    unsigned char ttl = 4;
    setsockopt(nativeSock, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl));
    if (joinMulticastGroup) {
        struct ip_mreq mreq{};
        inet_pton(AF_INET, kLanMulticastGroup, &mreq.imr_multiaddr);
        mreq.imr_interface.s_addr = htonl(INADDR_ANY);
        setsockopt(nativeSock, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq));
        for (const auto& ipStr : localIps) {
            struct in_addr ifAddr{};
            if (inet_pton(AF_INET, ipStr.c_str(), &ifAddr) == 1) {
                mreq.imr_interface = ifAddr;
                setsockopt(nativeSock, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof(mreq));
            }
        }
    }
#endif
}

void sendMulticastOnAllInterfaces(NativeUdpSocket& sock,
                                  const std::string& payload,
                                  const std::vector<std::string>& localIps,
                                  unsigned short port) {
    auto mcastOpt = parseIPv4String(kLanMulticastGroup);
    if (!mcastOpt.has_value()) return;

    auto handle = sock.nativeHandle();
#ifdef _WIN32
    if (handle != INVALID_SOCKET) {
        SOCKET nativeSock = static_cast<SOCKET>(handle);
        for (const auto& ipStr : localIps) {
            struct in_addr ifAddr{};
            if (inet_pton(AF_INET, ipStr.c_str(), &ifAddr) == 1) {
                setsockopt(nativeSock, IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<const char*>(&ifAddr), sizeof(ifAddr));
                (void)sock.send(payload.data(), payload.size(), *mcastOpt, port);
            }
        }
        struct in_addr anyAddr{};
        anyAddr.s_addr = htonl(INADDR_ANY);
        setsockopt(nativeSock, IPPROTO_IP, IP_MULTICAST_IF, reinterpret_cast<const char*>(&anyAddr), sizeof(anyAddr));
    }
#else
    if (handle >= 0) {
        int nativeSock = static_cast<int>(handle);
        for (const auto& ipStr : localIps) {
            struct in_addr ifAddr{};
            if (inet_pton(AF_INET, ipStr.c_str(), &ifAddr) == 1) {
                setsockopt(nativeSock, IPPROTO_IP, IP_MULTICAST_IF, &ifAddr, sizeof(ifAddr));
                (void)sock.send(payload.data(), payload.size(), *mcastOpt, port);
            }
        }
        struct in_addr anyAddr{};
        anyAddr.s_addr = htonl(INADDR_ANY);
        setsockopt(nativeSock, IPPROTO_IP, IP_MULTICAST_IF, &anyAddr, sizeof(anyAddr));
    }
#endif
    (void)sock.send(payload.data(), payload.size(), *mcastOpt, port);
}

} // namespace

std::string P2PManager::currentPlatformName() {
#if defined(_WIN32)
    return "Windows";
#elif defined(__APPLE__)
    return "macOS";
#elif defined(__linux__)
    return "Linux";
#else
    return "Unix";
#endif
}

std::vector<std::string> P2PManager::getLocalIPv4Addresses() {
    auto eps = enumerateNicEndpoints();
    std::vector<std::string> ips;
    ips.reserve(eps.size());
    for (const auto& ep : eps) ips.push_back(ep.ip);
    return ips;
}

std::vector<std::string> P2PManager::getDirectedBroadcastAddresses() {
    auto eps = enumerateNicEndpoints();
    std::vector<std::string> bcasts;
    std::set<std::string> seen;
    for (const auto& ep : eps) {
        if (!ep.broadcast.empty() && seen.insert(ep.broadcast).second) {
            bcasts.push_back(ep.broadcast);
        }
    }
    return bcasts;
}

std::string P2PManager::encodeCompactSteps(const std::vector<Vec2i>& body) {
    if (body.size() <= 1) return "";
    std::string steps;
    steps.reserve(body.size() - 1);
    for (size_t i = 1; i < body.size(); ++i) {
        int dx = body[i].x - body[i - 1].x;
        int dy = body[i].y - body[i - 1].y;
        if (dx == 1 && dy == 0) steps.push_back('R');
        else if (dx == -1 && dy == 0) steps.push_back('L');
        else if (dx == 0 && dy == 1) steps.push_back('D');
        else if (dx == 0 && dy == -1) steps.push_back('U');
        else return "";
    }
    return steps;
}

std::vector<Vec2i> P2PManager::decodeCompactSteps(int hx, int hy, const std::string& steps) {
    std::vector<Vec2i> body;
    body.reserve(steps.size() + 1);
    Vec2i cur{hx, hy};
    body.push_back(cur);
    for (char c : steps) {
        if (c == 'R') cur.x += 1;
        else if (c == 'L') cur.x -= 1;
        else if (c == 'D') cur.y += 1;
        else if (c == 'U') cur.y -= 1;
        body.push_back(cur);
    }
    return body;
}

struct P2PManager::Impl {
    mutable std::mutex mtx;
    std::thread worker;
    std::atomic<bool> running{false};

    NativeUdpSocket discoverySock;
    NativeUdpSocket gameSock;
    NativeUdpSocket guestListenSock;
    unsigned short boundDiscoveryPort = 0;
    unsigned short boundGamePort = 0;
    unsigned short boundGuestListenPort = 0;
    unsigned short guestTargetDiscoveryPort = 0;
    std::string optionalHostIp;
    std::vector<std::string> localIps;
    std::vector<sf::IpAddress> probeTargets;

    P2PSnapshot snap;
    bool hasPeerEndpoint = false;
    sf::IpAddress peerIp = sf::IpAddress::LocalHost;
    unsigned short peerGamePort = 0;

    int64_t joinStartMs = 0;
    int64_t firstAckMs = 0;
    int64_t reconnectStartMs = 0;
    int reconnectProbeTimeoutMs = 2200;
    int64_t reconnectWaitDeadlineMs = 0;
    int64_t lastTickMs = 0;
    int searchTimeoutMs = P2PManager::kDefaultSearchTimeoutMs;
    int64_t lastProbeMs = 0;
    int64_t lastAnnounceMs = 0;
    int64_t lastPingSentMs = 0;
    int64_t lastPeerSeenMs = 0;
    int64_t lastStateSentMs = 0;
    int64_t lastPauseSyncMs = 0;
    bool joinReqSent = false;

    bool hasLocalStateToSend = false;
    RemoteGameState localStateCache;
    float localStepAccum = 0.0f;
    SnakeSnapshotData savedFallbackMyEngine{};
    std::atomic<int> simExtraLatencyMs{0};
    std::string appVersion = kAppVersion;

    static bool versionsMatch(const std::string& a, const std::string& b) {
        if (a.empty() || b.empty()) return false;
        Semver sa = parseSemver(a);
        Semver sb = parseSemver(b);
        if (sa.valid && sb.valid) return compareSemver(sa, sb) == 0;
        return a == b;
    }

    void sendJson(NativeUdpSocket& sock, const nlohmann::json& j, sf::IpAddress addr, unsigned short port) {
        std::string payload = j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        (void)sock.send(payload.data(), payload.size(), addr, port);
    }

    void sendBroadcastPacket(NativeUdpSocket& sock,
                             const nlohmann::json& j,
                             const std::vector<sf::IpAddress>& targets,
                             unsigned short port) {
        std::string payload = j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        for (const auto& addr : targets) {
            (void)sock.send(payload.data(), payload.size(), addr, port);
        }
        sendMulticastOnAllInterfaces(sock, payload, localIps, port);
    }

    void resetPauseStateLocked() {
        snap.pausePhase = P2PPausePhase::None;
        snap.pauseRequestedByMe = false;
        snap.pauseRequestedByOpp = false;
        snap.pauseConfirmRemainingSec = 0.0f;
        snap.myResumeReady = false;
        snap.oppResumeReady = false;
    }

    void sendPauseSyncLocked(const char* msgType) {
        if (!hasPeerEndpoint || boundGamePort == 0) return;
        nlohmann::json msg = {
            {"type", msgType},
            {"roomUid", snap.roomUid},
            {"phase", static_cast<int>(snap.pausePhase)},
            {"reqBySender", snap.pauseRequestedByMe},
            {"remSec", snap.pauseConfirmRemainingSec},
            {"resumeReady", snap.myResumeReady},
        };
        sendJson(gameSock, msg, peerIp, peerGamePort);
    }

    SnakeSnapshotData buildSurvivorEngineSnapLocked() const {
        SnakeSnapshotData s;
        s.config = snap.lobbyConfig;
        s.snake = localStateCache.body;
        s.currentDir = localStateCache.dir;
        s.food = localStateCache.food;
        s.hasFood = localStateCache.hasFood;
        s.score = localStateCache.score;
        s.stepAccumulator = localStepAccum;
        s.remainingSeconds = localStateCache.remainingSeconds;
        s.totalDurationSeconds = static_cast<float>(computeMatchDurationSeconds(snap.lobbyConfig));
        s.outcome = localStateCache.outcome;
        return s;
    }

    SnakeSnapshotData buildRemoteEngineSnapLocked() const {
        SnakeSnapshotData s;
        s.config = snap.lobbyConfig;
        s.snake = snap.remoteState.body;
        s.currentDir = snap.remoteState.dir;
        s.food = snap.remoteState.food;
        s.hasFood = snap.remoteState.hasFood;
        s.score = snap.remoteState.score;
        s.stepAccumulator = 0.0f;
        s.remainingSeconds = snap.remoteState.remainingSeconds;
        s.totalDurationSeconds = static_cast<float>(computeMatchDurationSeconds(snap.lobbyConfig));
        s.outcome = snap.remoteState.outcome;
        return s;
    }

    bool beginJoinSelectedRoomLocked(const DiscoveredRoom& room) {
        if (room.versionMismatch || !versionsMatch(room.appVersion, appVersion)) {
            snap.status = P2PStatus::Error;
            snap.versionMismatchError = true;
            snap.mismatchOpponentVersion = room.appVersion.empty() ? "?" : room.appVersion;
            snap.errorMessage = trFmt("err.p2p.version_mismatch",
                                      {appVersion, snap.mismatchOpponentVersion});
            return false;
        }
        if (areNamesEqualCaseSensitive(room.hostName, snap.myName)) {
            snap.status = P2PStatus::Error;
            snap.errorMessage = tr("err.p2p.dup_name");
            return false;
        }
        if (room.isFull) {
            snap.status = P2PStatus::Error;
            snap.errorMessage = tr("err.p2p.full");
            return false;
        }
        if (room.pingMs > P2PManager::kMaxAllowedPingMs) {
            snap.status = P2PStatus::Error;
            snap.errorMessage = tr("err.p2p.ping");
            return false;
        }
        auto parsedIp = parseIPv4String(room.hostIp);
        if (!parsedIp.has_value()) {
            snap.status = P2PStatus::Error;
            snap.errorMessage = tr("err.p2p.generic");
            return false;
        }

        peerIp = *parsedIp;
        peerGamePort = room.hostGamePort;
        hasPeerEndpoint = true;
        snap.roomUid = room.roomUid;
        snap.opponentName = room.hostName;
        snap.opponentPlatform = room.hostPlatform;
        snap.peerIpStr = room.hostIp;
        snap.peerGamePort = room.hostGamePort;
        snap.myPingMs = room.pingMs;
        snap.lobbyConfig = room.config;
        snap.status = P2PStatus::Searching;
        joinReqSent = true;

        nlohmann::json joinReq = {
            {"type", "JOIN_REQ"},
            {"proto", P2PManager::kProtocolVersion},
            {"appVersion", appVersion},
            {"roomCode", snap.roomCode},
            {"roomUid", room.roomUid},
            {"playerName", snap.myName},
            {"playerPlatform", snap.myPlatform},
            {"pingMs", room.pingMs},
        };
        sendJson(gameSock, joinReq, peerIp, peerGamePort);
        return true;
    }

    void resetLocked() {
        snap = P2PSnapshot{};
        hasPeerEndpoint = false;
        peerIp = sf::IpAddress::LocalHost;
        peerGamePort = 0;
        hasLocalStateToSend = false;
        localStateCache = RemoteGameState{};
        localStepAccum = 0.0f;
        savedFallbackMyEngine = SnakeSnapshotData{};
        discoverySock.unbind();
        gameSock.unbind();
        guestListenSock.unbind();
        boundDiscoveryPort = 0;
        boundGamePort = 0;
        boundGuestListenPort = 0;
        guestTargetDiscoveryPort = 0;
        optionalHostIp.clear();
        localIps.clear();
        probeTargets.clear();
        lastAnnounceMs = 0;
        firstAckMs = 0;
        joinReqSent = false;
        reconnectStartMs = 0;
        reconnectWaitDeadlineMs = 0;
        lastTickMs = 0;
        lastPauseSyncMs = 0;
    }
};

P2PManager::P2PManager() : impl_(new Impl()) {}

P2PManager::~P2PManager() {
    leaveRoom();
    delete impl_;
    impl_ = nullptr;
}

bool P2PManager::createRoom(const std::string& myName,
                            uint16_t preferredDiscoveryPort,
                            const std::string& forcedRoomCode) {
    leaveRoom();

    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->discoverySock.setBlocking(false);
    impl_->gameSock.setBlocking(false);

    if (impl_->gameSock.bind(sf::Socket::AnyPort) != sf::Socket::Status::Done) {
        impl_->snap.status = P2PStatus::Error;
        impl_->snap.errorMessage = tr("err.p2p.socket");
        return false;
    }
    impl_->boundGamePort = impl_->gameSock.getLocalPort();

    bool discBound = false;
    if (preferredDiscoveryPort != 0) {
        if (impl_->discoverySock.bind(preferredDiscoveryPort) == sf::Socket::Status::Done) {
            impl_->boundDiscoveryPort = preferredDiscoveryPort;
            discBound = true;
        }
    } else {
        for (int i = 0; i < kDiscoveryPortRange; ++i) {
            unsigned short p = static_cast<unsigned short>(kDiscoveryPortBase + i);
            if (impl_->discoverySock.bind(p) == sf::Socket::Status::Done) {
                impl_->boundDiscoveryPort = p;
                discBound = true;
                break;
            }
        }
    }
    if (!discBound) {
        impl_->gameSock.unbind();
        impl_->snap.status = P2PStatus::Error;
        impl_->snap.errorMessage = tr("err.p2p.discovery");
        return false;
    }

    auto eps = enumerateNicEndpoints();
    impl_->localIps.clear();
    impl_->probeTargets.clear();
    std::vector<std::string> physicalIps;
    for (const auto& ep : eps) {
        impl_->localIps.push_back(ep.ip);
        if (ep.priority < 100) physicalIps.push_back(ep.ip);
        if (!ep.broadcast.empty()) {
            if (auto parsed = parseIPv4String(ep.broadcast)) {
                impl_->probeTargets.push_back(*parsed);
            }
        }
    }
    impl_->probeTargets.push_back(sf::IpAddress::Broadcast);

    configureUdpSocketMulticastAndBroadcast(impl_->discoverySock, impl_->localIps, true);
    configureUdpSocketMulticastAndBroadcast(impl_->gameSock, impl_->localIps, false);

    // Peek briefly for active LAN HOST_ANNOUNCE codes so we avoid code collisions
    std::set<std::string> activeCodes;
    if (forcedRoomCode.empty()) {
        char tmpBuf[2048];
        for (int k = 0; k < 3; ++k) {
            std::size_t rec = 0;
            std::optional<sf::IpAddress> sip;
            unsigned short sp = 0;
            while (impl_->discoverySock.receive(tmpBuf, sizeof(tmpBuf), rec, sip, sp) == sf::Socket::Status::Done) {
                try {
                    auto j = nlohmann::json::parse(tmpBuf, tmpBuf + rec);
                    if (j.value("type", "") == "HOST_ANNOUNCE") {
                        std::string rc = j.value("roomCode", "");
                        if (rc.size() == 6) activeCodes.insert(rc);
                    }
                } catch (...) {
                }
            }
            if (k < 2) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        }
    }

    impl_->snap = P2PSnapshot{};
    impl_->snap.role = P2PRole::Host;
    impl_->snap.status = P2PStatus::Hosting;
    impl_->snap.roomCode = forcedRoomCode.empty() ? generate6DigitCode(activeCodes) : forcedRoomCode;
    impl_->snap.roomUid = generateUniqueRoomUid(impl_->boundGamePort);
    impl_->snap.myName = myName;
    impl_->snap.myPlatform = currentPlatformName();
    impl_->snap.myPingMs = 1;

    const auto& summarySource = physicalIps.empty() ? impl_->localIps : physicalIps;
    if (!summarySource.empty()) {
        impl_->snap.localIpSummary = summarySource.front();
        for (size_t i = 1; i < summarySource.size() && i < 3; ++i) {
            impl_->snap.localIpSummary += " / " + summarySource[i];
        }
    } else {
        impl_->snap.localIpSummary = "127.0.0.1";
    }

    impl_->lastPingSentMs = nowMs();
    impl_->lastPeerSeenMs = 0;
    impl_->lastAnnounceMs = 0;
    impl_->lastTickMs = impl_->lastPingSentMs;

    startWorker();
    return true;
}

bool P2PManager::joinRoom(const std::string& myName,
                          const std::string& roomCode,
                          uint16_t targetDiscoveryPort,
                          const std::string& optionalHostIp,
                          int searchTimeoutMs) {
    leaveRoom();

    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->gameSock.setBlocking(false);
    impl_->guestListenSock.setBlocking(false);
    if (impl_->gameSock.bind(sf::Socket::AnyPort) != sf::Socket::Status::Done) {
        impl_->snap.status = P2PStatus::Error;
        impl_->snap.errorMessage = tr("err.p2p.socket");
        return false;
    }
    impl_->boundGamePort = impl_->gameSock.getLocalPort();
    impl_->guestTargetDiscoveryPort = targetDiscoveryPort;
    impl_->optionalHostIp = optionalHostIp;
    impl_->searchTimeoutMs = (searchTimeoutMs > 500) ? searchTimeoutMs : kDefaultSearchTimeoutMs;

    auto eps = enumerateNicEndpoints();
    impl_->localIps.clear();
    impl_->probeTargets.clear();
    if (!optionalHostIp.empty()) {
        if (auto parsed = parseIPv4String(optionalHostIp)) {
            impl_->probeTargets.push_back(*parsed);
        }
    }
    impl_->probeTargets.push_back(sf::IpAddress::LocalHost);
    for (const auto& ep : eps) {
        impl_->localIps.push_back(ep.ip);
        if (!ep.broadcast.empty()) {
            if (auto parsed = parseIPv4String(ep.broadcast)) {
                impl_->probeTargets.push_back(*parsed);
            }
        }
    }
    impl_->probeTargets.push_back(sf::IpAddress::Broadcast);

    configureUdpSocketMulticastAndBroadcast(impl_->gameSock, impl_->localIps, true);

    unsigned short desiredListenPort = (targetDiscoveryPort != 0) ? targetDiscoveryPort : kDiscoveryPortBase;
    if (impl_->guestListenSock.bind(desiredListenPort) == sf::Socket::Status::Done) {
        impl_->boundGuestListenPort = desiredListenPort;
        configureUdpSocketMulticastAndBroadcast(impl_->guestListenSock, impl_->localIps, true);
    } else if (targetDiscoveryPort == 0) {
        for (int i = 1; i < kDiscoveryPortRange; ++i) {
            unsigned short p = static_cast<unsigned short>(kDiscoveryPortBase + i);
            if (impl_->guestListenSock.bind(p) == sf::Socket::Status::Done) {
                impl_->boundGuestListenPort = p;
                configureUdpSocketMulticastAndBroadcast(impl_->guestListenSock, impl_->localIps, true);
                break;
            }
        }
    }

    impl_->snap = P2PSnapshot{};
    impl_->snap.role = P2PRole::Guest;
    impl_->snap.status = P2PStatus::Searching;
    impl_->snap.roomCode = roomCode;
    impl_->snap.myName = myName;
    impl_->snap.myPlatform = currentPlatformName();
    impl_->snap.searchElapsedMs = 0;
    impl_->snap.searchTimeoutMs = impl_->searchTimeoutMs;
    impl_->joinStartMs = nowMs();
    impl_->firstAckMs = 0;
    impl_->joinReqSent = false;
    impl_->lastProbeMs = 0;
    impl_->lastTickMs = impl_->joinStartMs;

    startWorker();
    return true;
}

bool P2PManager::selectDiscoveredRoom(const std::string& roomUid) {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    for (const auto& r : impl_->snap.discoveredRooms) {
        if (r.roomUid == roomUid) {
            return impl_->beginJoinSelectedRoomLocked(r);
        }
    }
    return false;
}

void P2PManager::leaveRoom() {
    {
        std::lock_guard<std::mutex> lk(impl_->mtx);
        if (impl_->hasPeerEndpoint && impl_->boundGamePort != 0) {
            nlohmann::json msg = {{"type", "LEAVE_ROOM"}, {"roomUid", impl_->snap.roomUid}};
            impl_->sendJson(impl_->gameSock, msg, impl_->peerIp, impl_->peerGamePort);
        }
    }
    stopWorker();
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->resetLocked();
}

void P2PManager::notifyAbruptExitDuringMatch() {
    {
        std::lock_guard<std::mutex> lk(impl_->mtx);
        if (impl_->hasPeerEndpoint && impl_->boundGamePort != 0) {
            nlohmann::json msg = {{"type", "DISCONNECT_ABRUPT"}, {"roomUid", impl_->snap.roomUid}};
            impl_->sendJson(impl_->gameSock, msg, impl_->peerIp, impl_->peerGamePort);
            impl_->sendJson(impl_->gameSock, msg, impl_->peerIp, impl_->peerGamePort);
        }
    }
    stopWorker();
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->resetLocked();
}

bool P2PManager::attemptReconnect(const MultiReconnectRecord& rec, int probeTimeoutMs) {
    leaveRoom();

    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->gameSock.setBlocking(false);
    impl_->guestListenSock.setBlocking(false);
    if (impl_->gameSock.bind(sf::Socket::AnyPort) != sf::Socket::Status::Done) {
        impl_->snap.status = P2PStatus::ReconnectFailed;
        return false;
    }
    impl_->boundGamePort = impl_->gameSock.getLocalPort();
    impl_->guestTargetDiscoveryPort = rec.discoveryPort;
    impl_->optionalHostIp = rec.peerIp;

    auto eps = enumerateNicEndpoints();
    impl_->localIps.clear();
    impl_->probeTargets.clear();
    if (!rec.peerIp.empty()) {
        if (auto parsed = parseIPv4String(rec.peerIp)) {
            impl_->probeTargets.push_back(*parsed);
        }
    }
    impl_->probeTargets.push_back(sf::IpAddress::LocalHost);
    for (const auto& ep : eps) {
        impl_->localIps.push_back(ep.ip);
        if (!ep.broadcast.empty()) {
            if (auto parsed = parseIPv4String(ep.broadcast)) {
                impl_->probeTargets.push_back(*parsed);
            }
        }
    }
    impl_->probeTargets.push_back(sf::IpAddress::Broadcast);

    configureUdpSocketMulticastAndBroadcast(impl_->gameSock, impl_->localIps, true);

    unsigned short desiredListen = (rec.discoveryPort != 0) ? rec.discoveryPort : kDiscoveryPortBase;
    if (impl_->guestListenSock.bind(desiredListen) == sf::Socket::Status::Done) {
        impl_->boundGuestListenPort = desiredListen;
        configureUdpSocketMulticastAndBroadcast(impl_->guestListenSock, impl_->localIps, true);
    }

    impl_->snap = P2PSnapshot{};
    impl_->snap.role = static_cast<P2PRole>(rec.role);
    impl_->snap.status = P2PStatus::Reconnecting;
    impl_->snap.roomCode = rec.roomCode;
    impl_->snap.roomUid = rec.roomUid;
    impl_->snap.myName = rec.myName;
    impl_->snap.myPlatform = currentPlatformName();
    impl_->snap.opponentName = rec.opponentName;
    impl_->snap.lobbyConfig = rec.config;
    impl_->snap.peerIpStr = rec.peerIp;
    impl_->snap.peerGamePort = rec.peerGamePort;
    impl_->savedFallbackMyEngine = rec.myEngine;

    impl_->reconnectStartMs = nowMs();
    impl_->reconnectProbeTimeoutMs = std::max(600, probeTimeoutMs);
    impl_->lastProbeMs = 0;
    impl_->lastTickMs = impl_->reconnectStartMs;

    startWorker();
    return true;
}

void P2PManager::updateLobbyConfig(const MatchConfig& cfg) {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->snap.lobbyConfig = cfg;
    if (impl_->snap.role == P2PRole::Host && impl_->hasPeerEndpoint) {
        nlohmann::json msg = {
            {"type", "CONFIG_SYNC"},
            {"roomUid", impl_->snap.roomUid},
            {"config", matchConfigToJson(cfg)},
        };
        impl_->sendJson(impl_->gameSock, msg, impl_->peerIp, impl_->peerGamePort);
    }
}

void P2PManager::startMatch(const MatchConfig& cfg) {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    MatchConfig finalCfg = cfg;
    if (finalCfg.seed == 0) {
        std::random_device rd;
        finalCfg.seed = rd();
        if (finalCfg.seed == 0) finalCfg.seed = 987654321u;
    }
    impl_->snap.lobbyConfig = finalCfg;
    impl_->snap.status = P2PStatus::InMatch;
    impl_->snap.matchStarted = true;
    impl_->snap.returnToLobbyRequested = false;
    impl_->snap.remoteState = RemoteGameState{};
    impl_->snap.disconnectReason = P2PDisconnectReason::None;
    impl_->snap.reconnectRemainingSec = 0.0f;
    impl_->snap.reconnectedFlag = false;
    impl_->snap.hasRestoredEngines = false;
    impl_->snap.pauseJustResumed = false;
    impl_->resetPauseStateLocked();

    if (impl_->hasPeerEndpoint) {
        nlohmann::json msg = {
            {"type", "START_MATCH"},
            {"roomUid", impl_->snap.roomUid},
            {"config", matchConfigToJson(finalCfg)},
        };
        impl_->sendJson(impl_->gameSock, msg, impl_->peerIp, impl_->peerGamePort);
        impl_->sendJson(impl_->gameSock, msg, impl_->peerIp, impl_->peerGamePort);
    }
}

void P2PManager::publishLocalGameState(const std::vector<Vec2i>& body,
                                       Vec2i food,
                                       bool hasFood,
                                       int score,
                                       float remainingSeconds,
                                       GameOutcome outcome,
                                       Direction dir,
                                       float stepAccum) {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->localStateCache.valid = true;
    impl_->localStateCache.body = body;
    impl_->localStateCache.food = food;
    impl_->localStateCache.hasFood = hasFood;
    impl_->localStateCache.score = score;
    impl_->localStateCache.remainingSeconds = remainingSeconds;
    impl_->localStateCache.outcome = outcome;
    impl_->localStateCache.dir = dir;
    impl_->localStateCache.pingMs = impl_->snap.myPingMs;
    impl_->localStepAccum = stepAccum;
    impl_->hasLocalStateToSend = true;
}

void P2PManager::requestOrConfirmPause() {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    if (impl_->snap.status != P2PStatus::InMatch) return;
    if (impl_->snap.lobbyConfig.pauseConfirmWaitSec <= 0) return;

    if (impl_->snap.pausePhase == P2PPausePhase::None) {
        if (impl_->snap.pauseRequestedByOpp) {
            impl_->snap.pauseRequestedByMe = true;
            impl_->snap.pausePhase = P2PPausePhase::Paused;
            impl_->snap.myResumeReady = false;
            impl_->snap.oppResumeReady = false;
            impl_->sendPauseSyncLocked("PAUSE_ACK");
            impl_->sendPauseSyncLocked("PAUSE_ACK");
        } else if (!impl_->snap.pauseRequestedByMe) {
            impl_->snap.pauseRequestedByMe = true;
            impl_->snap.pausePhase = P2PPausePhase::WaitingConfirm;
            impl_->snap.pauseConfirmRemainingSec = static_cast<float>(impl_->snap.lobbyConfig.pauseConfirmWaitSec);
            impl_->sendPauseSyncLocked("PAUSE_REQ");
            impl_->sendPauseSyncLocked("PAUSE_REQ");
        }
    } else if (impl_->snap.pausePhase == P2PPausePhase::WaitingConfirm) {
        if (impl_->snap.pauseRequestedByOpp && !impl_->snap.pauseRequestedByMe) {
            impl_->snap.pauseRequestedByMe = true;
            impl_->snap.pausePhase = P2PPausePhase::Paused;
            impl_->snap.myResumeReady = false;
            impl_->snap.oppResumeReady = false;
            impl_->sendPauseSyncLocked("PAUSE_ACK");
            impl_->sendPauseSyncLocked("PAUSE_ACK");
        }
    }
}

void P2PManager::confirmResume() {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    if (impl_->snap.status != P2PStatus::InMatch) return;
    if (impl_->snap.pausePhase != P2PPausePhase::Paused) return;
    if (impl_->snap.myResumeReady) return;

    impl_->snap.myResumeReady = true;
    impl_->sendPauseSyncLocked("RESUME_READY");
    impl_->sendPauseSyncLocked("RESUME_READY");

    if (impl_->snap.oppResumeReady) {
        impl_->resetPauseStateLocked();
        impl_->snap.pauseJustResumed = true;
        impl_->sendPauseSyncLocked("RESUME_GO");
        impl_->sendPauseSyncLocked("RESUME_GO");
    }
}

void P2PManager::consumePauseResumedFlag() {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->snap.pauseJustResumed = false;
}

void P2PManager::requestReturnToLobby() {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->snap.status = (impl_->snap.role == P2PRole::Host && !impl_->hasPeerEndpoint)
                             ? P2PStatus::Hosting
                             : P2PStatus::InLobby;
    impl_->snap.returnToLobbyRequested = true;
    impl_->snap.matchStarted = false;
    impl_->snap.remoteState = RemoteGameState{};
    impl_->snap.disconnectReason = P2PDisconnectReason::None;
    impl_->snap.reconnectRemainingSec = 0.0f;
    impl_->resetPauseStateLocked();
    impl_->snap.pauseJustResumed = false;
    if (impl_->hasPeerEndpoint) {
        nlohmann::json msg = {{"type", "RETURN_LOBBY"}, {"roomUid", impl_->snap.roomUid}};
        impl_->sendJson(impl_->gameSock, msg, impl_->peerIp, impl_->peerGamePort);
        impl_->sendJson(impl_->gameSock, msg, impl_->peerIp, impl_->peerGamePort);
    }
}

void P2PManager::consumeMatchStartedFlag() {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->snap.matchStarted = false;
}

void P2PManager::consumeReturnToLobbyFlag() {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->snap.returnToLobbyRequested = false;
}

void P2PManager::consumePeerLeftFlag() {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->snap.peerLeft = false;
}

void P2PManager::consumeReconnectedFlag() {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->snap.reconnectedFlag = false;
    impl_->snap.hasRestoredEngines = false;
}

void P2PManager::setSimulatedExtraLatencyMs(int ms) {
    impl_->simExtraLatencyMs.store(ms < 0 ? 0 : ms);
}

void P2PManager::setAppVersionOverrideForTest(const std::string& ver) {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->appVersion = ver.empty() ? std::string(kAppVersion) : ver;
}

void P2PManager::consumeVersionMismatchNotice() {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->snap.peerVersionMismatchNotice.clear();
}

P2PSnapshot P2PManager::snapshot() const {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    return impl_->snap;
}

unsigned short P2PManager::hostDiscoveryPort() const {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    return impl_->boundDiscoveryPort;
}

unsigned short P2PManager::localGamePort() const {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    return impl_->boundGamePort;
}

void P2PManager::startWorker() {
    if (impl_->running.load()) return;
    impl_->running.store(true);
    impl_->worker = std::thread(&P2PManager::workerLoop, this);
}

void P2PManager::stopWorker() {
    impl_->running.store(false);
    if (impl_->worker.joinable()) {
        impl_->worker.join();
    }
}

void P2PManager::workerLoop() {
    char buf[65507];

    auto handleDiscoverMsg = [&](const nlohmann::json& j, sf::IpAddress senderIp, unsigned short senderPort,
                                 NativeUdpSocket& replySock, int simLat) {
        std::string code = j.value("roomCode", "");
        std::string guestName = j.value("playerName", "");
        int64_t probeTs = j.value("ts", int64_t(0));
        if (code != impl_->snap.roomCode) return;

        if (simLat > kMaxAllowedPingMs) {
            std::this_thread::sleep_for(std::chrono::milliseconds(simLat));
        }
        bool full = impl_->snap.opponentConnected;
        bool dup = areNamesEqualCaseSensitive(guestName, impl_->snap.myName);
        std::string guestVer = j.value("appVersion", "");
        if (!guestVer.empty() && !Impl::versionsMatch(guestVer, impl_->appVersion)) {
            impl_->snap.peerVersionMismatchNotice = guestVer;
        }
        nlohmann::json ok = {
            {"type", "DISCOVER_ACK"},
            {"proto", kProtocolVersion},
            {"appVersion", impl_->appVersion},
            {"roomCode", impl_->snap.roomCode},
            {"roomUid", impl_->snap.roomUid},
            {"hostName", impl_->snap.myName},
            {"hostPlatform", impl_->snap.myPlatform},
            {"hostGamePort", impl_->boundGamePort},
            {"echoTs", probeTs},
            {"isFull", full},
            {"dupName", dup},
            {"config", matchConfigToJson(impl_->snap.lobbyConfig)},
        };
        impl_->sendJson(replySock, ok, senderIp, senderPort);
        impl_->sendJson(impl_->gameSock, ok, senderIp, senderPort);
    };

    auto handleReconnectProbe = [&](const nlohmann::json& j, sf::IpAddress senderIp, unsigned short senderPort,
                                    NativeUdpSocket& replySock) {
        if (impl_->snap.status != P2PStatus::WaitingReconnect) return;
        std::string rUid = j.value("roomUid", "");
        std::string rCode = j.value("roomCode", "");
        std::string pName = j.value("playerName", "");
        if (rUid != impl_->snap.roomUid || rCode != impl_->snap.roomCode) return;
        if (!areNamesEqualCaseSensitive(pName, impl_->snap.opponentName)) return;

        impl_->peerIp = senderIp;
        impl_->peerGamePort = senderPort;
        impl_->hasPeerEndpoint = true;
        impl_->lastPeerSeenMs = nowMs();
        impl_->snap.peerIpStr = senderIp.toString();
        impl_->snap.peerGamePort = senderPort;

        nlohmann::json welcome = {
            {"type", "RECONNECT_WELCOME"},
            {"roomUid", impl_->snap.roomUid},
            {"roomCode", impl_->snap.roomCode},
            {"survivorGamePort", impl_->boundGamePort},
            {"config", matchConfigToJson(impl_->snap.lobbyConfig)},
            {"survivorEngine", snakeSnapshotToJson(impl_->buildSurvivorEngineSnapLocked())},
            {"reconnectorEngine", snakeSnapshotToJson(impl_->buildRemoteEngineSnapLocked())},
            {"pausePhase", static_cast<int>(impl_->snap.pausePhase)},
            {"pauseReqBySurvivor", impl_->snap.pauseRequestedByMe},
            {"pauseReqByReconnector", impl_->snap.pauseRequestedByOpp},
            {"pauseConfirmRemSec", impl_->snap.pauseConfirmRemainingSec},
            {"survivorResumeReady", impl_->snap.myResumeReady},
            {"reconnectorResumeReady", impl_->snap.oppResumeReady},
        };
        impl_->sendJson(replySock, welcome, senderIp, senderPort);
        impl_->sendJson(impl_->gameSock, welcome, senderIp, senderPort);
    };

    auto triggerDisconnectDuringMatch = [&](int64_t tNow) {
        if (impl_->snap.status != P2PStatus::InMatch) return;
        impl_->hasPeerEndpoint = false;
        impl_->snap.opponentConnected = false;
        int waitSec = impl_->snap.lobbyConfig.reconnectWaitSec;
        if (waitSec <= 0) {
            impl_->snap.status = P2PStatus::MatchAborted;
            impl_->snap.disconnectReason = P2PDisconnectReason::PeerLeftNoWait;
        } else {
            impl_->snap.status = P2PStatus::WaitingReconnect;
            impl_->snap.reconnectRemainingSec = static_cast<float>(waitSec);
            impl_->reconnectWaitDeadlineMs = tNow + static_cast<int64_t>(waitSec) * 1000LL;
            impl_->lastAnnounceMs = 0;

            // If Guest is survivor, try opening discovery port listener so reconnecting Host finds us
            if (impl_->snap.role == P2PRole::Guest && impl_->boundGuestListenPort == 0) {
                unsigned short desired = (impl_->guestTargetDiscoveryPort != 0)
                                             ? impl_->guestTargetDiscoveryPort
                                             : kDiscoveryPortBase;
                if (impl_->guestListenSock.bind(desired) == sf::Socket::Status::Done) {
                    impl_->boundGuestListenPort = desired;
                    configureUdpSocketMulticastAndBroadcast(impl_->guestListenSock, impl_->localIps, true);
                }
            }
        }
    };

    while (impl_->running.load()) {
        const int64_t tNow = nowMs();
        const float dtSec = (impl_->lastTickMs > 0)
                                ? std::max(0.0f, static_cast<float>(tNow - impl_->lastTickMs) / 1000.0f)
                                : 0.01f;
        impl_->lastTickMs = tNow;

        int simLat = impl_->simExtraLatencyMs.load();
        if (simLat > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(std::min(simLat, 50)));
        }

        {
            std::lock_guard<std::mutex> lk(impl_->mtx);

            // Tick 2P pause confirmation countdown
            if (impl_->snap.status == P2PStatus::InMatch &&
                impl_->snap.pausePhase == P2PPausePhase::WaitingConfirm) {
                impl_->snap.pauseConfirmRemainingSec -= dtSec;
                if (impl_->snap.pauseConfirmRemainingSec <= 0.0f) {
                    impl_->resetPauseStateLocked();
                }
            }

            // Tick 2P reconnect wait countdown
            if (impl_->snap.status == P2PStatus::WaitingReconnect) {
                int64_t remMs = impl_->reconnectWaitDeadlineMs - tNow;
                impl_->snap.reconnectRemainingSec = std::max(0.0f, static_cast<float>(remMs) / 1000.0f);
                if (remMs <= 0) {
                    impl_->snap.status = P2PStatus::MatchAborted;
                    impl_->snap.disconnectReason = P2PDisconnectReason::ReconnectTimeout;
                } else if (tNow - impl_->lastAnnounceMs >= 260) {
                    impl_->lastAnnounceMs = tNow;
                    nlohmann::json beacon = {
                        {"type", "RECONNECT_BEACON"},
                        {"roomUid", impl_->snap.roomUid},
                        {"roomCode", impl_->snap.roomCode},
                        {"survivorName", impl_->snap.myName},
                        {"waitingForName", impl_->snap.opponentName},
                        {"survivorGamePort", impl_->boundGamePort},
                    };
                    if (impl_->guestTargetDiscoveryPort != 0) {
                        impl_->sendBroadcastPacket(impl_->gameSock, beacon, impl_->probeTargets, impl_->guestTargetDiscoveryPort);
                    } else {
                        impl_->sendBroadcastPacket(impl_->gameSock, beacon, impl_->probeTargets, kDiscoveryPortBase);
                        if (impl_->boundDiscoveryPort != 0 && impl_->boundDiscoveryPort != kDiscoveryPortBase) {
                            impl_->sendBroadcastPacket(impl_->gameSock, beacon, impl_->probeTargets, impl_->boundDiscoveryPort);
                        }
                    }
                }
            }

            // 1. Host active beaconing
            if (impl_->snap.role == P2PRole::Host && impl_->snap.status == P2PStatus::Hosting &&
                !impl_->snap.opponentConnected && impl_->boundGamePort != 0) {
                if (tNow - impl_->lastAnnounceMs >= 280) {
                    impl_->lastAnnounceMs = tNow;
                    nlohmann::json announce = {
                        {"type", "HOST_ANNOUNCE"},
                        {"proto", kProtocolVersion},
                        {"appVersion", impl_->appVersion},
                        {"roomCode", impl_->snap.roomCode},
                        {"roomUid", impl_->snap.roomUid},
                        {"hostName", impl_->snap.myName},
                        {"hostPlatform", impl_->snap.myPlatform},
                        {"hostGamePort", impl_->boundGamePort},
                        {"config", matchConfigToJson(impl_->snap.lobbyConfig)},
                    };
                    impl_->sendBroadcastPacket(impl_->gameSock, announce, impl_->probeTargets, kDiscoveryPortBase);
                    if (impl_->boundDiscoveryPort != kDiscoveryPortBase) {
                        impl_->sendBroadcastPacket(impl_->gameSock, announce, impl_->probeTargets, impl_->boundDiscoveryPort);
                    }
                }
            }

            // 1b. Host discovery socket processing
            if (impl_->snap.role == P2PRole::Host && impl_->boundDiscoveryPort != 0) {
                std::size_t received = 0;
                std::optional<sf::IpAddress> senderIp;
                unsigned short senderPort = 0;
                while (impl_->discoverySock.receive(buf, sizeof(buf), received, senderIp, senderPort) ==
                           sf::Socket::Status::Done &&
                       senderIp.has_value()) {
                    try {
                        auto j = nlohmann::json::parse(buf, buf + received);
                        std::string t = j.value("type", "");
                        if (t == "DISCOVER") {
                            handleDiscoverMsg(j, *senderIp, senderPort, impl_->discoverySock, simLat);
                        } else if (t == "RECONNECT_PROBE") {
                            handleReconnectProbe(j, *senderIp, senderPort, impl_->discoverySock);
                        }
                    } catch (...) {
                    }
                }
            }

            // 2. Guest searching (collects multiple rooms sharing 6-digit code cleanly)
            if (impl_->snap.role == P2PRole::Guest && impl_->snap.status == P2PStatus::Searching) {
                int elapsed = static_cast<int>(tNow - impl_->joinStartMs);
                impl_->snap.searchElapsedMs = elapsed;

                if (!impl_->joinReqSent && impl_->firstAckMs > 0 &&
                    (tNow - impl_->firstAckMs >= kDisambigWindowMs || elapsed >= impl_->searchTimeoutMs - 150)) {
                    if (impl_->snap.discoveredRooms.size() == 1) {
                        impl_->beginJoinSelectedRoomLocked(impl_->snap.discoveredRooms.front());
                    } else if (impl_->snap.discoveredRooms.size() >= 2) {
                        impl_->snap.status = P2PStatus::SelectRoom;
                    }
                }

                if (impl_->snap.status == P2PStatus::Searching && elapsed > impl_->searchTimeoutMs) {
                    impl_->snap.status = P2PStatus::Error;
                    impl_->snap.errorMessage = tr("err.p2p.not_found");
                } else if (impl_->snap.status == P2PStatus::Searching && !impl_->joinReqSent) {
                    if (impl_->boundGuestListenPort != 0) {
                        std::size_t received = 0;
                        std::optional<sf::IpAddress> senderIp;
                        unsigned short senderPort = 0;
                        while (impl_->guestListenSock.receive(buf, sizeof(buf), received, senderIp, senderPort) ==
                                   sf::Socket::Status::Done &&
                               senderIp.has_value()) {
                            try {
                                auto j = nlohmann::json::parse(buf, buf + received);
                                if (j.value("type", "") == "HOST_ANNOUNCE" &&
                                    j.value("roomCode", "") == impl_->snap.roomCode) {
                                    unsigned short hostGamePort = j.value("hostGamePort", static_cast<unsigned short>(0));
                                    if (hostGamePort != 0) {
                                        nlohmann::json probe = {
                                            {"type", "DISCOVER"},
                                            {"proto", kProtocolVersion},
                                            {"appVersion", impl_->appVersion},
                                            {"roomCode", impl_->snap.roomCode},
                                            {"playerName", impl_->snap.myName},
                                            {"playerPlatform", impl_->snap.myPlatform},
                                            {"ts", tNow},
                                        };
                                        impl_->sendJson(impl_->gameSock, probe, *senderIp, hostGamePort);
                                    }
                                }
                            } catch (...) {
                            }
                        }
                    }

                    if (tNow - impl_->lastProbeMs >= 200) {
                        impl_->lastProbeMs = tNow;
                        nlohmann::json probe = {
                            {"type", "DISCOVER"},
                            {"proto", kProtocolVersion},
                            {"appVersion", impl_->appVersion},
                            {"roomCode", impl_->snap.roomCode},
                            {"playerName", impl_->snap.myName},
                            {"playerPlatform", impl_->snap.myPlatform},
                            {"ts", tNow},
                        };
                        if (impl_->guestTargetDiscoveryPort != 0) {
                            impl_->sendBroadcastPacket(impl_->gameSock, probe, impl_->probeTargets, impl_->guestTargetDiscoveryPort);
                        } else {
                            for (int i = 0; i < kDiscoveryPortRange; ++i) {
                                unsigned short p = static_cast<unsigned short>(kDiscoveryPortBase + i);
                                impl_->sendBroadcastPacket(impl_->gameSock, probe, impl_->probeTargets, p);
                            }
                        }
                    }
                }
            }

            // 2b. Reconnecting probe loop (after crash/exit)
            if (impl_->snap.status == P2PStatus::Reconnecting) {
                int elapsed = static_cast<int>(tNow - impl_->reconnectStartMs);
                if (elapsed > impl_->reconnectProbeTimeoutMs) {
                    impl_->snap.status = P2PStatus::ReconnectFailed;
                } else {
                    if (impl_->boundGuestListenPort != 0) {
                        std::size_t received = 0;
                        std::optional<sf::IpAddress> senderIp;
                        unsigned short senderPort = 0;
                        while (impl_->guestListenSock.receive(buf, sizeof(buf), received, senderIp, senderPort) ==
                                   sf::Socket::Status::Done &&
                               senderIp.has_value()) {
                            try {
                                auto j = nlohmann::json::parse(buf, buf + received);
                                if (j.value("type", "") == "RECONNECT_BEACON" &&
                                    j.value("roomUid", "") == impl_->snap.roomUid) {
                                    unsigned short sPort = j.value("survivorGamePort", static_cast<unsigned short>(0));
                                    if (sPort != 0) {
                                        nlohmann::json pr = {
                                            {"type", "RECONNECT_PROBE"},
                                            {"roomUid", impl_->snap.roomUid},
                                            {"roomCode", impl_->snap.roomCode},
                                            {"playerName", impl_->snap.myName},
                                        };
                                        impl_->sendJson(impl_->gameSock, pr, *senderIp, sPort);
                                    }
                                }
                            } catch (...) {
                            }
                        }
                    }
                    if (tNow - impl_->lastProbeMs >= 160) {
                        impl_->lastProbeMs = tNow;
                        nlohmann::json pr = {
                            {"type", "RECONNECT_PROBE"},
                            {"roomUid", impl_->snap.roomUid},
                            {"roomCode", impl_->snap.roomCode},
                            {"playerName", impl_->snap.myName},
                        };
                        if (impl_->snap.peerGamePort != 0 && !impl_->snap.peerIpStr.empty()) {
                            if (auto pip = parseIPv4String(impl_->snap.peerIpStr)) {
                                impl_->sendJson(impl_->gameSock, pr, *pip, impl_->snap.peerGamePort);
                            }
                        }
                        if (impl_->guestTargetDiscoveryPort != 0) {
                            impl_->sendBroadcastPacket(impl_->gameSock, pr, impl_->probeTargets, impl_->guestTargetDiscoveryPort);
                        } else {
                            for (int i = 0; i < kDiscoveryPortRange; ++i) {
                                unsigned short p = static_cast<unsigned short>(kDiscoveryPortBase + i);
                                impl_->sendBroadcastPacket(impl_->gameSock, pr, impl_->probeTargets, p);
                            }
                        }
                    }
                }
            }

            // 2c. Guest survivor listening on guestListenSock for RECONNECT_PROBE
            if (impl_->snap.status == P2PStatus::WaitingReconnect && impl_->boundGuestListenPort != 0) {
                std::size_t received = 0;
                std::optional<sf::IpAddress> senderIp;
                unsigned short senderPort = 0;
                while (impl_->guestListenSock.receive(buf, sizeof(buf), received, senderIp, senderPort) ==
                           sf::Socket::Status::Done &&
                       senderIp.has_value()) {
                    try {
                        auto j = nlohmann::json::parse(buf, buf + received);
                        if (j.value("type", "") == "RECONNECT_PROBE") {
                            handleReconnectProbe(j, *senderIp, senderPort, impl_->guestListenSock);
                        }
                    } catch (...) {
                    }
                }
            }

            // 3. Process direct game socket messages
            if (impl_->boundGamePort != 0) {
                std::size_t received = 0;
                std::optional<sf::IpAddress> senderIp;
                unsigned short senderPort = 0;
                while (impl_->gameSock.receive(buf, sizeof(buf), received, senderIp, senderPort) ==
                           sf::Socket::Status::Done &&
                       senderIp.has_value()) {
                    try {
                        auto j = nlohmann::json::parse(buf, buf + received);
                        std::string type = j.value("type", "");
                        std::string msgUid = j.value("roomUid", "");

                        if (type == "DISCOVER" && impl_->snap.role == P2PRole::Host) {
                            handleDiscoverMsg(j, *senderIp, senderPort, impl_->gameSock, simLat);
                        } else if (type == "HOST_ANNOUNCE" && impl_->snap.role == P2PRole::Guest &&
                                   impl_->snap.status == P2PStatus::Searching &&
                                   !impl_->joinReqSent &&
                                   j.value("roomCode", "") == impl_->snap.roomCode) {
                            unsigned short hostGamePort = j.value("hostGamePort", static_cast<unsigned short>(0));
                            if (hostGamePort != 0) {
                                nlohmann::json probe = {
                                    {"type", "DISCOVER"},
                                    {"proto", kProtocolVersion},
                                    {"appVersion", impl_->appVersion},
                                    {"roomCode", impl_->snap.roomCode},
                                    {"playerName", impl_->snap.myName},
                                    {"playerPlatform", impl_->snap.myPlatform},
                                    {"ts", tNow},
                                };
                                impl_->sendJson(impl_->gameSock, probe, *senderIp, hostGamePort);
                            }
                        } else if (type == "RECONNECT_PROBE" && impl_->snap.status == P2PStatus::WaitingReconnect) {
                            handleReconnectProbe(j, *senderIp, senderPort, impl_->gameSock);
                        } else if (type == "RECONNECT_BEACON" && impl_->snap.status == P2PStatus::Reconnecting &&
                                   msgUid == impl_->snap.roomUid) {
                            unsigned short sPort = j.value("survivorGamePort", static_cast<unsigned short>(0));
                            if (sPort != 0) {
                                nlohmann::json pr = {
                                    {"type", "RECONNECT_PROBE"},
                                    {"roomUid", impl_->snap.roomUid},
                                    {"roomCode", impl_->snap.roomCode},
                                    {"playerName", impl_->snap.myName},
                                };
                                impl_->sendJson(impl_->gameSock, pr, *senderIp, sPort);
                            }
                        } else if (type == "RECONNECT_WELCOME" && impl_->snap.status == P2PStatus::Reconnecting &&
                                   msgUid == impl_->snap.roomUid) {
                            unsigned short survGamePort = j.value("survivorGamePort", senderPort);
                            if (survGamePort == 0) survGamePort = senderPort;
                            impl_->peerIp = *senderIp;
                            impl_->peerGamePort = survGamePort;
                            impl_->hasPeerEndpoint = true;
                            impl_->lastPeerSeenMs = tNow;
                            impl_->snap.peerIpStr = senderIp->toString();
                            impl_->snap.peerGamePort = survGamePort;
                            impl_->snap.opponentConnected = true;
                            impl_->snap.lobbyConfig = jsonToMatchConfig(j["config"]);

                            SnakeSnapshotData survSnap;
                            SnakeSnapshotData recSnap;
                            bool hasSurv = j.contains("survivorEngine") && jsonToSnakeSnapshot(j["survivorEngine"], survSnap);
                            bool hasRec = j.contains("reconnectorEngine") && jsonToSnakeSnapshot(j["reconnectorEngine"], recSnap);
                            impl_->snap.restoredOppEngine = hasSurv ? survSnap : SnakeSnapshotData{};
                            impl_->snap.restoredMyEngine = (hasRec && !recSnap.snake.empty())
                                                               ? recSnap
                                                               : impl_->savedFallbackMyEngine;
                            impl_->snap.hasRestoredEngines = true;

                            // Map survivor's pause perspective to reconnector's perspective
                            impl_->snap.pausePhase = static_cast<P2PPausePhase>(j.value("pausePhase", 0));
                            impl_->snap.pauseRequestedByMe = j.value("pauseReqByReconnector", false);
                            impl_->snap.pauseRequestedByOpp = j.value("pauseReqBySurvivor", false);
                            impl_->snap.pauseConfirmRemainingSec = j.value("pauseConfirmRemSec", 0.0f);
                            impl_->snap.myResumeReady = j.value("reconnectorResumeReady", false);
                            impl_->snap.oppResumeReady = j.value("survivorResumeReady", false);

                            impl_->snap.status = P2PStatus::InMatch;
                            impl_->snap.reconnectedFlag = true;

                            nlohmann::json ack = {
                                {"type", "RECONNECT_ACK"},
                                {"roomUid", impl_->snap.roomUid},
                            };
                            impl_->sendJson(impl_->gameSock, ack, impl_->peerIp, impl_->peerGamePort);
                            impl_->sendJson(impl_->gameSock, ack, impl_->peerIp, impl_->peerGamePort);
                        } else if (type == "RECONNECT_ACK" && impl_->snap.status == P2PStatus::WaitingReconnect &&
                                   msgUid == impl_->snap.roomUid) {
                            impl_->peerIp = *senderIp;
                            impl_->peerGamePort = senderPort;
                            impl_->hasPeerEndpoint = true;
                            impl_->lastPeerSeenMs = tNow;
                            impl_->snap.opponentConnected = true;
                            impl_->snap.status = P2PStatus::InMatch;
                            impl_->snap.reconnectRemainingSec = 0.0f;
                            impl_->snap.reconnectedFlag = true;
                        } else if (type == "JOIN_ERR" && impl_->snap.role == P2PRole::Guest &&
                                   impl_->snap.status == P2PStatus::Searching) {
                            if (!msgUid.empty() && !impl_->snap.roomUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            std::string reason = j.value("reason", "");
                            impl_->snap.status = P2PStatus::Error;
                            if (reason == "VERSION_MISMATCH") {
                                std::string hv = j.value("hostVersion", "?");
                                impl_->snap.versionMismatchError = true;
                                impl_->snap.mismatchOpponentVersion = hv;
                                impl_->snap.errorMessage = trFmt("err.p2p.version_mismatch", {impl_->appVersion, hv});
                            } else if (reason == "ROOM_FULL") {
                                impl_->snap.errorMessage = tr("err.p2p.full");
                            } else if (reason == "DUP_NAME") {
                                impl_->snap.errorMessage = tr("err.p2p.dup_name");
                            } else {
                                impl_->snap.errorMessage = tr("err.p2p.generic");
                            }
                        } else if (type == "DISCOVER_ACK" && impl_->snap.role == P2PRole::Guest &&
                                   impl_->snap.status == P2PStatus::Searching && !impl_->joinReqSent) {
                            if (j.value("roomCode", "") != impl_->snap.roomCode) continue;
                            std::string rUid = msgUid;
                            if (rUid.empty()) rUid = senderIp->toString() + ":" + std::to_string(senderPort);

                            int64_t echoTs = j.value("echoTs", int64_t(0));
                            int rtt = static_cast<int>(tNow - echoTs) + simLat;
                            if (rtt < 1) rtt = 1;

                            DiscoveredRoom rm;
                            rm.roomUid = rUid;
                            rm.roomCode = impl_->snap.roomCode;
                            rm.hostName = j.value("hostName", "");
                            rm.hostPlatform = j.value("hostPlatform", "Unknown");
                            rm.hostIp = senderIp->toString();
                            rm.appVersion = j.value("appVersion", "1.x");
                            rm.hostGamePort = j.value("hostGamePort", static_cast<unsigned short>(0));
                            rm.pingMs = rtt;
                            rm.isFull = j.value("isFull", false);
                            rm.dupName = j.value("dupName", false) ||
                                         areNamesEqualCaseSensitive(rm.hostName, impl_->snap.myName);
                            rm.versionMismatch = !Impl::versionsMatch(rm.appVersion, impl_->appVersion);
                            if (j.contains("config")) rm.config = jsonToMatchConfig(j["config"]);

                            bool foundExisting = false;
                            for (auto& ex : impl_->snap.discoveredRooms) {
                                if (ex.roomUid == rUid) {
                                    ex = rm;
                                    foundExisting = true;
                                    break;
                                }
                            }
                            if (!foundExisting) {
                                impl_->snap.discoveredRooms.push_back(rm);
                                if (impl_->firstAckMs == 0) impl_->firstAckMs = tNow;
                            }
                        } else if (type == "JOIN_REQ" && impl_->snap.role == P2PRole::Host) {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            std::string guestName = j.value("playerName", "");
                            std::string guestPlatform = j.value("playerPlatform", "Unknown");
                            std::string guestVer = j.value("appVersion", "");
                            if (guestVer.empty() || !Impl::versionsMatch(guestVer, impl_->appVersion)) {
                                impl_->snap.peerVersionMismatchNotice = guestVer.empty() ? "1.x" : guestVer;
                                nlohmann::json err = {
                                    {"type", "JOIN_ERR"},
                                    {"roomUid", impl_->snap.roomUid},
                                    {"reason", "VERSION_MISMATCH"},
                                    {"hostVersion", impl_->appVersion},
                                };
                                impl_->sendJson(impl_->gameSock, err, *senderIp, senderPort);
                                continue;
                            }
                            if (impl_->snap.opponentConnected) {
                                nlohmann::json err = {{"type", "JOIN_ERR"}, {"roomUid", impl_->snap.roomUid}, {"reason", "ROOM_FULL"}};
                                impl_->sendJson(impl_->gameSock, err, *senderIp, senderPort);
                                continue;
                            }
                            if (areNamesEqualCaseSensitive(guestName, impl_->snap.myName)) {
                                nlohmann::json err = {{"type", "JOIN_ERR"}, {"roomUid", impl_->snap.roomUid}, {"reason", "DUP_NAME"}};
                                impl_->sendJson(impl_->gameSock, err, *senderIp, senderPort);
                                continue;
                            }
                            impl_->peerIp = *senderIp;
                            impl_->peerGamePort = senderPort;
                            impl_->hasPeerEndpoint = true;
                            impl_->snap.peerIpStr = senderIp->toString();
                            impl_->snap.peerGamePort = senderPort;
                            impl_->snap.opponentConnected = true;
                            impl_->snap.opponentName = guestName;
                            impl_->snap.opponentPlatform = guestPlatform;
                            impl_->snap.opponentPingMs = j.value("pingMs", 1);
                            impl_->snap.status = P2PStatus::InLobby;
                            impl_->lastPeerSeenMs = tNow;

                            nlohmann::json joinOk = {
                                {"type", "JOIN_OK"},
                                {"proto", kProtocolVersion},
                                {"roomUid", impl_->snap.roomUid},
                                {"hostName", impl_->snap.myName},
                                {"hostPlatform", impl_->snap.myPlatform},
                                {"config", matchConfigToJson(impl_->snap.lobbyConfig)},
                            };
                            impl_->sendJson(impl_->gameSock, joinOk, impl_->peerIp, impl_->peerGamePort);
                        } else if (type == "JOIN_OK" && impl_->snap.role == P2PRole::Guest) {
                            if (!msgUid.empty() && !impl_->snap.roomUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            if (!msgUid.empty()) impl_->snap.roomUid = msgUid;
                            impl_->snap.opponentConnected = true;
                            impl_->snap.opponentName = j.value("hostName", impl_->snap.opponentName);
                            impl_->snap.opponentPlatform = j.value("hostPlatform", impl_->snap.opponentPlatform);
                            impl_->snap.lobbyConfig = jsonToMatchConfig(j["config"]);
                            impl_->snap.status = P2PStatus::InLobby;
                            impl_->lastPeerSeenMs = tNow;
                        } else if (type == "CONFIG_SYNC" && impl_->snap.role == P2PRole::Guest) {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            impl_->snap.lobbyConfig = jsonToMatchConfig(j["config"]);
                            impl_->lastPeerSeenMs = tNow;
                        } else if (type == "START_MATCH") {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            impl_->snap.lobbyConfig = jsonToMatchConfig(j["config"]);
                            impl_->snap.status = P2PStatus::InMatch;
                            impl_->snap.matchStarted = true;
                            impl_->snap.returnToLobbyRequested = false;
                            impl_->snap.remoteState = RemoteGameState{};
                            impl_->snap.disconnectReason = P2PDisconnectReason::None;
                            impl_->snap.reconnectRemainingSec = 0.0f;
                            impl_->snap.reconnectedFlag = false;
                            impl_->snap.hasRestoredEngines = false;
                            impl_->snap.pauseJustResumed = false;
                            impl_->resetPauseStateLocked();
                            impl_->lastPeerSeenMs = tNow;
                        } else if (type == "RETURN_LOBBY") {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            impl_->snap.status = P2PStatus::InLobby;
                            impl_->snap.returnToLobbyRequested = true;
                            impl_->snap.matchStarted = false;
                            impl_->snap.remoteState = RemoteGameState{};
                            impl_->resetPauseStateLocked();
                            impl_->snap.pauseJustResumed = false;
                            impl_->lastPeerSeenMs = tNow;
                        } else if (type == "DISCONNECT_ABRUPT") {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            triggerDisconnectDuringMatch(tNow);
                        } else if (type == "LEAVE_ROOM") {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            if (impl_->snap.status == P2PStatus::InMatch) {
                                triggerDisconnectDuringMatch(tNow);
                            } else {
                                impl_->lastPeerSeenMs = tNow;
                                impl_->snap.opponentConnected = false;
                                impl_->snap.opponentName.clear();
                                impl_->snap.opponentPlatform.clear();
                                impl_->hasPeerEndpoint = false;
                                impl_->snap.peerLeft = true;
                                if (impl_->snap.role == P2PRole::Host) {
                                    impl_->snap.status = P2PStatus::Hosting;
                                } else {
                                    impl_->snap.status = P2PStatus::Error;
                                    impl_->snap.errorMessage = tr("err.p2p.host_left");
                                }
                            }
                        } else if (type == "PAUSE_REQ" && impl_->snap.status == P2PStatus::InMatch) {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            impl_->lastPeerSeenMs = tNow;
                            if (impl_->snap.lobbyConfig.pauseConfirmWaitSec > 0) {
                                if (impl_->snap.pausePhase == P2PPausePhase::None) {
                                    if (impl_->snap.pauseRequestedByMe) {
                                        impl_->snap.pauseRequestedByOpp = true;
                                        impl_->snap.pausePhase = P2PPausePhase::Paused;
                                        impl_->snap.myResumeReady = false;
                                        impl_->snap.oppResumeReady = false;
                                        impl_->sendPauseSyncLocked("PAUSE_ACK");
                                    } else {
                                        impl_->snap.pauseRequestedByOpp = true;
                                        impl_->snap.pausePhase = P2PPausePhase::WaitingConfirm;
                                        impl_->snap.pauseConfirmRemainingSec =
                                            j.value("remSec", static_cast<float>(impl_->snap.lobbyConfig.pauseConfirmWaitSec));
                                    }
                                } else if (impl_->snap.pausePhase == P2PPausePhase::WaitingConfirm &&
                                           impl_->snap.pauseRequestedByMe) {
                                    impl_->snap.pauseRequestedByOpp = true;
                                    impl_->snap.pausePhase = P2PPausePhase::Paused;
                                    impl_->snap.myResumeReady = false;
                                    impl_->snap.oppResumeReady = false;
                                    impl_->sendPauseSyncLocked("PAUSE_ACK");
                                }
                            }
                        } else if (type == "PAUSE_ACK" && impl_->snap.status == P2PStatus::InMatch) {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            impl_->lastPeerSeenMs = tNow;
                            impl_->snap.pauseRequestedByOpp = true;
                            if (impl_->snap.pausePhase != P2PPausePhase::Paused) {
                                impl_->snap.pausePhase = P2PPausePhase::Paused;
                                impl_->snap.myResumeReady = false;
                                impl_->snap.oppResumeReady = false;
                            }
                        } else if (type == "RESUME_READY" && impl_->snap.status == P2PStatus::InMatch) {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            impl_->lastPeerSeenMs = tNow;
                            if (impl_->snap.pausePhase == P2PPausePhase::Paused) {
                                impl_->snap.oppResumeReady = true;
                                if (impl_->snap.myResumeReady) {
                                    impl_->resetPauseStateLocked();
                                    impl_->snap.pauseJustResumed = true;
                                    impl_->sendPauseSyncLocked("RESUME_GO");
                                }
                            }
                        } else if (type == "RESUME_GO" && impl_->snap.status == P2PStatus::InMatch) {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            impl_->lastPeerSeenMs = tNow;
                            if (impl_->snap.pausePhase == P2PPausePhase::Paused) {
                                impl_->resetPauseStateLocked();
                                impl_->snap.pauseJustResumed = true;
                            }
                        } else if (type == "PING") {
                            if (!msgUid.empty() && !impl_->snap.roomUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            impl_->lastPeerSeenMs = tNow;
                            impl_->snap.opponentPingMs = j.value("senderPing", impl_->snap.opponentPingMs);
                            nlohmann::json pong = {
                                {"type", "PONG"},
                                {"roomUid", impl_->snap.roomUid},
                                {"ts", j.value("ts", int64_t(0))},
                                {"senderPing", impl_->snap.myPingMs},
                            };
                            if (impl_->hasPeerEndpoint) {
                                impl_->sendJson(impl_->gameSock, pong, impl_->peerIp, impl_->peerGamePort);
                            }
                        } else if (type == "PONG") {
                            if (!msgUid.empty() && !impl_->snap.roomUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            impl_->lastPeerSeenMs = tNow;
                            int64_t sentTs = j.value("ts", int64_t(0));
                            int rtt = static_cast<int>(tNow - sentTs) + simLat;
                            if (rtt < 1) rtt = 1;
                            impl_->snap.myPingMs = rtt;
                            impl_->snap.opponentPingMs = j.value("senderPing", impl_->snap.opponentPingMs);
                        } else if (type == "STATE_SYNC") {
                            if (!msgUid.empty() && msgUid != impl_->snap.roomUid) continue;
                            impl_->lastPeerSeenMs = tNow;
                            RemoteGameState rs;
                            rs.valid = true;
                            rs.score = j.value("score", 0);
                            rs.remainingSeconds = j.value("rem", 0.0f);
                            rs.outcome = static_cast<GameOutcome>(j.value("outcome", 0));
                            rs.dir = static_cast<Direction>(j.value("dir", 3));
                            rs.hasFood = j.value("hasFood", true);
                            rs.food = {j.value("fx", 0), j.value("fy", 0)};
                            rs.pingMs = j.value("ping", 1);
                            impl_->snap.opponentPingMs = rs.pingMs;

                            if (j.contains("steps") && j["steps"].is_string() && j.contains("hx") && j.contains("hy")) {
                                rs.body = decodeCompactSteps(
                                    j.value("hx", 0), j.value("hy", 0), j.value("steps", ""));
                            } else if (j.contains("body") && j["body"].is_array()) {
                                for (const auto& pt : j["body"]) {
                                    if (pt.is_array() && pt.size() == 2) {
                                        rs.body.push_back({pt[0].get<int>(), pt[1].get<int>()});
                                    }
                                }
                            }
                            impl_->snap.remoteState = std::move(rs);
                        }
                    } catch (...) {
                    }
                }
            }

            // 4. Periodic PING, STATE_SYNC, and PAUSE_SYNC while connected
            if (impl_->hasPeerEndpoint && impl_->boundGamePort != 0) {
                int pingInterval = (impl_->snap.status == P2PStatus::InMatch) ? 300 : 650;
                if (tNow - impl_->lastPingSentMs >= pingInterval) {
                    impl_->lastPingSentMs = tNow;
                    nlohmann::json ping = {
                        {"type", "PING"},
                        {"roomUid", impl_->snap.roomUid},
                        {"ts", tNow},
                        {"senderPing", impl_->snap.myPingMs},
                    };
                    impl_->sendJson(impl_->gameSock, ping, impl_->peerIp, impl_->peerGamePort);
                }

                if (impl_->snap.status == P2PStatus::InMatch && impl_->hasLocalStateToSend &&
                    (tNow - impl_->lastStateSentMs >= 28)) {
                    impl_->lastStateSentMs = tNow;
                    const auto& c = impl_->localStateCache;
                    nlohmann::json sync = {
                        {"type", "STATE_SYNC"},
                        {"roomUid", impl_->snap.roomUid},
                        {"score", c.score},
                        {"rem", c.remainingSeconds},
                        {"outcome", static_cast<int>(c.outcome)},
                        {"dir", static_cast<int>(c.dir)},
                        {"hasFood", c.hasFood},
                        {"fx", c.food.x},
                        {"fy", c.food.y},
                        {"ping", impl_->snap.myPingMs},
                    };
                    std::string compactSteps = encodeCompactSteps(c.body);
                    if (!c.body.empty() && !compactSteps.empty()) {
                        sync["hx"] = c.body.front().x;
                        sync["hy"] = c.body.front().y;
                        sync["steps"] = compactSteps;
                    } else {
                        nlohmann::json arr = nlohmann::json::array();
                        for (const auto& seg : c.body) {
                            arr.push_back({seg.x, seg.y});
                        }
                        sync["body"] = arr;
                    }
                    impl_->sendJson(impl_->gameSock, sync, impl_->peerIp, impl_->peerGamePort);
                }

                if (impl_->snap.status == P2PStatus::InMatch &&
                    impl_->snap.pausePhase != P2PPausePhase::None &&
                    (tNow - impl_->lastPauseSyncMs >= 250)) {
                    impl_->lastPauseSyncMs = tNow;
                    if (impl_->snap.pausePhase == P2PPausePhase::WaitingConfirm && impl_->snap.pauseRequestedByMe) {
                        impl_->sendPauseSyncLocked("PAUSE_REQ");
                    } else if (impl_->snap.pausePhase == P2PPausePhase::Paused) {
                        if (impl_->snap.myResumeReady) {
                            impl_->sendPauseSyncLocked("RESUME_READY");
                        } else {
                            impl_->sendPauseSyncLocked("PAUSE_ACK");
                        }
                    }
                }

                // Peer timeout detection (faster during active match so disconnect UI responds crisply)
                int timeoutLimit = (impl_->snap.status == P2PStatus::InMatch)
                                       ? kMatchPeerTimeoutMs
                                       : kLobbyPeerTimeoutMs;
                if (impl_->lastPeerSeenMs > 0 && tNow - impl_->lastPeerSeenMs > timeoutLimit) {
                    if (impl_->snap.status == P2PStatus::InMatch) {
                        triggerDisconnectDuringMatch(tNow);
                    } else {
                        impl_->hasPeerEndpoint = false;
                        impl_->snap.opponentConnected = false;
                        impl_->snap.opponentName.clear();
                        impl_->snap.opponentPlatform.clear();
                        impl_->snap.peerLeft = true;
                        if (impl_->snap.role == P2PRole::Host) {
                            impl_->snap.status = P2PStatus::Hosting;
                        } else {
                            impl_->snap.status = P2PStatus::Error;
                            impl_->snap.errorMessage = tr("err.p2p.host_left");
                        }
                    }
                }
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

} // namespace snake
