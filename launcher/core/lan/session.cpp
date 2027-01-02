#include "session.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace pal4::launcher::lan {
std::string hex(const void *data, std::size_t size) {
    const auto *p = static_cast<const unsigned char *>(data);
    const char digits[] = "0123456789abcdef";
    std::string s;
    for (std::size_t i = 0; i < size; ++i) {
        s += digits[p[i] >> 4];
        s += digits[p[i] & 15];
    }
    return s;
}
bool isId(std::string_view id) {
    return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == id.npos;
}
namespace {
Key derive(const Key &secret, std::string_view purpose, std::string_view context) {
    crypto_blake2b_ctx h;
    crypto_blake2b_keyed_init(&h, 32, secret.data(), secret.size());
    for (auto part : {purpose, context})
        crypto_blake2b_update(&h, reinterpret_cast<const uint8_t *>(part.data()), part.size());
    Key out;
    crypto_blake2b_final(&h, out.data());
    return out;
}
struct Ephemeral {
    Key secret{}, shared{}, master{}, psk{};
    ~Ephemeral() { crypto_wipe(this, sizeof(*this)); }
};
} // namespace
Session::~Session() {
    crypto_wipe(&tx, sizeof tx);
    crypto_wipe(&rx, sizeof rx);
    crypto_wipe(pairingKey.data(), 32);
}
void Session::open(bool client, const std::string &self, const std::string &expected,
                   const std::function<Key(const std::string &)> &lookup) {
    // Bind both identities and the requested permission to the handshake.
    constexpr std::string_view magic = "OP4LAN1";
    auto hello = [&] {
        std::string h(magic);
        h += mode;
        h += self;
        socket.write(h.data(), h.size(), check);
    };
    auto identify = [&] {
        std::string h(40, '\0');
        socket.read(h.data(), h.size(), check, 5);
        require(h.starts_with(magic) && (!client || h[7] == mode), "对方启动器协议不匹配");
        mode = h[7];
        peer = h.substr(8);
        require((mode == 'P' || mode == 'S' || mode == 'D') && isId(peer) && peer != self &&
                    (!client || peer == expected),
                "设备身份不匹配");
    };
    if (client) {
        hello();
        identify();
    } else {
        identify();
        hello();
    }
    Ephemeral e;
    if (mode != 'P')
        e.psk = lookup(peer);
    randomBytes(e.secret.data(), 32);
    Key pub{}, other{}, commit{}, incoming{};
    crypto_x25519_public_key(pub.data(), e.secret.data());
    // Commit before revealing keys so neither side can choose its key after
    // seeing the other party's key when comparing the short pairing string.
    crypto_blake2b(commit.data(), 32, pub.data(), 32);
    socket.write(commit.data(), 32, check);
    socket.read(incoming.data(), 32, check, 5);
    socket.write(pub.data(), 32, check);
    socket.read(other.data(), 32, check, 5);
    crypto_blake2b(commit.data(), 32, other.data(), 32);
    require(!crypto_verify32(commit.data(), incoming.data()), "配对握手错误");
    crypto_x25519(e.shared.data(), e.secret.data(), other.data());
    require(crypto_verify32(e.shared.data(), Key{}.data()) != 0, "无效的设备密钥");
    std::string transcript(magic);
    transcript += mode;
    transcript += client ? self + peer : peer + self;
    transcript += hex((client ? pub : other).data(), 32);
    transcript += hex((client ? other : pub).data(), 32);
    e.master =
        derive(e.psk, "session", std::string_view(reinterpret_cast<const char *>(e.shared.data()), 32));
    auto start = [&](crypto_aead_ctx &c, const char *label) {
        auto k = derive(e.master, label, transcript);
        const uint8_t nonce[24]{};
        crypto_aead_init_x(&c, k.data(), nonce);
        crypto_wipe(k.data(), 32);
    };
    start(tx, client ? "client" : "server");
    start(rx, client ? "server" : "client");
    send('H');
    receive('H', 0, 5);
    if (mode == 'P') {
        pairingKey = derive(e.master, "pairing", transcript);
        auto token = derive(e.master, "compare", transcript);
        unsigned n = 0;
        for (auto b : token)
            n = (n * 256u + b) % 1000000u;
        code = std::to_string(1000000u + n).substr(1);
    }
}
void Session::send(char type, std::string_view payload) {
    require(payload.size() <= 16u * 1024 * 1024, "局域网消息过大");
    const auto n = static_cast<std::uint32_t>(payload.size());
    std::vector<uint8_t> packet(21u + n);
    packet[0] = static_cast<uint8_t>(type);
    for (unsigned i = 0; i < 4; ++i)
        packet[i + 1] = static_cast<uint8_t>(n >> (8 * i));
    crypto_aead_write(&tx, packet.data() + 21, packet.data() + 5, packet.data(), 5,
                      n ? reinterpret_cast<const uint8_t *>(payload.data()) : packet.data() + 21, n);
    socket.write(packet.data(), packet.size(), check);
}
std::pair<char, std::string> Session::next(std::size_t limit, int timeout) {
    std::array<uint8_t, 21> head{};
    socket.read(head.data(), head.size(), check, timeout);
    unsigned n = 0;
    for (unsigned i = 0; i < 4; ++i)
        n |= unsigned(head[i + 1]) << (8 * i);
    require(n <= limit && n <= 16u * 1024 * 1024, "对方消息长度无效");
    std::string bytes(n, '\0');
    socket.read(bytes.data(), n, check, 60);
    auto *p = reinterpret_cast<uint8_t *>(bytes.data());
    require(crypto_aead_read(&rx, p, head.data() + 5, head.data(), 5, p, n) == 0,
            "设备验证失败，请核对配对状态");
    return {static_cast<char>(head[0]), std::move(bytes)};
}
std::string Session::receive(char type, std::size_t limit, int timeout) {
    auto [t, s] = next(limit, timeout);
    require(type == t, "对方已拒绝或中止操作");
    return s;
}
} // namespace pal4::launcher::lan
