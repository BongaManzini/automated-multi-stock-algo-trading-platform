#include "http_client.hpp"

#include <arpa/inet.h>
#include <netdb.h>
#include <openssl/err.h>
#include <openssl/ssl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>

namespace algo {

namespace {

struct ParsedUrl {
    bool is_https = true;
    std::string host;
    std::string port;
    std::string path;
};

bool parse_url(const std::string& url, ParsedUrl& out) {
    size_t pos = 0;
    if (url.rfind("https://", 0) == 0) {
        out.is_https = true;
        pos = 8;
        out.port = "443";
    } else if (url.rfind("http://", 0) == 0) {
        out.is_https = false;
        pos = 7;
        out.port = "80";
    } else {
        return false;
    }

    size_t slash = url.find('/', pos);
    std::string host_port = (slash == std::string::npos) ? url.substr(pos) : url.substr(pos, slash - pos);
    out.path = (slash == std::string::npos) ? "/" : url.substr(slash);

    size_t colon = host_port.find(':');
    if (colon != std::string::npos) {
        out.host = host_port.substr(0, colon);
        out.port = host_port.substr(colon + 1);
    } else {
        out.host = host_port;
    }
    return !out.host.empty();
}

std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}

std::string decode_chunked(const std::string& raw) {
    std::string out;
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t line_end = raw.find("\r\n", pos);
        if (line_end == std::string::npos) break;
        std::string size_str = raw.substr(pos, line_end - pos);
        size_t semi = size_str.find(';');
        if (semi != std::string::npos) size_str = size_str.substr(0, semi);
        size_t chunk_size = 0;
        try {
            chunk_size = std::stoul(size_str, nullptr, 16);
        } catch (...) {
            break;
        }
        pos = line_end + 2;
        if (chunk_size == 0) break;
        if (pos + chunk_size > raw.size()) {
            out.append(raw.substr(pos));
            break;
        }
        out.append(raw, pos, chunk_size);
        pos += chunk_size + 2; // skip trailing \r\n
    }
    return out;
}

} // namespace

HttpResponse HttpClient::request(
    const std::string& method,
    const std::string& url,
    const std::map<std::string, std::string>& headers,
    const std::string& body,
    int timeout_seconds
) {
    HttpResponse resp;
    ParsedUrl parsed;
    if (!parse_url(url, parsed)) {
        resp.error = "Invalid URL: " + url;
        return resp;
    }

    struct addrinfo hints{};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo* res = nullptr;
    int gai = getaddrinfo(parsed.host.c_str(), parsed.port.c_str(), &hints, &res);
    if (gai != 0 || !res) {
        resp.error = std::string("DNS resolution failed: ") + gai_strerror(gai);
        return resp;
    }

    int sock = -1;
    for (struct addrinfo* p = res; p != nullptr; p = p->ai_next) {
        sock = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (sock < 0) continue;

        struct timeval tv{};
        tv.tv_sec = timeout_seconds;
        setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

        if (connect(sock, p->ai_addr, p->ai_addrlen) == 0) {
            break;
        }
        close(sock);
        sock = -1;
    }
    freeaddrinfo(res);

    if (sock < 0) {
        resp.error = "Failed to connect to " + parsed.host + ":" + parsed.port;
        return resp;
    }

    SSL_CTX* ctx = nullptr;
    SSL* ssl = nullptr;

    if (parsed.is_https) {
        ctx = SSL_CTX_new(TLS_client_method());
        if (!ctx) {
            close(sock);
            resp.error = "Failed to create SSL_CTX";
            return resp;
        }
        SSL_CTX_set_default_verify_paths(ctx);
        ssl = SSL_new(ctx);
        SSL_set_tlsext_host_name(ssl, parsed.host.c_str());
        SSL_set_fd(ssl, sock);
        if (SSL_connect(ssl) <= 0) {
            SSL_free(ssl);
            SSL_CTX_free(ctx);
            close(sock);
            resp.error = "TLS handshake failed with " + parsed.host;
            return resp;
        }
    }

    std::ostringstream req;
    req << method << " " << parsed.path << " HTTP/1.1\r\n";
    req << "Host: " << parsed.host << "\r\n";
    req << "Connection: close\r\n";
    req << "User-Agent: AlgoTradingEngine-Cpp/1.0\r\n";
    for (const auto& [k, v] : headers) {
        req << k << ": " << v << "\r\n";
    }
    if (!body.empty()) {
        req << "Content-Length: " << body.size() << "\r\n";
    }
    req << "\r\n";
    if (!body.empty()) {
        req << body;
    }

    std::string req_str = req.str();
    size_t sent = 0;
    while (sent < req_str.size()) {
        int n = parsed.is_https
            ? SSL_write(ssl, req_str.data() + sent, static_cast<int>(req_str.size() - sent))
            : static_cast<int>(send(sock, req_str.data() + sent, req_str.size() - sent, 0));
        if (n <= 0) {
            if (ssl) { SSL_free(ssl); SSL_CTX_free(ctx); }
            close(sock);
            resp.error = "Failed to send HTTP request";
            return resp;
        }
        sent += static_cast<size_t>(n);
    }

    std::string raw_response;
    char buf[8192];
    while (true) {
        int n = parsed.is_https
            ? SSL_read(ssl, buf, sizeof(buf))
            : static_cast<int>(recv(sock, buf, sizeof(buf), 0));
        if (n <= 0) break;
        raw_response.append(buf, static_cast<size_t>(n));
    }

    if (ssl) {
        SSL_shutdown(ssl);
        SSL_free(ssl);
        SSL_CTX_free(ctx);
    }
    close(sock);

    size_t hdr_end = raw_response.find("\r\n\r\n");
    if (hdr_end == std::string::npos) {
        resp.error = "Malformed HTTP response";
        return resp;
    }

    std::string header_block = raw_response.substr(0, hdr_end);
    std::string raw_body = raw_response.substr(hdr_end + 4);

    std::istringstream hstream(header_block);
    std::string status_line;
    std::getline(hstream, status_line);
    {
        std::istringstream sl(status_line);
        std::string http_ver;
        sl >> http_ver >> resp.status_code;
    }

    bool is_chunked = false;
    std::string line;
    while (std::getline(hstream, line)) {
        std::string low = to_lower(line);
        if (low.find("transfer-encoding:") != std::string::npos && low.find("chunked") != std::string::npos) {
            is_chunked = true;
        }
    }

    resp.body = is_chunked ? decode_chunked(raw_body) : raw_body;
    return resp;
}

} // namespace algo
