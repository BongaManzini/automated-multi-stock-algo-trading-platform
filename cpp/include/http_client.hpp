#pragma once

#include <map>
#include <string>

namespace algo {

struct HttpResponse {
    int status_code = 0;
    std::string body;
    std::string error;

    bool ok() const { return status_code >= 200 && status_code < 300; }
};

class HttpClient {
public:
    static HttpResponse request(
        const std::string& method,
        const std::string& url,
        const std::map<std::string, std::string>& headers = {},
        const std::string& body = "",
        int timeout_seconds = 15
    );
};

} // namespace algo
