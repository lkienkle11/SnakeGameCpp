#include "Network/P2PManager.hpp"
#include "Core/I18n.hpp"
#include "Core/Utf8Utils.hpp"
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

nlohmann::json matchConfigToJson(const MatchConfig& c) {
    return {
        {"timeMode", static_cast<int>(c.timeMode)},
        {"timeSource", static_cast<int>(c.timeSource)},
        {"customMinutes", c.customMinutes},
        {"customSeconds", c.customSeconds},
        {"foodMode", static_cast<int>(c.foodMode)},
        {"snakeLevel", static_cast<int>(c.snakeLevel)},
        {"mapSize", static_cast<int>(c.mapSize)},
        {"mapLevel", static_cast<int>(c.mapLevel)},
        {"seed", c.seed},
    };
}

MatchConfig jsonToMatchConfig(const nlohmann::json& j) {
    MatchConfig c;
    c.timeMode = static_cast<TimeMode>(j.value("timeMode", 0));
    c.timeSource = static_cast<TimeSource>(j.value("timeSource", 0));
    c.customMinutes = j.value("customMinutes", 2);
    c.customSeconds = j.value("customSeconds", 0);
    c.foodMode = static_cast<FoodMode>(j.value("foodMode", 0));
    c.snakeLevel = static_cast<Difficulty>(j.value("snakeLevel", 1));
    c.mapSize = static_cast<MapSize>(j.value("mapSize", 1));
    c.mapLevel = static_cast<Difficulty>(j.value("mapLevel", 0));
    c.seed = j.value("seed", 0u);
    return c;
}

std::string generate6DigitCode() {
    std::random_device rd;
    std::mt19937 rng(rd());
    std::uniform_int_distribution<int> dist(100000, 999999);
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
    int searchTimeoutMs = P2PManager::kDefaultSearchTimeoutMs;
    int64_t lastProbeMs = 0;
    int64_t lastAnnounceMs = 0;
    int64_t lastPingSentMs = 0;
    int64_t lastPeerSeenMs = 0;
    int64_t lastStateSentMs = 0;

    bool hasLocalStateToSend = false;
    RemoteGameState localStateCache;
    std::atomic<int> simExtraLatencyMs{0};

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

    void resetLocked() {
        snap = P2PSnapshot{};
        hasPeerEndpoint = false;
        peerIp = sf::IpAddress::LocalHost;
        peerGamePort = 0;
        hasLocalStateToSend = false;
        localStateCache = RemoteGameState{};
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
    }
};

P2PManager::P2PManager() : impl_(new Impl()) {}

P2PManager::~P2PManager() {
    leaveRoom();
    delete impl_;
    impl_ = nullptr;
}

bool P2PManager::createRoom(const std::string& myName, uint16_t preferredDiscoveryPort) {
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

    impl_->snap = P2PSnapshot{};
    impl_->snap.role = P2PRole::Host;
    impl_->snap.status = P2PStatus::Hosting;
    impl_->snap.roomCode = generate6DigitCode();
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
    impl_->lastAnnounceMs = 0; // trigger immediate HOST_ANNOUNCE beacon on first worker tick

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

    // Try binding a guest announcement listener on discovery port so Host beacons
    // can bypass strict Host-side inbound firewall rules (e.g. Windows Public Wi-Fi).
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
    impl_->lastProbeMs = 0;

    startWorker();
    return true;
}

void P2PManager::leaveRoom() {
    {
        std::lock_guard<std::mutex> lk(impl_->mtx);
        if (impl_->hasPeerEndpoint && impl_->boundGamePort != 0) {
            nlohmann::json msg = {{"type", "LEAVE_ROOM"}};
            impl_->sendJson(impl_->gameSock, msg, impl_->peerIp, impl_->peerGamePort);
        }
    }
    stopWorker();
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->resetLocked();
}

void P2PManager::updateLobbyConfig(const MatchConfig& cfg) {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->snap.lobbyConfig = cfg;
    if (impl_->snap.role == P2PRole::Host && impl_->hasPeerEndpoint) {
        nlohmann::json msg = {{"type", "CONFIG_SYNC"}, {"config", matchConfigToJson(cfg)}};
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

    if (impl_->hasPeerEndpoint) {
        nlohmann::json msg = {{"type", "START_MATCH"}, {"config", matchConfigToJson(finalCfg)}};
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
                                       Direction dir) {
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
    impl_->hasLocalStateToSend = true;
}

void P2PManager::requestReturnToLobby() {
    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->snap.status = P2PStatus::InLobby;
    impl_->snap.returnToLobbyRequested = true;
    impl_->snap.matchStarted = false;
    impl_->snap.remoteState = RemoteGameState{};
    if (impl_->hasPeerEndpoint) {
        nlohmann::json msg = {{"type", "RETURN_LOBBY"}};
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

void P2PManager::setSimulatedExtraLatencyMs(int ms) {
    impl_->simExtraLatencyMs.store(ms < 0 ? 0 : ms);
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

        if (impl_->snap.opponentConnected) {
            nlohmann::json err = {{"type", "JOIN_ERR"}, {"reason", "ROOM_FULL"}};
            impl_->sendJson(replySock, err, senderIp, senderPort);
            impl_->sendJson(impl_->gameSock, err, senderIp, senderPort);
            return;
        }
        if (areNamesEqualCaseSensitive(guestName, impl_->snap.myName)) {
            nlohmann::json err = {{"type", "JOIN_ERR"}, {"reason", "DUP_NAME"}};
            impl_->sendJson(replySock, err, senderIp, senderPort);
            impl_->sendJson(impl_->gameSock, err, senderIp, senderPort);
            return;
        }
        if (simLat > kMaxAllowedPingMs) {
            std::this_thread::sleep_for(std::chrono::milliseconds(simLat));
        }
        nlohmann::json ok = {
            {"type", "DISCOVER_ACK"},
            {"proto", kProtocolVersion},
            {"roomCode", impl_->snap.roomCode},
            {"hostName", impl_->snap.myName},
            {"hostPlatform", impl_->snap.myPlatform},
            {"hostGamePort", impl_->boundGamePort},
            {"echoTs", probeTs},
            {"config", matchConfigToJson(impl_->snap.lobbyConfig)},
        };
        impl_->sendJson(replySock, ok, senderIp, senderPort);
        impl_->sendJson(impl_->gameSock, ok, senderIp, senderPort);
    };

    while (impl_->running.load()) {
        const int64_t tNow = nowMs();

        int simLat = impl_->simExtraLatencyMs.load();
        if (simLat > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(std::min(simLat, 50)));
        }

        {
            std::lock_guard<std::mutex> lk(impl_->mtx);

            // 1. Host active beaconing (wakes macOS firewall prompt immediately + punches Windows UnicastResponseToMulticast)
            if (impl_->snap.role == P2PRole::Host && impl_->snap.status == P2PStatus::Hosting &&
                !impl_->snap.opponentConnected && impl_->boundGamePort != 0) {
                if (tNow - impl_->lastAnnounceMs >= 280) {
                    impl_->lastAnnounceMs = tNow;
                    nlohmann::json announce = {
                        {"type", "HOST_ANNOUNCE"},
                        {"proto", kProtocolVersion},
                        {"roomCode", impl_->snap.roomCode},
                        {"hostName", impl_->snap.myName},
                        {"hostPlatform", impl_->snap.myPlatform},
                        {"hostGamePort", impl_->boundGamePort},
                        {"config", matchConfigToJson(impl_->snap.lobbyConfig)},
                    };
                    // Emit from gameSock so stateful firewalls permit unicast replies directly back to boundGamePort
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
                        if (j.value("type", "") == "DISCOVER") {
                            handleDiscoverMsg(j, *senderIp, senderPort, impl_->discoverySock, simLat);
                        }
                    } catch (...) {
                    }
                }
            }

            // 2. Guest searching broadcast/subnet-broadcast/multicast/direct-IP probe
            if (impl_->snap.role == P2PRole::Guest && impl_->snap.status == P2PStatus::Searching) {
                int elapsed = static_cast<int>(tNow - impl_->joinStartMs);
                impl_->snap.searchElapsedMs = elapsed;
                if (elapsed > impl_->searchTimeoutMs) {
                    impl_->snap.status = P2PStatus::Error;
                    impl_->snap.errorMessage = tr("err.p2p.not_found");
                } else {
                    // Check guestListenSock for Host HOST_ANNOUNCE beacons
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
                                            {"roomCode", impl_->snap.roomCode},
                                            {"playerName", impl_->snap.myName},
                                            {"playerPlatform", impl_->snap.myPlatform},
                                            {"ts", tNow},
                                        };
                                        // Punch directly to Host's active gameSock (bypasses Public Wi-Fi discovery port blocks)
                                        impl_->sendJson(impl_->gameSock, probe, *senderIp, hostGamePort);
                                    }
                                }
                            } catch (...) {
                            }
                        }
                    }

                    if (tNow - impl_->lastProbeMs >= 220) {
                        impl_->lastProbeMs = tNow;
                        nlohmann::json probe = {
                            {"type", "DISCOVER"},
                            {"proto", kProtocolVersion},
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

                        if (type == "DISCOVER" && impl_->snap.role == P2PRole::Host) {
                            handleDiscoverMsg(j, *senderIp, senderPort, impl_->gameSock, simLat);
                        } else if (type == "HOST_ANNOUNCE" && impl_->snap.role == P2PRole::Guest &&
                                   impl_->snap.status == P2PStatus::Searching &&
                                   j.value("roomCode", "") == impl_->snap.roomCode) {
                            unsigned short hostGamePort = j.value("hostGamePort", static_cast<unsigned short>(0));
                            if (hostGamePort != 0) {
                                nlohmann::json probe = {
                                    {"type", "DISCOVER"},
                                    {"proto", kProtocolVersion},
                                    {"roomCode", impl_->snap.roomCode},
                                    {"playerName", impl_->snap.myName},
                                    {"playerPlatform", impl_->snap.myPlatform},
                                    {"ts", tNow},
                                };
                                impl_->sendJson(impl_->gameSock, probe, *senderIp, hostGamePort);
                            }
                        } else if (type == "JOIN_ERR" && impl_->snap.role == P2PRole::Guest &&
                                   impl_->snap.status == P2PStatus::Searching) {
                            std::string reason = j.value("reason", "");
                            impl_->snap.status = P2PStatus::Error;
                            if (reason == "ROOM_FULL") {
                                impl_->snap.errorMessage = tr("err.p2p.full");
                            } else if (reason == "DUP_NAME") {
                                impl_->snap.errorMessage = tr("err.p2p.dup_name");
                            } else {
                                impl_->snap.errorMessage = tr("err.p2p.generic");
                            }
                        } else if (type == "DISCOVER_ACK" && impl_->snap.role == P2PRole::Guest &&
                                   impl_->snap.status == P2PStatus::Searching) {
                            int64_t echoTs = j.value("echoTs", int64_t(0));
                            int rtt = static_cast<int>(tNow - echoTs) + simLat;
                            if (rtt < 1) rtt = 1;
                            std::string hostName = j.value("hostName", "");
                            std::string hostPlatform = j.value("hostPlatform", "Unknown");

                            if (areNamesEqualCaseSensitive(hostName, impl_->snap.myName)) {
                                impl_->snap.status = P2PStatus::Error;
                                impl_->snap.errorMessage = tr("err.p2p.dup_name");
                                continue;
                            }
                            if (rtt > kMaxAllowedPingMs) {
                                impl_->snap.status = P2PStatus::Error;
                                impl_->snap.errorMessage = tr("err.p2p.ping");
                                continue;
                            }

                            unsigned short hostGamePort = j.value("hostGamePort", static_cast<unsigned short>(0));
                            impl_->peerIp = *senderIp;
                            impl_->peerGamePort = hostGamePort;
                            impl_->hasPeerEndpoint = true;
                            impl_->snap.opponentName = hostName;
                            impl_->snap.opponentPlatform = hostPlatform;
                            impl_->snap.myPingMs = rtt;
                            impl_->snap.lobbyConfig = jsonToMatchConfig(j["config"]);

                            nlohmann::json joinReq = {
                                {"type", "JOIN_REQ"},
                                {"proto", kProtocolVersion},
                                {"roomCode", impl_->snap.roomCode},
                                {"playerName", impl_->snap.myName},
                                {"playerPlatform", impl_->snap.myPlatform},
                                {"pingMs", rtt},
                            };
                            impl_->sendJson(impl_->gameSock, joinReq, impl_->peerIp, impl_->peerGamePort);
                        } else if (type == "JOIN_REQ" && impl_->snap.role == P2PRole::Host) {
                            std::string guestName = j.value("playerName", "");
                            std::string guestPlatform = j.value("playerPlatform", "Unknown");
                            if (impl_->snap.opponentConnected) {
                                nlohmann::json err = {{"type", "JOIN_ERR"}, {"reason", "ROOM_FULL"}};
                                impl_->sendJson(impl_->gameSock, err, *senderIp, senderPort);
                                continue;
                            }
                            if (areNamesEqualCaseSensitive(guestName, impl_->snap.myName)) {
                                nlohmann::json err = {{"type", "JOIN_ERR"}, {"reason", "DUP_NAME"}};
                                impl_->sendJson(impl_->gameSock, err, *senderIp, senderPort);
                                continue;
                            }
                            impl_->peerIp = *senderIp;
                            impl_->peerGamePort = senderPort;
                            impl_->hasPeerEndpoint = true;
                            impl_->snap.opponentConnected = true;
                            impl_->snap.opponentName = guestName;
                            impl_->snap.opponentPlatform = guestPlatform;
                            impl_->snap.opponentPingMs = j.value("pingMs", 1);
                            impl_->snap.status = P2PStatus::InLobby;
                            impl_->lastPeerSeenMs = tNow;

                            nlohmann::json joinOk = {
                                {"type", "JOIN_OK"},
                                {"proto", kProtocolVersion},
                                {"hostName", impl_->snap.myName},
                                {"hostPlatform", impl_->snap.myPlatform},
                                {"config", matchConfigToJson(impl_->snap.lobbyConfig)},
                            };
                            impl_->sendJson(impl_->gameSock, joinOk, impl_->peerIp, impl_->peerGamePort);
                        } else if (type == "JOIN_OK" && impl_->snap.role == P2PRole::Guest) {
                            impl_->snap.opponentConnected = true;
                            impl_->snap.opponentName = j.value("hostName", impl_->snap.opponentName);
                            impl_->snap.opponentPlatform = j.value("hostPlatform", impl_->snap.opponentPlatform);
                            impl_->snap.lobbyConfig = jsonToMatchConfig(j["config"]);
                            impl_->snap.status = P2PStatus::InLobby;
                            impl_->lastPeerSeenMs = tNow;
                        } else if (type == "CONFIG_SYNC" && impl_->snap.role == P2PRole::Guest) {
                            impl_->snap.lobbyConfig = jsonToMatchConfig(j["config"]);
                            impl_->lastPeerSeenMs = tNow;
                        } else if (type == "START_MATCH") {
                            impl_->snap.lobbyConfig = jsonToMatchConfig(j["config"]);
                            impl_->snap.status = P2PStatus::InMatch;
                            impl_->snap.matchStarted = true;
                            impl_->snap.returnToLobbyRequested = false;
                            impl_->snap.remoteState = RemoteGameState{};
                            impl_->lastPeerSeenMs = tNow;
                        } else if (type == "RETURN_LOBBY") {
                            impl_->snap.status = P2PStatus::InLobby;
                            impl_->snap.returnToLobbyRequested = true;
                            impl_->snap.matchStarted = false;
                            impl_->snap.remoteState = RemoteGameState{};
                            impl_->lastPeerSeenMs = tNow;
                        } else if (type == "LEAVE_ROOM") {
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
                        } else if (type == "PING") {
                            impl_->lastPeerSeenMs = tNow;
                            impl_->snap.opponentPingMs = j.value("senderPing", impl_->snap.opponentPingMs);
                            nlohmann::json pong = {
                                {"type", "PONG"},
                                {"ts", j.value("ts", int64_t(0))},
                                {"senderPing", impl_->snap.myPingMs},
                            };
                            if (impl_->hasPeerEndpoint) {
                                impl_->sendJson(impl_->gameSock, pong, impl_->peerIp, impl_->peerGamePort);
                            }
                        } else if (type == "PONG") {
                            impl_->lastPeerSeenMs = tNow;
                            int64_t sentTs = j.value("ts", int64_t(0));
                            int rtt = static_cast<int>(tNow - sentTs) + simLat;
                            if (rtt < 1) rtt = 1;
                            impl_->snap.myPingMs = rtt;
                            impl_->snap.opponentPingMs = j.value("senderPing", impl_->snap.opponentPingMs);
                        } else if (type == "STATE_SYNC") {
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
                            } else if (j.contains("body") && j.is_object() == false && j["body"].is_array()) {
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

            // 4. Periodic PING & STATE_SYNC while connected
            if (impl_->hasPeerEndpoint && impl_->boundGamePort != 0) {
                if (tNow - impl_->lastPingSentMs >= 650) {
                    impl_->lastPingSentMs = tNow;
                    nlohmann::json ping = {
                        {"type", "PING"},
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

                // Peer timeout detection (8 seconds without packets)
                if (impl_->lastPeerSeenMs > 0 && tNow - impl_->lastPeerSeenMs > 8000) {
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

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

} // namespace snake
