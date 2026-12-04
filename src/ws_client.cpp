#include "arb/ws_client.hpp"

#include <netdb.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <openssl/ssl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <stdexcept>

namespace arb {

namespace ws {

std::string encode_frame(Opcode op, std::string_view payload, bool mask, std::uint32_t mask_key) {
    std::string f;
    f.push_back(static_cast<char>(0x80 | static_cast<std::uint8_t>(op)));
    std::uint8_t mbit = mask ? 0x80 : 0;
    std::size_t n = payload.size();
    if (n < 126) {
        f.push_back(static_cast<char>(mbit | n));
    } else if (n <= 0xFFFF) {
        f.push_back(static_cast<char>(mbit | 126));
        f.push_back(static_cast<char>(n >> 8));
        f.push_back(static_cast<char>(n & 0xFF));
    } else {
        f.push_back(static_cast<char>(mbit | 127));
        for (int i = 7; i >= 0; --i) f.push_back(static_cast<char>((static_cast<std::uint64_t>(n) >> (8 * i)) & 0xFF));
    }
    if (!mask) {
        f.append(payload);
        return f;
    }
    char k[4] = {static_cast<char>(mask_key >> 24), static_cast<char>(mask_key >> 16), static_cast<char>(mask_key >> 8),
                 static_cast<char>(mask_key)};
    f.append(k, 4);
    for (std::size_t i = 0; i < n; ++i) f.push_back(static_cast<char>(payload[i] ^ k[i % 4]));
    return f;
}

std::size_t decode_frame(std::string_view buf, Frame& out) {
    if (buf.size() < 2) return 0;
    auto b0 = static_cast<std::uint8_t>(buf[0]), b1 = static_cast<std::uint8_t>(buf[1]);
    std::size_t pos = 2;
    std::uint64_t len = b1 & 0x7F;
    if (len == 126) {
        if (buf.size() < 4) return 0;
        len = (static_cast<std::uint8_t>(buf[2]) << 8) | static_cast<std::uint8_t>(buf[3]);
        pos = 4;
    } else if (len == 127) {
        if (buf.size() < 10) return 0;
        len = 0;
        for (int i = 0; i < 8; ++i) len = (len << 8) | static_cast<std::uint8_t>(buf[2 + i]);
        pos = 10;
    }
    bool masked = b1 & 0x80;
    char key[4] = {};
    if (masked) {
        if (buf.size() < pos + 4) return 0;
        for (int i = 0; i < 4; ++i) key[i] = buf[pos + i];
        pos += 4;
    }
    if (buf.size() < pos + len) return 0;
    out.fin = b0 & 0x80;
    out.op = static_cast<Opcode>(b0 & 0x0F);
    out.payload.assign(buf.data() + pos, len);
    if (masked)
        for (std::size_t i = 0; i < len; ++i) out.payload[i] ^= key[i % 4];
    return pos + len;
}

std::string accept_key(std::string_view client_key) {
    std::string s(client_key);
    s += "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    unsigned char digest[SHA_DIGEST_LENGTH];
    SHA1(reinterpret_cast<const unsigned char*>(s.data()), s.size(), digest);
    unsigned char out[64];
    int n = EVP_EncodeBlock(out, digest, SHA_DIGEST_LENGTH);
    return std::string(reinterpret_cast<char*>(out), n);
}

}

Url Url::parse(const std::string& url) {
    Url u;
    std::string rest = url;
    auto scheme = rest.find("://");
    if (scheme != std::string::npos) {
        if (rest.substr(0, scheme) == "ws") u.port = "80";
        rest = rest.substr(scheme + 3);
    }
    auto slash = rest.find('/');
    std::string hostport = slash == std::string::npos ? rest : rest.substr(0, slash);
    u.path = slash == std::string::npos ? "/" : rest.substr(slash);
    auto colon = hostport.find(':');
    if (colon != std::string::npos) {
        u.host = hostport.substr(0, colon);
        u.port = hostport.substr(colon + 1);
    } else {
        u.host = hostport;
    }
    return u;
}

WebSocketClient::WebSocketClient() {
    ctx_ = SSL_CTX_new(TLS_client_method());
    if (!ctx_) throw std::runtime_error("SSL_CTX_new failed");
    SSL_CTX_set_default_verify_paths(ctx_);
    SSL_CTX_set_verify(ctx_, SSL_VERIFY_PEER, nullptr);
}

WebSocketClient::~WebSocketClient() {
    close();
    if (ctx_) SSL_CTX_free(ctx_);
}

void WebSocketClient::connect(const std::string& url, const std::map<std::string, std::string>& headers) {
    Url u = Url::parse(url);
    addrinfo hints{};
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(u.host.c_str(), u.port.c_str(), &hints, &res) != 0) throw std::runtime_error("dns failed: " + u.host);
    for (addrinfo* a = res; a; a = a->ai_next) {
        fd_ = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (fd_ < 0) continue;
        if (::connect(fd_, a->ai_addr, a->ai_addrlen) == 0) break;
        ::close(fd_);
        fd_ = -1;
    }
    freeaddrinfo(res);
    if (fd_ < 0) throw std::runtime_error("connect failed: " + u.host);

    ssl_ = SSL_new(ctx_);
    SSL_set_fd(ssl_, fd_);
    SSL_set_tlsext_host_name(ssl_, u.host.c_str());
    SSL_set1_host(ssl_, u.host.c_str());
    if (SSL_connect(ssl_) != 1) throw std::runtime_error("tls handshake failed");

    unsigned char nonce[16];
    RAND_bytes(nonce, sizeof(nonce));
    unsigned char b64[32];
    int n = EVP_EncodeBlock(b64, nonce, sizeof(nonce));
    std::string key(reinterpret_cast<char*>(b64), n);

    std::string req = "GET " + u.path + " HTTP/1.1\r\nHost: " + u.host +
                      "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: " +
                      key + "\r\n";
    for (const auto& [k, v] : headers) req += k + ": " + v + "\r\n";
    req += "\r\n";
    write_all(req);

    char buf[4096];
    while (rx_.find("\r\n\r\n") == std::string::npos) {
        std::size_t r = read_some(buf, sizeof(buf));
        if (r == 0) throw std::runtime_error("connection closed during handshake");
        rx_.append(buf, r);
    }
    auto end = rx_.find("\r\n\r\n");
    std::string head = rx_.substr(0, end);
    rx_.erase(0, end + 4);
    if (head.find(" 101 ") == std::string::npos) throw std::runtime_error("upgrade rejected: " + head.substr(0, head.find("\r\n")));
    if (head.find(ws::accept_key(key)) == std::string::npos) throw std::runtime_error("bad Sec-WebSocket-Accept");
}

void WebSocketClient::send_text(std::string_view text) {
    std::uint32_t mk;
    RAND_bytes(reinterpret_cast<unsigned char*>(&mk), sizeof(mk));
    write_all(ws::encode_frame(ws::Opcode::Text, text, true, mk));
}

void WebSocketClient::run(const Handler& on_message, const std::function<bool()>& keep_going) {
    char buf[65536];
    std::string message;
    while (keep_going()) {
        if (SSL_pending(ssl_) == 0) {
            pollfd p{fd_, POLLIN, 0};
            if (poll(&p, 1, 200) <= 0) continue;
        }
        std::size_t r = read_some(buf, sizeof(buf));
        if (r == 0) return;
        rx_.append(buf, r);
        ws::Frame f;
        std::size_t used;
        std::size_t off = 0;
        while ((used = ws::decode_frame(std::string_view(rx_).substr(off), f)) > 0) {
            off += used;
            switch (f.op) {
                case ws::Opcode::Ping: {
                    std::uint32_t mk;
                    RAND_bytes(reinterpret_cast<unsigned char*>(&mk), sizeof(mk));
                    write_all(ws::encode_frame(ws::Opcode::Pong, f.payload, true, mk));
                    break;
                }
                case ws::Opcode::Close: return;
                case ws::Opcode::Pong: break;
                default:
                    message += f.payload;
                    if (f.fin) {
                        on_message(message);
                        message.clear();
                    }
            }
        }
        rx_.erase(0, off);
    }
}

void WebSocketClient::close() {
    if (ssl_) {
        SSL_shutdown(ssl_);
        SSL_free(ssl_);
        ssl_ = nullptr;
    }
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

void WebSocketClient::write_all(std::string_view data) {
    std::size_t done = 0;
    while (done < data.size()) {
        int w = SSL_write(ssl_, data.data() + done, static_cast<int>(data.size() - done));
        if (w <= 0) throw std::runtime_error("ssl write failed");
        done += static_cast<std::size_t>(w);
    }
}

std::size_t WebSocketClient::read_some(char* buf, std::size_t n) {
    int r = SSL_read(ssl_, buf, static_cast<int>(n));
    return r > 0 ? static_cast<std::size_t>(r) : 0;
}

}
