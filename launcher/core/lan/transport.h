#pragma once
#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace pal4::launcher::lan {
using Clock = std::chrono::steady_clock;
using Checkpoint = std::function<void()>;
void require(bool ok, const char *error);
void randomBytes(void *dest, std::size_t n);
bool localAddress(std::string_view ip);
struct Network {
    Network();
    ~Network();
    static std::string address();
};
class Socket {
  public:
    Socket() = default;
    ~Socket();
    Socket(const Socket &) = delete;
    Socket(Socket &&other) noexcept;
    explicit operator bool() const { return handle_ != -1; }
    static Socket bindPort(bool udp, const std::string &bindAddress);
    static Socket connectTo(const std::string &ip, const Checkpoint &check, const std::string &bindAddress);
    Socket acceptOne(std::string &ip);
    void sendProbe(const std::string &address, const std::string &text);
    std::string probe(std::string &address);
    void write(const void *data, std::size_t size, const Checkpoint &check);
    void read(void *data, std::size_t size, const Checkpoint &check, int timeoutSeconds);

  private:
    std::intptr_t handle_ = -1;
    explicit Socket(std::intptr_t fd);
    void transfer(void *data, std::size_t size, bool sending, const Checkpoint &check, int timeoutSeconds);
};
} // namespace pal4::launcher::lan
