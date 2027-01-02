#include "transport.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <utility>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <bcrypt.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
#elif defined(__APPLE__)
#include <stdlib.h>
#endif
#endif

namespace pal4::launcher::lan {
namespace {
constexpr unsigned port = 42641;
#ifdef _WIN32
using Native = SOCKET;
using Length = int;
void closeSocket(SOCKET s) { closesocket(s); }
bool pending() {
    int n = WSAGetLastError();
    return n == WSAEWOULDBLOCK || n == WSAEINPROGRESS || n == WSAEINTR;
}
#else
using Native = int;
using Length = socklen_t;
void closeSocket(int s) { ::close(s); }
bool pending() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR || errno == EINPROGRESS; }
#endif
sockaddr_in endpoint(const std::string &ip) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    require(inet_pton(AF_INET, ip.c_str(), &a.sin_addr) == 1, "请输入有效的局域网 IPv4 地址");
    return a;
}
std::string dotted(const sockaddr_in &a) {
    char s[INET_ADDRSTRLEN]{};
    return inet_ntop(AF_INET, &a.sin_addr, s, sizeof s) ? s : "";
}
void waitFor(Native s, bool writing, const Checkpoint &check, Clock::time_point until) {
    for (;;) {
        check();
        require(Clock::now() < until, "局域网操作超时，请重试");
#ifdef _WIN32
        WSAPOLLFD p{s, static_cast<short>(writing ? POLLOUT : POLLIN), 0};
        int rc = WSAPoll(&p, 1, 100);
#else
        pollfd p{s, static_cast<short>(writing ? POLLOUT : POLLIN), 0};
        int rc = poll(&p, 1, 100);
#endif
        if (rc > 0)
            return;
        require(rc == 0 || pending(), "网络不可用");
    }
}
} // namespace
void require(bool ok, const char *error) {
    if (!ok)
        throw std::runtime_error(error);
}
void randomBytes(void *dest, std::size_t n) {
#ifdef _WIN32
    require(BCryptGenRandom(nullptr, static_cast<PUCHAR>(dest), static_cast<ULONG>(n),
                            BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0,
            "设备安全随机源不可用");
#elif defined(__SWITCH__)
    randomGet(dest, n);
#elif defined(__APPLE__)
    arc4random_buf(dest, n);
#else
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    require(fd >= 0, "设备安全随机源不可用");
    auto *p = static_cast<char *>(dest);
    while (n) {
        const auto count = ::read(fd, p, n);
        if (count < 0 && errno == EINTR)
            continue;
        if (count <= 0)
            break;
        n -= count;
        p += count;
    }
    close(fd);
    require(!n, "设备安全随机源不可用");
#endif
}
bool localAddress(std::string_view ip) {
    if (ip.size() > 15 || ip.find('\0') != ip.npos)
        return false;
    in_addr a{};
    if (inet_pton(AF_INET, std::string(ip).c_str(), &a) != 1)
        return false;
    const auto v = ntohl(a.s_addr);
    return v >> 24 == 10 || v >> 24 == 127 || v >> 20 == 0xac1 || v >> 16 == 0xc0a8 || v >> 16 == 0xa9fe ||
           v >> 22 == 0x191;
}
Network::Network() {
#ifdef _WIN32
    WSADATA d{};
    require(WSAStartup(MAKEWORD(2, 2), &d) == 0, "网络初始化失败");
#endif
}
Network::~Network() {
#ifdef _WIN32
    WSACleanup();
#endif
}
std::string Network::address() {
    // UDP connect only selects an interface; no packets are transmitted.
    Native s = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (s == static_cast<Native>(-1))
        return {};
    auto a = endpoint("192.168.0.1");
    Length size = sizeof a;
    bool ok = ::connect(s, reinterpret_cast<sockaddr *>(&a), size) == 0 &&
              getsockname(s, reinterpret_cast<sockaddr *>(&a), &size) == 0;
    closeSocket(s);
    return ok ? dotted(a) : std::string{};
}
Socket::Socket(std::intptr_t fd) : handle_(fd) {
    require(fd != -1, "无法创建局域网套接字");
    Native s = static_cast<Native>(fd);
#ifdef _WIN32
    u_long mode = 1;
    bool ready = ioctlsocket(s, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(s, F_GETFL, 0);
    bool ready = flags >= 0 && !fcntl(s, F_SETFL, flags | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
#endif
    if (!ready) {
        closeSocket(s);
        throw std::runtime_error("无法启用非阻塞网络");
    }
}
Socket::~Socket() {
    if (*this)
        closeSocket(static_cast<Native>(handle_));
}
Socket::Socket(Socket &&o) noexcept : handle_(std::exchange(o.handle_, -1)) {}
Socket Socket::bindPort(bool udp, const std::string &bindAddress) {
    auto a = endpoint(bindAddress);
    Socket out(::socket(AF_INET, udp ? SOCK_DGRAM : SOCK_STREAM, 0));
    auto s = static_cast<Native>(out.handle_);
    int yes = 1;
    if (udp)
        setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<char *>(&yes), sizeof yes);
#ifndef _WIN32
    else
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
#endif
    require(::bind(s, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0 && (udp || ::listen(s, 4) == 0),
            "无法监听局域网端口 42641，请检查权限或其他启动器");
    return out;
}
Socket Socket::connectTo(const std::string &ip, const Checkpoint &check, const std::string &bindAddress) {
    require(localAddress(ip), "仅允许连接局域网设备");
    auto a = endpoint(ip);
    Socket out(::socket(AF_INET, SOCK_STREAM, 0));
    auto s = static_cast<Native>(out.handle_);
    if (bindAddress != "0.0.0.0") {
        auto local = endpoint(bindAddress);
        local.sin_port = 0;
        require(::bind(s, reinterpret_cast<sockaddr *>(&local), sizeof local) == 0, "网络接口不可用");
    }
    if (::connect(s, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0) {
        require(pending(), "连接失败");
        waitFor(s, true, check, Clock::now() + std::chrono::seconds(4));
        int error = 0;
        Length len = sizeof error;
        require(getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char *>(&error), &len) == 0 && !error,
                "无法连接对方启动器");
    }
    int yes = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<char *>(&yes), sizeof yes);
    return out;
}
Socket Socket::acceptOne(std::string &ip) {
    sockaddr_in a{};
    Length len = sizeof a;
    auto fd = ::accept(static_cast<Native>(handle_), reinterpret_cast<sockaddr *>(&a), &len);
    if (fd == static_cast<Native>(-1))
        return {};
    Socket s(fd);
    ip = dotted(a);
    if (!localAddress(ip))
        return {};
    int yes = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<char *>(&yes), sizeof yes);
    return s;
}
void Socket::sendProbe(const std::string &ip, const std::string &text) {
    bool broadcast = ip.empty();
    require(broadcast || localAddress(ip), "请填写局域网 IPv4 地址");
    auto a = endpoint(broadcast ? "255.255.255.255" : ip);
    auto n = sendto(static_cast<Native>(handle_), text.data(), static_cast<int>(text.size()), 0,
                    reinterpret_cast<sockaddr *>(&a), sizeof a);
    require(broadcast || n == static_cast<int>(text.size()), "发送发现请求失败，请检查本地网络权限");
}
std::string Socket::probe(std::string &ip) {
    char buf[256];
    sockaddr_in a{};
    Length len = sizeof a;
    auto n =
        recvfrom(static_cast<Native>(handle_), buf, sizeof buf, 0, reinterpret_cast<sockaddr *>(&a), &len);
    if (n <= 0 || n >= static_cast<int>(sizeof buf))
        return {};
    ip = dotted(a);
    if (!localAddress(ip))
        return {};
    return {buf, static_cast<std::size_t>(n)};
}
void Socket::read(void *data, std::size_t n, const Checkpoint &check, int timeout) {
    transfer(data, n, false, check, timeout);
}
void Socket::write(const void *data, std::size_t n, const Checkpoint &check) {
    transfer(const_cast<void *>(data), n, true, check, 60);
}
void Socket::transfer(void *data, std::size_t n, bool sending, const Checkpoint &check, int timeout) {
    auto s = static_cast<Native>(handle_);
    auto p = static_cast<char *>(data);
    auto until = Clock::now() + std::chrono::seconds(timeout);
    while (n) {
        check();
        const auto count = static_cast<int>(std::min<std::size_t>(n, 65536));
#ifdef MSG_NOSIGNAL
        constexpr int flags = MSG_NOSIGNAL;
#else
        constexpr int flags = 0;
#endif
        auto got = sending ? ::send(s, p, count, flags) : ::recv(s, p, count, 0);
        if (got < 0 && pending()) {
            waitFor(s, sending, check, until);
            continue;
        }
        require(got > 0, "连接中断，可重新连接继续传输");
        n -= got;
        p += got;
    }
}
} // namespace pal4::launcher::lan
