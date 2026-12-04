#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

typedef struct ssl_st SSL;
typedef struct ssl_ctx_st SSL_CTX;

namespace arb {

namespace ws {

enum class Opcode : std::uint8_t { Continuation = 0, Text = 1, Binary = 2, Close = 8, Ping = 9, Pong = 10 };

struct Frame {
    bool fin = true;
    Opcode op = Opcode::Text;
    std::string payload;
};

std::string encode_frame(Opcode op, std::string_view payload, bool mask, std::uint32_t mask_key = 0);
std::size_t decode_frame(std::string_view buf, Frame& out);
std::string accept_key(std::string_view client_key);

}

struct Url {
    std::string host;
    std::string port = "443";
    std::string path = "/";
    static Url parse(const std::string& url);
};

class WebSocketClient {
public:
    using Handler = std::function<void(std::string_view)>;

    WebSocketClient();
    ~WebSocketClient();
    WebSocketClient(const WebSocketClient&) = delete;
    WebSocketClient& operator=(const WebSocketClient&) = delete;

    void connect(const std::string& url, const std::map<std::string, std::string>& headers = {});
    void send_text(std::string_view text);
    void run(const Handler& on_message, const std::function<bool()>& keep_going);
    void close();

private:
    void write_all(std::string_view data);
    std::size_t read_some(char* buf, std::size_t n);

    SSL_CTX* ctx_ = nullptr;
    SSL* ssl_ = nullptr;
    int fd_ = -1;
    std::string rx_;
};

}
