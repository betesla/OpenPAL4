#pragma once
#include "launcher/core/import/data_import.h"
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace pal4::launcher::lan {
struct Peer {
    std::string id, name, address;
    bool paired{};
};
struct State {
    bool enabled{}, shareData{}, autoSync{true}, busy{};
    std::string name, address, message;
    std::vector<Peer> peers;
    std::string pairingName, pairingCode; // both screens must match before both confirm
    std::uint64_t done{}, total{};
};
class Service {
  public:
    // Private persistent directory, outside the game resource tree. UTF-8 display name.
    Service(DataLocations locations, std::filesystem::path stateDirectory, std::string name);
#ifdef PAL4_LAN_TESTING
    Service(DataLocations, std::filesystem::path, std::string, std::string bindAddress);
#endif
    ~Service();
    Service(const Service &) = delete;
    Service &operator=(const Service &) = delete;
    State state() const;
    void configure(bool enabled, bool shareData, bool autoSync);
    void discover(std::string ipv4 = {}); // empty = broadcast
    void pair(std::string peerId);
    void confirm(bool accept, std::string_view displayedCode);
    void forget(std::string peerId);
    void fetchData(std::string peerId); // explicit download from paired peer
    void sync(std::string peerId);      // manual; automatic sync is also periodic
    void cancel();
    void pause();  // synchronous stop and drain before game start/local imports
    void resume(); // resume with persisted preferences on launcher return
  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace pal4::launcher::lan
