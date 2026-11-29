#include "net.hpp"

#include <cstdlib>
#include <cstring>
#include <curl/curl.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>

namespace {
constexpr size_t kNetMemSize = 1024 * 1024; // 1 MiB for SceNet

size_t write_callback(void* contents, size_t size, size_t nmemb, void* userp) {
    size_t total = size * nmemb;
    auto* out = static_cast<std::string*>(userp);
    // Cap single page body at 4 MiB to protect Vita RAM
    if (out->size() + total > 4 * 1024 * 1024) {
        return 0;
    }
    out->append(static_cast<const char*>(contents), total);
    return total;
}
} // namespace

NetClient::~NetClient() {
    shutdown();
}

bool NetClient::init() {
    if (initialized_) return true;

    sceSysmoduleLoadModule(SCE_SYSMODULE_NET);

    net_mem_ = std::malloc(kNetMemSize);
    if (!net_mem_) return false;

    SceNetInitParam net_param{};
    net_param.memory = net_mem_;
    net_param.size = kNetMemSize;
    net_param.flags = 0;

    int ret = sceNetInit(&net_param);
    if (ret < 0 && static_cast<uint32_t>(ret) != 0x80410104) { // already initialized
        std::free(net_mem_);
        net_mem_ = nullptr;
        return false;
    }

    sceNetCtlInit();
    curl_global_init(CURL_GLOBAL_DEFAULT);

    initialized_ = true;
    return true;
}

void NetClient::shutdown() {
    if (!initialized_) return;
    curl_global_cleanup();
    sceNetCtlTerm();
    sceNetTerm();
    if (net_mem_) {
        std::free(net_mem_);
        net_mem_ = nullptr;
    }
    sceSysmoduleUnloadModule(SCE_SYSMODULE_NET);
    initialized_ = false;
}

HttpResponse NetClient::fetch(const std::string& raw_url) {
    HttpResponse res;
    if (!initialized_) {
        res.error = "Network is not initialized";
        return res;
    }

    std::string url = raw_url;
    if (url.find("://") == std::string::npos) {
        url = "https://" + url;
    }

    CURL* curl = curl_easy_init();
    if (!curl) {
        res.error = "Failed to initialize CURL";
        return res;
    }

    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, write_callback);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &res.body);

    // Modern HTTPS / TLS verification using bundled Mozilla CA store
    curl_easy_setopt(curl, CURLOPT_CAINFO, "app0:/data/cacert.pem");
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);

    // Redirects, timeouts, cookies, compression
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 25L);
    curl_easy_setopt(curl, CURLOPT_COOKIEFILE, ""); // enable in-memory cookie engine
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");

    // Classic lightweight UA so Google / search engines serve clean HTML without heavy JS
    curl_easy_setopt(
        curl,
        CURLOPT_USERAGENT,
        "Mozilla/5.0 (Mobile; rv:48.0) Gecko/48.0 Firefox/48.0"
    );

    CURLcode code = curl_easy_perform(curl);
    if (code != CURLE_OK) {
        res.error = curl_easy_strerror(code);
    } else {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &res.status_code);
        char* eff = nullptr;
        if (curl_easy_getinfo(curl, CURLINFO_EFFECTIVE_URL, &eff) == CURLE_OK && eff) {
            res.effective_url = eff;
        } else {
            res.effective_url = url;
        }
        char* ct = nullptr;
        if (curl_easy_getinfo(curl, CURLINFO_CONTENT_TYPE, &ct) == CURLE_OK && ct) {
            res.content_type = ct;
        }
    }

    curl_easy_cleanup(curl);
    return res;
}
