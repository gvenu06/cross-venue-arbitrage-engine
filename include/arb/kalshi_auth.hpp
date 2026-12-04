#pragma once
#include <cstdint>
#include <map>
#include <string>

typedef struct evp_pkey_st EVP_PKEY;

namespace arb {

class KalshiSigner {
public:
    KalshiSigner(std::string key_id, const std::string& private_key_pem);
    ~KalshiSigner();
    KalshiSigner(const KalshiSigner&) = delete;
    KalshiSigner& operator=(const KalshiSigner&) = delete;

    std::string sign(const std::string& message) const;
    std::map<std::string, std::string> headers(const std::string& method, const std::string& path, std::int64_t ts_ms) const;

private:
    std::string key_id_;
    EVP_PKEY* key_ = nullptr;
};

}
