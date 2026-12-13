#include "http_server.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace sim {

const char* csp_header() {
    return "default-src 'self'; script-src 'self'; style-src 'self'; img-src 'self' data:; connect-src 'self'; "
           "object-src 'none'; base-uri 'none'; frame-ancestors 'none'; form-action 'self'";
}

HttpServer::HttpServer(HttpServerConfig cfg, ApiFn api) : cfg_(std::move(cfg)), api_(std::move(api)) {}

HttpServer::~HttpServer() { stop(); }

bool HttpServer::start(std::string& err) {
    listen_fd_ = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (listen_fd_ < 0) {
        err = std::strerror(errno);
        return false;
    }
    int one = 1;
    setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(cfg_.port);
    if (inet_pton(AF_INET, cfg_.bind.c_str(), &a.sin_addr) != 1) {
        err = "invalid bind address";
        return false;
    }
    if (bind(listen_fd_, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(listen_fd_, 16) != 0) {
        err = std::strerror(errno);
        close(listen_fd_);
        listen_fd_ = -1;
        return false;
    }
    running_ = true;
    th_ = std::thread([this] { accept_loop(); });
    return true;
}

void HttpServer::stop() {
    if (!running_.exchange(false)) return;
    if (listen_fd_ >= 0) {
        shutdown(listen_fd_, SHUT_RDWR);
        close(listen_fd_);
        listen_fd_ = -1;
    }
    if (th_.joinable()) th_.join();
    while (clients_.load() > 0) usleep(10000);
}

void HttpServer::accept_loop() {
    while (running_) {
        pollfd p = {listen_fd_, POLLIN, 0};
        if (poll(&p, 1, 200) <= 0) continue;
        int fd = accept4(listen_fd_, nullptr, nullptr, SOCK_CLOEXEC);
        if (fd < 0) continue;
        if (clients_.load() >= cfg_.max_clients) {
            static const char busy[] = "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            (void)!write(fd, busy, sizeof busy - 1);
            close(fd);
            continue;
        }
        timeval tv = {5, 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
        ++clients_;
        std::thread([this, fd] {
            serve(fd);
            close(fd);
            --clients_;
        }).detach();
    }
}

static const char* reason(int s) {
    switch (s) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 401: return "Unauthorized";
        case 403: return "Forbidden";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 409: return "Conflict";
        case 413: return "Payload Too Large";
        case 415: return "Unsupported Media Type";
        case 422: return "Unprocessable Entity";
        case 429: return "Too Many Requests";
        case 431: return "Request Header Fields Too Large";
        case 500: return "Internal Server Error";
        case 501: return "Not Implemented";
        case 503: return "Service Unavailable";
        default: return "Status";
    }
}

static void send_all(int fd, const std::string& s) {
    size_t off = 0;
    while (off < s.size()) {
        ssize_t n = write(fd, s.data() + off, s.size() - off);
        if (n <= 0) return;
        off += static_cast<size_t>(n);
    }
}

static void respond(int fd, const gc::HttpResponse& r, bool is_api) {
    std::ostringstream o;
    o << "HTTP/1.1 " << r.status << ' ' << reason(r.status) << "\r\n";
    o << "Content-Type: " << r.content_type << "\r\n";
    o << "Content-Length: " << r.body.size() << "\r\n";
    o << "Connection: close\r\n";
    o << "Content-Security-Policy: " << csp_header() << "\r\n";
    o << "X-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n";
    o << "Cache-Control: " << (is_api ? "no-store" : "no-cache") << "\r\n";
    if (r.retry_after_s) o << "Retry-After: " << r.retry_after_s << "\r\n";
    o << "\r\n";
    send_all(fd, o.str() + r.body);
}

static std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    return s;
}

void HttpServer::serve(int fd) {
    std::string buf;
    char tmp[4096];
    size_t hdr_end = std::string::npos;
    while (hdr_end == std::string::npos) {
        ssize_t n = read(fd, tmp, sizeof tmp);
        if (n <= 0) return;
        buf.append(tmp, static_cast<size_t>(n));
        hdr_end = buf.find("\r\n\r\n");
        if (hdr_end == std::string::npos && buf.size() > cfg_.max_header) {
            respond(fd, gc::ApiRouter::error(431, "header_too_large"), true);
            return;
        }
    }
    std::istringstream hs(buf.substr(0, hdr_end));
    std::string line;
    std::getline(hs, line);
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::istringstream rl(line);
    gc::HttpRequest req;
    std::string target, version;
    rl >> req.method >> target >> version;
    if (req.method.empty() || target.empty() || target[0] != '/' || version.compare(0, 5, "HTTP/") != 0) {
        respond(fd, gc::ApiRouter::error(400, "bad_request"), true);
        return;
    }
    size_t clen = 0;
    // Firmware upload (simulated): the image may be larger than any other request body.
    const bool ota = req.method == "POST" && target == gc::ApiRouter::kOtaPath;
    const size_t max_body = ota ? gc::ApiRouter::kMaxOtaBody : cfg_.max_body;
    while (std::getline(hs, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t c = line.find(':');
        if (c == std::string::npos) continue;
        std::string k = lower(line.substr(0, c));
        std::string v = line.substr(c + 1);
        while (!v.empty() && v[0] == ' ') v.erase(0, 1);
        if (k == "content-length") {
            char* end = nullptr;
            unsigned long long x = std::strtoull(v.c_str(), &end, 10);
            if (*end != '\0' || x > max_body) {
                respond(fd, gc::ApiRouter::error(413, "payload_too_large"), true);
                return;
            }
            clen = static_cast<size_t>(x);
        } else if (k == "authorization") {
            req.authorization = v;
        } else if (k == "content-type") {
            req.content_type = v;
        } else if (k == "origin") {
            req.origin = v;
        } else if (k == "host") {
            req.host = v;
        } else if (k == "x-image-sha256") {
            req.image_sha256 = v;
        } else if (k == "transfer-encoding") {
            respond(fd, gc::ApiRouter::error(501, "not_implemented"), true);
            return;
        }
    }
    req.body = buf.substr(hdr_end + 4);
    while (req.body.size() < clen) {
        ssize_t n = read(fd, tmp, sizeof tmp);
        if (n <= 0) return;
        req.body.append(tmp, static_cast<size_t>(n));
    }
    if (req.body.size() > clen) req.body.resize(clen);
    size_t q = target.find('?');
    req.path = target.substr(0, q);
    if (q != std::string::npos) req.query = target.substr(q + 1);

    if (req.path.compare(0, 5, "/api/") == 0) {
        respond(fd, api_(req), true);
        return;
    }
    if (req.method != "GET" && req.method != "HEAD") {
        respond(fd, gc::ApiRouter::error(405, "method_not_allowed"), false);
        return;
    }
    respond(fd, static_file(req.path), false);
}

gc::HttpResponse HttpServer::static_file(const std::string& path) const {
    // Whitelist only: no path traversal possible.
    static const struct {
        const char* url;
        const char* file;
        const char* type;
    } kFiles[] = {
        {"/", "index.html", "text/html; charset=utf-8"},
        {"/index.html", "index.html", "text/html; charset=utf-8"},
        {"/app.js", "app.js", "text/javascript; charset=utf-8"},
        {"/i18n.js", "i18n.js", "text/javascript; charset=utf-8"},
        {"/app.css", "app.css", "text/css; charset=utf-8"},
    };
    for (const auto& f : kFiles) {
        if (path != f.url) continue;
        std::ifstream in(cfg_.web_dir + "/" + f.file, std::ios::binary);
        if (!in) return gc::ApiRouter::error(500, "web_asset_missing");
        std::ostringstream ss;
        ss << in.rdbuf();
        gc::HttpResponse r;
        r.content_type = f.type;
        r.body = ss.str();
        return r;
    }
    gc::HttpResponse r;
    r.status = 404;
    r.content_type = "text/plain; charset=utf-8";
    r.body = "not found";
    return r;
}

}  // namespace sim
