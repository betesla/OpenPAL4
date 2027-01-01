// Optional integration host for a local emulator. No discovery, LAN bind,
// public fixture key, application save data, script or asset access.
#include "app/mods/room_wire.h"
#include <chrono>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
using namespace pal4::mods::room;
Tick now() {
    using namespace std::chrono;
    return static_cast<Tick>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}
}

int main(int argc, char** argv) try {
    using namespace pal4::mods::room;
    const bool hub = argc == 3 && std::string_view(argv[1]) == "--private-rendezvous";
    const bool relay = hub || (argc == 3 && std::string_view(argv[1]) == "--private-relay");
    if (!relay && (argc != 3 || std::string_view(argv[1]) != "--private-pair"))
        throw std::runtime_error("room_loopback --private-pair|--private-relay|--private-rendezvous EDITION");
    Wire room;
    const auto start = now();
    if (hub) room.hostVia(Options{argv[2], "127.0.0.1", true}, 3, start, "127.0.0.1");
    else room.host(Options{argv[2], "127.0.0.1", false}, relay ? 3 : 2, start);
    // The integration driver consumes the first line privately. Never persist it.
    std::cout << room.code() << std::endl;
    J pose = nullptr;
    bool seen = false;
    unsigned published = 0;
    while (now() - start < 90000) {
        room.step(now(), pose, [](const std::string&) { return false; });
        const auto peers = room.peers();
        // Relay has no actor. Each player must submit the OTHER real game,
        // never a reflected or locally synthesized pose from this process.
        if (relay) {
            if (peers.size() == 2 && peers[0].at("scene") != "" &&
                peers[0].at("scene") == peers[1].at("scene")) {
                if (!seen) {
                    for (auto peer : peers) {
                        peer.erase("id");
                        if (!validPose(peer)) throw std::runtime_error("bad game pose");
                        std::cout << "pose " << peer.dump() << std::endl;
                    }
                    seen = true;
                }
                ++published;
            } else if (seen && peers.empty()) {
                if (published < 5) throw std::runtime_error("short exchange");
                std::cout << "PASS private relay disconnected" << std::endl;
                return 0;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }
        if (!peers.empty() && peers.at(0).at("scene") != "") {
            auto peer = peers.at(0);
            peer.erase("id");
            if (!validPose(peer)) throw std::runtime_error("bad game pose");
            if (!seen) {
                seen = true;
                std::cout << "pose " << peer.dump() << std::endl;
            }
            // Stay alongside the received player, not on top of the same mesh.
            pose = peer;
            pose["actor"] = (peer.at("actor").get<int>() + 1) % 4;
            pose["x"] = peer.at("x").get<double>() + 34.;
            ++published;
        } else if (seen && peers.empty()) {
            room.stop();
            if (published < 5) throw std::runtime_error("peer left before pose exchange");
            std::cout << "PASS private pair disconnected" << std::endl;
            return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    throw std::runtime_error("private pair timeout");
} catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
}
