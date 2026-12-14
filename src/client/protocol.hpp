#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ep45::client {
using Bytes=std::vector<std::uint8_t>;
using Block=std::array<std::uint8_t,16>;
using View=std::span<const std::uint8_t>;

std::size_t payload_length(View header);
Bytes envelope(View payload);
struct PublicKey {
    Bytes exponent;
    std::array<std::uint8_t,128> modulus;
};
PublicKey read_advertisement(View payload);
class CounterStream {
public:
    CounterStream(const Block& key,const Block& iv);
    ~CounterStream();
    CounterStream(const CounterStream&)=delete;
    CounterStream& operator=(const CounterStream&)=delete;
    void apply(std::span<std::uint8_t> data);
private:
    struct State;
    std::unique_ptr<State> state_;
};
class LoginExchange {
public:
    explicit LoginExchange(const PublicKey& server);
    ~LoginExchange();
    LoginExchange(const LoginExchange&)=delete;
    LoginExchange& operator=(const LoginExchange&)=delete;
    const Bytes& request() const {return request_;}
    Bytes credentials(std::string_view name,std::string_view password);
    void decrypt(std::span<std::uint8_t> message);
private:
    Bytes request_;
    std::unique_ptr<CounterStream> outbound_,inbound_;
    bool submitted_=false;
};
struct LoginReply {
    std::uint8_t result,permission;
    std::uint32_t uid;
};
LoginReply read_login_reply(View payload);
struct Realm {
    std::uint8_t id,status;
    std::uint16_t users,capacity;
    std::string name;
};
std::vector<Realm> read_realm_list(View payload);
}
