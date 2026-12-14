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
struct LoginReply {
    std::uint8_t result,permission;
    std::uint32_t uid;
};
struct WorldExchange;
class Roster;
class EntryPreparation;
class ZoneObservation;
class WorldXor;
enum class ZoneReceiveMode { aes, xor_world };
struct CreateCharacter;
class LoginExchange {
public:
    explicit LoginExchange(const PublicKey& server);
    ~LoginExchange();
    LoginExchange(const LoginExchange&)=delete;
    LoginExchange& operator=(const LoginExchange&)=delete;
    const Bytes& request() const {return request_;}
    Bytes credentials(std::string_view name,std::string_view password);
    void decrypt(std::span<std::uint8_t> message);
    LoginReply accept_login(View payload);
    Bytes select_realm(std::uint8_t realm,std::uint32_t version=0xffffffffU);
    bool accept_selection(View payload);
    Bytes close_request();
    std::unique_ptr<WorldExchange> take_world();
private:
    Bytes request_;
    std::unique_ptr<CounterStream> outbound_,inbound_;
    enum class Stage { initial, credentials, authenticated, selecting, transferred, closing, consumed, rejected };
    Stage stage_=Stage::initial;
    Block key_{},iv_{},token_{};
    std::uint32_t uid_=0;
    std::uint8_t selected_=255;
};
struct WorldExchange {
    ~WorldExchange();
    WorldExchange(const WorldExchange&)=delete;
    WorldExchange& operator=(const WorldExchange&)=delete;
    Bytes take_claim();
    void decrypt(std::span<std::uint8_t> message);
    void accept_greeting(View payload);
    Bytes choose_country(const Roster& roster,std::uint8_t country);
    Bytes create_character(const Roster& roster,const CreateCharacter& request);
    std::uint8_t accept_create(View payload);
    Bytes select_character(const Roster& roster,std::uint8_t slot,std::uint32_t expected_id);
    void finish_preparation(const EntryPreparation& preparation);
    Bytes request_zone(ZoneReceiveMode mode=ZoneReceiveMode::aes);
    void finish_zone_observation(const ZoneObservation& observation);
    Bytes close_request();
private:
    friend class LoginExchange;
    WorldExchange(const Block& key,const Block& iv,std::uint32_t uid,const Block& token);
    CounterStream outbound_,inbound_;
    std::uint32_t uid_;
    Block token_,zone_seed_{};
    std::unique_ptr<WorldXor> zone_cipher_;
    enum class Stage { initial, claiming, roster, country_requested, creating, preparing, prepared, observing_zone, zone_observed, closed };
    Stage stage_=Stage::initial;
    std::uint8_t requested_country_=2;
    bool creation_attempted_=false;
    std::uint32_t selected_character_=0;
};
struct Character {
    std::uint32_t id=0,created=0;
    std::uint16_t level=0,map=0;
    std::uint8_t family=0,grow=0,hair=0,face=0,size=0,job=0,sex=0;
    std::array<std::uint16_t,9> stats{};
    std::array<std::uint8_t,8> equipment_type{},equipment_id{};
    std::array<std::uint8_t,6> cloak{};
    std::string name;
    bool pending_delete=false,rename=false;
    bool operator==(const Character&) const = default;
};
struct CreateCharacter {
    std::uint8_t slot=0,family=0,grow=0,hair=0,face=0,size=0,job=0,sex=0;
    std::string name;
};
class Roster {
public:
    static Roster refresh(const Roster& original,std::uint8_t country);
    void receive(View payload);
    bool complete() const noexcept;
    std::uint8_t country() const {return country_;}
    std::uint8_t max_grow() const {return max_grow_;}
    const std::array<Character,5>& slots() const {return slots_;}
private:
    bool country_received_=false;
    std::uint8_t country_=2,max_grow_=0;
    std::array<bool,5> seen_{};
    std::array<Character,5> slots_{};
};
Bytes country_request(const Roster&,std::uint8_t country);
Bytes creation_request(const Roster&,const CreateCharacter&,std::uint8_t effective_country);
void verify_creation(const Roster& before,const Roster& after,const CreateCharacter& request);
// Read-only fresh-login check for a just-created, not yet played test character.
void verify_created_roster(const Roster&,std::uint8_t country,std::uint8_t slot,
                           std::uint32_t character_id,std::string_view name);
LoginReply read_login_reply(View payload);
struct Realm {
    std::uint8_t id,status;
    std::uint16_t users,capacity;
    std::string name;
};
std::vector<Realm> read_realm_list(View payload);
}
