#include "Network/P2PManager.hpp"
#include "Core/I18n.hpp"
#include "Core/Utf8Utils.hpp"
#include <SFML/Network/IpAddress.hpp>
#include <SFML/Network/UdpSocket.hpp>
#include <algorithm>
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
#endif

namespace snake {

namespace {

using Clock = std::chrono::steady_clock;

int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               Clock::now().time_since_epoch())
        .count();
}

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

void enumerateInterfaces(std::vector<std::string>& outIps, std::vector<std::string>& outBroadcasts) {
    std::set<std::string> ips;
    std::set<std::string> bcasts;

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
        for (auto* ad = addrs; ad != nullptr; ad = ad->Next) {
            if (ad->OperStatus != IfOperStatusUp) continue;
            if (ad->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            for (auto* ua = ad->FirstUnicastAddress; ua != nullptr; ua = ua->Next) {
                if (!ua->Address.lpSockaddr || ua->Address.lpSockaddr->sa_family != AF_INET) continue;
                auto* sin = reinterpret_cast<sockaddr_in*>(ua->Address.lpSockaddr);
                uint32_t ipHost = ntohl(sin->sin_addr.s_addr);
                if (ipHost == 0) continue;
                ips.insert(ipv4UintToString(ipHost));

                uint8_t prefix = ua->OnLinkPrefixLength;
                if (prefix > 0 && prefix < 32) {
                    uint32_t mask = 0xFFFFFFFFu << (32 - prefix);
                    uint32_t bcast = (ipHost & mask) | (~mask);
                    bcasts.insert(ipv4UintToString(bcast));
                }
            }
        }
    }
#else
    struct ifaddrs* ifaddr = nullptr;
    if (getifaddrs(&ifaddr) == 0) {
        for (struct ifaddrs* ifa = ifaddr; ifa != nullptr; ifa = ifa->ifa_next) {
            if (!ifa->ifa_addr || ifa->ifa_addr->sa_family != AF_INET) continue;
            if (!(ifa->ifa_flags & IFF_UP) || (ifa->ifa_flags & IFF_LOOPBACK)) continue;
            auto* sin = reinterpret_cast<sockaddr_in*>(ifa->ifa_addr);
            uint32_t ipHost = ntohl(sin->sin_addr.s_addr);
            if (ipHost == 0) continue;
            ips.insert(ipv4UintToString(ipHost));

            if (ifa->ifa_netmask && ifa->ifa_netmask->sa_family == AF_INET) {
                auto* maskSin = reinterpret_cast<sockaddr_in*>(ifa->ifa_netmask);
                uint32_t maskHost = ntohl(maskSin->sin_addr.s_addr);
                if (maskHost != 0 && maskHost != 0xFFFFFFFFu) {
                    uint32_t bcast = (ipHost & maskHost) | (~maskHost);
                    bcasts.insert(ipv4UintToString(bcast));
                }
            }
        }
        freeifaddrs(ifaddr);
    }
#endif

    outIps.assign(ips.begin(), ips.end());
    outBroadcasts.assign(bcasts.begin(), bcasts.end());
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
    std::vector<std::string> ips, bcasts;
    enumerateInterfaces(ips, bcasts);
    return ips;
}

std::vector<std::string> P2PManager::getDirectedBroadcastAddresses() {
    std::vector<std::string> ips, bcasts;
    enumerateInterfaces(ips, bcasts);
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
        else return ""; // Non-contiguous fallback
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

    sf::UdpSocket discoverySock;
    sf::UdpSocket gameSock;
    unsigned short boundDiscoveryPort = 0;
    unsigned short boundGamePort = 0;
    unsigned short guestTargetDiscoveryPort = 0;
    std::string optionalHostIp;
    std::vector<sf::IpAddress> probeTargets;

    P2PSnapshot snap;
    bool hasPeerEndpoint = false;
    sf::IpAddress peerIp = sf::IpAddress::LocalHost;
    unsigned short peerGamePort = 0;

    int64_t joinStartMs = 0;
    int64_t lastProbeMs = 0;
    int64_t lastPingSentMs = 0;
    int64_t lastPeerSeenMs = 0;
    int64_t lastStateSentMs = 0;

    bool hasLocalStateToSend = false;
    RemoteGameState localStateCache;
    std::atomic<int> simExtraLatencyMs{0};

    void sendJson(sf::UdpSocket& sock, const nlohmann::json& j, sf::IpAddress addr, unsigned short port) {
        std::string payload = j.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
        (void)sock.send(payload.data(), payload.size(), addr, port);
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
        boundDiscoveryPort = 0;
        boundGamePort = 0;
        guestTargetDiscoveryPort = 0;
        optionalHostIp.clear();
        probeTargets.clear();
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

    impl_->snap = P2PSnapshot{};
    impl_->snap.role = P2PRole::Host;
    impl_->snap.status = P2PStatus::Hosting;
    impl_->snap.roomCode = generate6DigitCode();
    impl_->snap.myName = myName;
    impl_->snap.myPlatform = currentPlatformName();
    impl_->snap.myPingMs = 1;

    auto ips = getLocalIPv4Addresses();
    if (!ips.empty()) {
        impl_->snap.localIpSummary = ips.front();
        for (size_t i = 1; i < ips.size() && i < 2; ++i) {
            impl_->snap.localIpSummary += " / " + ips[i];
        }
    } else {
        impl_->snap.localIpSummary = "127.0.0.1";
    }

    impl_->lastPingSentMs = nowMs();
    impl_->lastPeerSeenMs = 0;

    startWorker();
    return true;
}

bool P2PManager::joinRoom(const std::string& myName,
                          const std::string& roomCode,
                          uint16_t targetDiscoveryPort,
                          const std::string& optionalHostIp) {
    leaveRoom();

    std::lock_guard<std::mutex> lk(impl_->mtx);
    impl_->gameSock.setBlocking(false);
    if (impl_->gameSock.bind(sf::Socket::AnyPort) != sf::Socket::Status::Done) {
        impl_->snap.status = P2PStatus::Error;
        impl_->snap.errorMessage = tr("err.p2p.socket");
        return false;
    }
    impl_->boundGamePort = impl_->gameSock.getLocalPort();
    impl_->guestTargetDiscoveryPort = targetDiscoveryPort;
    impl_->optionalHostIp = optionalHostIp;

    impl_->probeTargets.clear();
    if (!optionalHostIp.empty()) {
        if (auto parsed = parseIPv4String(optionalHostIp)) {
            impl_->probeTargets.push_back(*parsed);
        }
    }
    impl_->probeTargets.push_back(sf::IpAddress::LocalHost);
    for (const auto& bcastStr : getDirectedBroadcastAddresses()) {
        if (auto parsed = parseIPv4String(bcastStr)) {
            impl_->probeTargets.push_back(*parsed);
        }
    }
    impl_->probeTargets.push_back(sf::IpAddress::Broadcast);

    impl_->snap = P2PSnapshot{};
    impl_->snap.role = P2PRole::Guest;
    impl_->snap.status = P2PStatus::Searching;
    impl_->snap.roomCode = roomCode;
    impl_->snap.myName = myName;
    impl_->snap.myPlatform = currentPlatformName();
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

    while (impl_->running.load()) {
        const int64_t tNow = nowMs();

        int simLat = impl_->simExtraLatencyMs.load();
        if (simLat > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(std::min(simLat, 50)));
        }

        {
            std::lock_guard<std::mutex> lk(impl_->mtx);

            // 1. Host discovery socket processing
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
                            std::string code = j.value("roomCode", "");
                            std::string guestName = j.value("playerName", "");
                            int64_t probeTs = j.value("ts", int64_t(0));
                            if (code != impl_->snap.roomCode) continue;

                            if (impl_->snap.opponentConnected) {
                                nlohmann::json err = {{"type", "JOIN_ERR"}, {"reason", "ROOM_FULL"}};
                                impl_->sendJson(impl_->discoverySock, err, *senderIp, senderPort);
                                continue;
                            }
                            if (areNamesEqualCaseSensitive(guestName, impl_->snap.myName)) {
                                nlohmann::json err = {{"type", "JOIN_ERR"}, {"reason", "DUP_NAME"}};
                                impl_->sendJson(impl_->discoverySock, err, *senderIp, senderPort);
                                continue;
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
                            impl_->sendJson(impl_->discoverySock, ok, *senderIp, senderPort);
                        }
                    } catch (...) {
                    }
                }
            }

            // 2. Guest searching broadcast/subnet-broadcast/direct-IP probe
            if (impl_->snap.role == P2PRole::Guest && impl_->snap.status == P2PStatus::Searching) {
                if (tNow - impl_->joinStartMs > 2800) {
                    impl_->snap.status = P2PStatus::Error;
                    impl_->snap.errorMessage = tr("err.p2p.not_found");
                } else if (tNow - impl_->lastProbeMs >= 220) {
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
                        for (const auto& addr : impl_->probeTargets) {
                            impl_->sendJson(impl_->gameSock, probe, addr, impl_->guestTargetDiscoveryPort);
                        }
                    } else {
                        for (int i = 0; i < kDiscoveryPortRange; ++i) {
                            unsigned short p = static_cast<unsigned short>(kDiscoveryPortBase + i);
                            for (const auto& addr : impl_->probeTargets) {
                                impl_->sendJson(impl_->gameSock, probe, addr, p);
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

                        if (type == "JOIN_ERR" && impl_->snap.role == P2PRole::Guest &&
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

            // 4. Periodic heartbeat PING & MTU-safe STATE_SYNC
            if (impl_->hasPeerEndpoint && impl_->snap.opponentConnected) {
                if (tNow - impl_->lastPingSentMs >= 450) {
                    impl_->lastPingSentMs = tNow;
                    nlohmann::json ping = {
                        {"type", "PING"},
                        {"ts", tNow},
                        {"senderPing", impl_->snap.myPingMs},
                    };
                    impl_->sendJson(impl_->gameSock, ping, impl_->peerIp, impl_->peerGamePort);
                }
                if (impl_->hasLocalStateToSend && (tNow - impl_->lastStateSentMs >= 45)) {
                    impl_->lastStateSentMs = tNow;
                    impl_->hasLocalStateToSend = false;
                    const auto& ls = impl_->localStateCache;
                    nlohmann::json st = {
                        {"type", "STATE_SYNC"},
                        {"score", ls.score},
                        {"rem", ls.remainingSeconds},
                        {"outcome", static_cast<int>(ls.outcome)},
                        {"dir", static_cast<int>(ls.dir)},
                        {"hasFood", ls.hasFood},
                        {"fx", ls.food.x},
                        {"fy", ls.food.y},
                        {"ping", impl_->snap.myPingMs},
                    };
                    std::string steps = encodeCompactSteps(ls.body);
                    if (!ls.body.empty() && (!steps.empty() || ls.body.size() == 1)) {
                        st["hx"] = ls.body.front().x;
                        st["hy"] = ls.body.front().y;
                        st["steps"] = steps;
                    } else {
                        nlohmann::json bodyArr = nlohmann::json::array();
                        for (const auto& p : ls.body) {
                            bodyArr.push_back({p.x, p.y});
                        }
                        st["body"] = bodyArr;
                    }
                    impl_->sendJson(impl_->gameSock, st, impl_->peerIp, impl_->peerGamePort);
                }
            }
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
}

} // namespace snake
