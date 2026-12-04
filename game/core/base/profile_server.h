#pragma once
#include <atomic>
#include <thread>
namespace pal4::portable::profile {
class Server {
public:
    explicit Server(unsigned short port=36779);
    ~Server();
    Server(const Server&)=delete;Server& operator=(const Server&)=delete;
    bool Ready() const {return fd_>=0;}
private:
    int fd_{-1};std::atomic<bool> stop_{};std::thread worker_;
};
}
