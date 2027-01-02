#pragma once
#include "transport.h"
#include "launcher/third_party/monocypher/monocypher.h"
#include <array>
#include <utility>

namespace pal4::launcher::lan {
using Key = std::array<std::uint8_t, 32>;
std::string hex(const void *, std::size_t);
bool isId(std::string_view);
class Session {
    Socket &socket;
    Checkpoint check;
    crypto_aead_ctx tx{}, rx{};

  public:
    Session(Socket &s, Checkpoint c) : socket(s), check(std::move(c)) {}
    Session(const Session &) = delete;
    ~Session();
    std::string peer;
    char mode{}; // P: pair, D: data, S: save exchange
    Key pairingKey{};
    std::string code;
    void open(bool client, const std::string &self, const std::string &expected,
              const std::function<Key(const std::string &)> &lookup);
    void send(char type, std::string_view payload = {});
    std::pair<char, std::string> next(std::size_t limit = 65536, int timeout = 90);
    std::string receive(char type, std::size_t limit = 65536, int timeout = 90);
};
} // namespace pal4::launcher::lan
