// Minimal blocking HTTP/1.1 server for the simulator (one request per connection, bounded sizes).
#pragma once

#include <atomic>
#include <functional>
#include <string>
#include <thread>

#include "gc/api.hpp"

namespace sim {

struct HttpServerConfig {
    std::string bind = "127.0.0.1";
    uint16_t port = 18080;
    std::string web_dir;
    size_t max_header = 8192;
    size_t max_body = 32 * 1024;
    int max_clients = 16;
};

class HttpServer {
public:
    using ApiFn = std::function<gc::HttpResponse(const gc::HttpRequest&)>;
    HttpServer(HttpServerConfig cfg, ApiFn api);
    ~HttpServer();
    bool start(std::string& err);
    void stop();

private:
    void accept_loop();
    void serve(int fd);
    gc::HttpResponse static_file(const std::string& path) const;

    HttpServerConfig cfg_;
    ApiFn api_;
    int listen_fd_ = -1;
    std::atomic<bool> running_{false};
    std::atomic<int> clients_{0};
    std::thread th_;
};

// Security headers shared with the firmware (docs/API.md).
const char* csp_header();

}  // namespace sim
