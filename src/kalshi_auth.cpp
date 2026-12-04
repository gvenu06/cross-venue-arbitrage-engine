#include "arb/kalshi_auth.hpp"

#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rsa.h>

#include <memory>
#include <stdexcept>
#include <vector>

namespace arb {

KalshiSigner::KalshiSigner(std::string key_id, const std::string& private_key_pem) : key_id_(std::move(key_id)) {
    BIO* bio = BIO_new_mem_buf(private_key_pem.data(), static_cast<int>(private_key_pem.size()));
    key_ = PEM_read_bio_PrivateKey(bio, nullptr, nullptr, nullptr);
    BIO_free(bio);
    if (!key_) throw std::runtime_error("cannot parse kalshi private key");
}

KalshiSigner::~KalshiSigner() {
    if (key_) EVP_PKEY_free(key_);
}

std::string KalshiSigner::sign(const std::string& message) const {
    std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx(EVP_MD_CTX_new(), EVP_MD_CTX_free);
    EVP_PKEY_CTX* pctx = nullptr;
    if (EVP_DigestSignInit(ctx.get(), &pctx, EVP_sha256(), nullptr, key_) != 1) throw std::runtime_error("sign init");
    EVP_PKEY_CTX_set_rsa_padding(pctx, RSA_PKCS1_PSS_PADDING);
    EVP_PKEY_CTX_set_rsa_pss_saltlen(pctx, RSA_PSS_SALTLEN_DIGEST);
    std::size_t len = 0;
    EVP_DigestSign(ctx.get(), nullptr, &len, reinterpret_cast<const unsigned char*>(message.data()), message.size());
    std::vector<unsigned char> sig(len);
    if (EVP_DigestSign(ctx.get(), sig.data(), &len, reinterpret_cast<const unsigned char*>(message.data()), message.size()) != 1)
        throw std::runtime_error("sign failed");
    std::vector<unsigned char> b64(4 * ((len + 2) / 3) + 1);
    int n = EVP_EncodeBlock(b64.data(), sig.data(), static_cast<int>(len));
    return std::string(reinterpret_cast<char*>(b64.data()), n);
}

std::map<std::string, std::string> KalshiSigner::headers(const std::string& method, const std::string& path,
                                                         std::int64_t ts_ms) const {
    std::string ts = std::to_string(ts_ms);
    return {{"KALSHI-ACCESS-KEY", key_id_},
            {"KALSHI-ACCESS-SIGNATURE", sign(ts + method + path)},
            {"KALSHI-ACCESS-TIMESTAMP", ts}};
}

}
