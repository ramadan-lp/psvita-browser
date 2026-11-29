#pragma once

#include <string>

struct HttpResponse {
    long status_code = 0;
    std::string effective_url;
    std::string content_type;
    std::string body;
    std::string error;
    bool tls_unverified = false;
    bool ok() const { return error.empty() && status_code >= 200 && status_code < 400; }
};

class NetClient {
public:
    NetClient() = default;
    ~NetClient();

    bool init();
    void shutdown();

    HttpResponse fetch(const std::string& url);

private:
    bool initialized_ = false;
    void* net_mem_ = nullptr;
    std::string ca_pem_;
};
