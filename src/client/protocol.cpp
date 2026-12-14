#include "protocol.hpp"
#include "entry.hpp"
#include "zone_observation.hpp"
#include <algorithm>
#include <set>
#include <stdexcept>
#include <openssl/bn.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

namespace ep45::client {
namespace {
void demand(bool value,const char* message){if(!value)throw std::runtime_error(message);}
unsigned word(View data,std::size_t i){return unsigned(data[i])|(unsigned(data[i+1])<<8);}
std::uint32_t dword(View p,std::size_t i){
    return std::uint32_t(word(p,i))|(std::uint32_t(word(p,i+2))<<16);
}
void append_dword(Bytes& p,std::uint32_t value){
    for(unsigned i=0;i<4;++i)p.push_back(static_cast<std::uint8_t>(value>>(8*i)));
}
bool printable(std::string_view input){
    return !input.empty()&&input.size()<=12&&std::all_of(input.begin(),input.end(),
        [](unsigned char c){return c>=33&&c<=126;});
}
template<std::size_t N> struct Secret {
    std::array<std::uint8_t,N> bytes{};
    ~Secret(){OPENSSL_cleanse(bytes.data(),bytes.size());}
};
Block world_iv(const Block& iv){
    Secret<32> digest;
    unsigned length=0;
    demand(EVP_Digest(iv.data(),iv.size(),digest.bytes.data(),&length,EVP_sha256(),nullptr)==1&&length==32,
           "World IV derivation failed");
    Block result{};
    std::copy_n(digest.bytes.begin(),16,result.begin());
    return result;
}
using Num=std::unique_ptr<BIGNUM,decltype(&BN_clear_free)>;
Num number(View bytes){return Num(BN_lebin2bn(bytes.data(),static_cast<int>(bytes.size()),nullptr),BN_clear_free);}
void validate_key(const PublicKey& key){
    demand(!key.exponent.empty()&&key.exponent.size()<=64,"Invalid RSA exponent field");
    auto n=number(key.modulus),e=number(key.exponent);
    demand(n&&e&&BN_num_bits(n.get())==1024&&BN_is_odd(n.get())&&
           BN_is_odd(e.get())&&!BN_is_one(e.get())&&BN_cmp(e.get(),n.get())<0,
           "Invalid RSA public parameters");
}
}
std::size_t payload_length(View header){
    demand(header.size()==2,"Invalid frame header");
    const auto total=word(header,0);
    demand(total>=2&&total<=2048,"Invalid frame length");
    return total-2;
}
Bytes envelope(View payload){
    demand(payload.size()<=2046,"Payload too large");
    const auto total=payload.size()+2;
    Bytes result{static_cast<std::uint8_t>(total),static_cast<std::uint8_t>(total>>8)};
    result.insert(result.end(),payload.begin(),payload.end());
    return result;
}
PublicKey read_advertisement(View payload){
    demand(payload.size()==197&&word(payload,0)==0xa101&&payload[2]==0&&
           payload[3]>=1&&payload[3]<=64&&payload[4]==128,"Not a supported EP4 login advertisement");
    PublicKey key{};
    key.exponent.assign(payload.begin()+5,payload.begin()+5+payload[3]);
    std::copy(payload.begin()+69,payload.end(),key.modulus.begin());
    validate_key(key);
    return key;
}
struct CounterStream::State {
    std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)> ctx{EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free};
    Block counter{},block{};
    std::size_t consumed=16;
    ~State(){OPENSSL_cleanse(block.data(),block.size());OPENSSL_cleanse(counter.data(),counter.size());}
};
CounterStream::CounterStream(const Block& key,const Block& iv):state_(std::make_unique<State>()){
    demand(state_->ctx&&EVP_EncryptInit_ex(state_->ctx.get(),EVP_aes_128_ecb(),nullptr,key.data(),nullptr)==1&&
           EVP_CIPHER_CTX_set_padding(state_->ctx.get(),0)==1,"AES setup failed");
    state_->counter=iv;
}
CounterStream::~CounterStream()=default;
void CounterStream::apply(std::span<std::uint8_t> data){
    auto& s=*state_;
    for(auto& b:data){
        if(s.consumed==s.block.size()){
            int written=0;
            demand(EVP_EncryptUpdate(s.ctx.get(),s.block.data(),&written,s.counter.data(),16)==1&&written==16,
                   "AES stream failed");
            unsigned carry=1;
            for(auto& digit:s.counter){
                const unsigned sum=unsigned(digit)+carry;
                digit=static_cast<std::uint8_t>(sum);
                carry=sum>>8;
            }
            s.consumed=0;
        }
        b^=s.block[s.consumed++];
    }
}
LoginExchange::LoginExchange(const PublicKey& server){
    validate_key(server);
    // Fresh randomness, never the deterministic secret from a protocol fixture.
    // A 512-bit positive value fits every valid 1024-bit advertised modulus.
    Secret<128> plaintext;
    do {demand(RAND_priv_bytes(plaintext.bytes.data(),64)==1,"Random generation failed");}
    while(std::all_of(plaintext.bytes.begin(),plaintext.bytes.end(),[](auto b){return b==0;}));
    auto n=number(server.modulus),e=number(server.exponent),m=number(plaintext.bytes);
    Num encrypted(BN_new(),BN_clear_free);
    std::unique_ptr<BN_CTX,decltype(&BN_CTX_free)> ctx(BN_CTX_new(),BN_CTX_free);
    demand(n&&e&&m&&encrypted&&ctx,"RSA allocation failed");
    demand(BN_mod_exp(encrypted.get(),m.get(),e.get(),n.get(),ctx.get())==1,"RSA exchange failed");
    request_.resize(131);
    request_[0]=1;request_[1]=0xa1;request_[2]=128;
    demand(BN_bn2lebinpad(encrypted.get(),request_.data()+3,128)==128,"RSA serialization failed");
    Secret<32> digest;
    unsigned length=0;
    demand(HMAC(EVP_sha256(),plaintext.bytes.data(),128,server.modulus.data(),128,digest.bytes.data(),&length)&&
           length==32,"Session key derivation failed");
    Secret<16> key,iv;
    std::copy_n(digest.bytes.begin(),16,key.bytes.begin());
    std::copy_n(digest.bytes.begin()+16,16,iv.bytes.begin());
    outbound_=std::make_unique<CounterStream>(key.bytes,iv.bytes);
    inbound_=std::make_unique<CounterStream>(key.bytes,iv.bytes);
    key_=key.bytes;iv_=iv.bytes;
}
LoginExchange::~LoginExchange(){
    OPENSSL_cleanse(key_.data(),key_.size());
    OPENSSL_cleanse(iv_.data(),iv_.size());
    OPENSSL_cleanse(token_.data(),token_.size());
}
Bytes LoginExchange::credentials(std::string_view name,std::string_view password){
    demand(stage_==Stage::initial&&printable(name)&&printable(password),"Invalid or repeated credentials");
    Secret<47> packet;
    packet.bytes[0]=2;packet.bytes[1]=0xa1;
    std::copy(name.begin(),name.end(),packet.bytes.begin()+2);
    std::copy(password.begin(),password.end(),packet.bytes.begin()+34);
    stage_=Stage::credentials;
    outbound_->apply(packet.bytes);
    return Bytes(packet.bytes.begin(),packet.bytes.end());
}
void LoginExchange::decrypt(std::span<std::uint8_t> message){
    demand(stage_==Stage::credentials||stage_==Stage::authenticated||stage_==Stage::selecting,"Unexpected login receive state");
    inbound_->apply(message);
}
LoginReply LoginExchange::accept_login(View payload){
    demand(stage_==Stage::credentials,"Unexpected login response state");
    const auto result=read_login_reply(payload);
    if(result.result!=0){stage_=Stage::rejected;return result;}
    if(std::all_of(payload.begin()+8,payload.end(),[](auto b){return b==0;})) {
        stage_=Stage::rejected;
        throw std::runtime_error("Missing handoff token");
    }
    uid_=result.uid;
    std::copy_n(payload.begin()+8,16,token_.begin());
    stage_=Stage::authenticated;
    return result;
}
Bytes LoginExchange::select_realm(std::uint8_t realm,std::uint32_t version){
    demand(stage_==Stage::authenticated&&realm<254,"Invalid realm selection state");
    Bytes request{2,0xa2,realm};append_dword(request,version);
    selected_=realm;stage_=Stage::selecting;
    outbound_->apply(request);return request;
}
bool LoginExchange::accept_selection(View p){
    demand(stage_==Stage::selecting,"Unexpected realm reply state");
    stage_=Stage::rejected; // fail closed on refusal or mismatch
    demand(p.size()==7&&word(p,0)==0xa202,"Unexpected realm reply");
    if(p[2]>=0xfc)return false;
    demand(p[2]==selected_&&p[3]==127&&p[4]==0&&p[5]==0&&p[6]==1,"Refused unexpected/non-local world endpoint");
    stage_=Stage::transferred;return true;
}
Bytes LoginExchange::close_request(){
    demand(stage_==Stage::transferred,"Realm not transferred");
    Bytes packet{2,0};outbound_->apply(packet);stage_=Stage::closing;return packet;
}
std::unique_ptr<WorldExchange> LoginExchange::take_world(){
    demand(stage_==Stage::closing,"World handoff not ready or already consumed");
    Secret<16> derived;
    derived.bytes=world_iv(iv_);
    auto result=std::unique_ptr<WorldExchange>(new WorldExchange(key_,derived.bytes,uid_,token_));
    stage_=Stage::consumed;
    OPENSSL_cleanse(token_.data(),token_.size());
    OPENSSL_cleanse(key_.data(),key_.size());OPENSSL_cleanse(iv_.data(),iv_.size());
    outbound_.reset();inbound_.reset();return result;
}
WorldExchange::WorldExchange(const Block& key,const Block& iv,std::uint32_t uid,const Block& token)
    :outbound_(key,iv),inbound_(key,iv),uid_(uid),token_(token){}
WorldExchange::~WorldExchange(){OPENSSL_cleanse(token_.data(),token_.size());}
Bytes WorldExchange::take_claim(){
    demand(stage_==Stage::initial,"World claim already consumed");
    Bytes claim{1,0xa3};append_dword(claim,uid_);
    claim.insert(claim.end(),token_.begin(),token_.end());
    OPENSSL_cleanse(token_.data(),token_.size());
    stage_=Stage::claiming;return claim;
}
void WorldExchange::decrypt(std::span<std::uint8_t> p){
    demand(stage_==Stage::claiming||stage_==Stage::roster||stage_==Stage::creating||stage_==Stage::country_requested||stage_==Stage::preparing||stage_==Stage::observing_zone,"World receive outside session");
    if(stage_==Stage::observing_zone&&zone_cipher_)zone_cipher_->apply(p);
    else inbound_.apply(p);
}
void WorldExchange::accept_greeting(View p){
    demand(stage_==Stage::claiming&&p.size()==20&&word(p,0)==0xa301&&p[2]==0&&p[3]==2,
           "World greeting rejected or unsupported cipher mode");
    std::copy_n(p.begin()+4,16,zone_seed_.begin());
    stage_=Stage::roster;
}
Bytes WorldExchange::choose_country(const Roster& roster,std::uint8_t country){
    demand(stage_==Stage::roster&&!creation_attempted_,"Country request not allowed");
    auto packet=country_request(roster,country);
    outbound_.apply(packet);
    requested_country_=country;stage_=Stage::country_requested;
    return packet;
}
Bytes WorldExchange::create_character(const Roster& roster,const CreateCharacter& request){
    demand((stage_==Stage::roster||stage_==Stage::country_requested)&&!creation_attempted_,
           "Only one explicit create attempt is allowed");
    auto packet=creation_request(roster,request,stage_==Stage::country_requested?requested_country_:roster.country());
    outbound_.apply(packet);
    creation_attempted_=true;stage_=Stage::creating;
    return packet;
}
std::uint8_t WorldExchange::accept_create(View p){
    demand(stage_==Stage::creating&&p.size()==3&&word(p,0)==0x0102,"Invalid create response");
    stage_=Stage::roster;
    return p[2];
}
Bytes WorldExchange::select_character(const Roster& roster,std::uint8_t slot,std::uint32_t expected_id){
    demand(stage_==Stage::roster&&!creation_attempted_,"Character selection not available");
    auto packet=selection_request(roster,slot);
    demand(roster.slots()[slot].id==expected_id,"Selected slot does not match expected CharID");
    outbound_.apply(packet);selected_character_=expected_id;stage_=Stage::preparing;return packet;
}
void WorldExchange::finish_preparation(const EntryPreparation& preparation){
    demand(stage_==Stage::preparing&&preparation.complete()&&
           preparation.character_id()==selected_character_,"Character preparation incomplete or foreign");
    stage_=Stage::prepared;
}
Bytes WorldExchange::request_zone(ZoneReceiveMode mode){
    demand(stage_==Stage::prepared,"Zone request requires completed character preparation");
    demand(mode==ZoneReceiveMode::aes||mode==ZoneReceiveMode::xor_world,"Invalid explicit zone receive mode");
    // The test endpoint must already agree on the boundary. Never trial-decrypt.
    if(mode==ZoneReceiveMode::xor_world)zone_cipher_=std::make_unique<WorldXor>(zone_seed_);
    Bytes packet{1,2};
    outbound_.apply(packet);stage_=Stage::observing_zone;return packet;
}
void WorldExchange::finish_zone_observation(const ZoneObservation& observation){
    demand(stage_==Stage::observing_zone&&observation.complete()&&
           observation.character_id()==selected_character_,"Incomplete or foreign zone observation");
    stage_=Stage::zone_observed;
}
Bytes WorldExchange::close_request(){
    demand(stage_==Stage::roster||stage_==Stage::country_requested||stage_==Stage::prepared||stage_==Stage::zone_observed,"World roster session not established");
    Bytes packet{2,0};outbound_.apply(packet);stage_=Stage::closed;return packet;
}
Bytes country_request(const Roster& roster,std::uint8_t country){
    demand(roster.complete()&&country<=1&&
           std::none_of(roster.slots().begin(),roster.slots().end(),[](const auto& c){return c.id!=0;}),
           "Country change requires a complete empty test roster");
    return {9,1,country};
}
Bytes creation_request(const Roster& roster,const CreateCharacter& c,std::uint8_t country){
    demand(roster.complete()&&country<=1&&c.slot<5&&roster.slots()[c.slot].id==0&&
           c.family<4&&c.job<6&&c.sex<=1&&c.grow<=roster.max_grow(),"Invalid creation request or occupied slot");
    if(country!=roster.country()) (void)country_request(roster,country);
    // Existing EP4 class/race bitsets; server remains authoritative.
    constexpr std::array<unsigned,4> jobs{0x23,0x1c,0x34,0x0b};
    demand((jobs[c.family]&(1U<<c.job))!=0,"Invalid family/job combination");
    demand(c.name.size()>=2&&c.name.size()<=19&&std::all_of(c.name.begin(),c.name.end(),[](unsigned char b){
        return (b>='A'&&b<='Z')||(b>='a'&&b<='z')||(b>='0'&&b<='9');
    }),"Test character name must be 2..19 ASCII alphanumeric bytes");
    Bytes packet(31);
    packet[0]=2;packet[1]=1;packet[2]=c.slot;packet[3]=c.family;packet[4]=c.grow;
    packet[5]=c.hair;packet[6]=c.face;packet[7]=c.size;packet[8]=c.job;packet[9]=c.sex;
    std::copy(c.name.begin(),c.name.end(),packet.begin()+10);
    return packet;
}
Roster Roster::refresh(const Roster& original,std::uint8_t country){
    demand(original.complete()&&country<=1,"Invalid roster refresh context");
    Roster next;next.country_received_=true;next.country_=country;next.max_grow_=original.max_grow_;
    return next;
}
void verify_creation(const Roster& before,const Roster& after,const CreateCharacter& request){
    demand(before.complete()&&after.complete()&&request.slot<5&&before.slots()[request.slot].id==0&&
           before.max_grow()==after.max_grow(),"Incomplete creation refresh");
    for(std::size_t i=0;i<5;++i){
        const auto& c=after.slots()[i];
        if(i!=request.slot){demand(c==before.slots()[i],"Unrelated character slot changed");continue;}
        demand(c.id!=0&&c.level==1&&!c.pending_delete&&!c.rename&&c.name==request.name&&c.family==request.family&&c.grow==request.grow&&
               c.job==request.job&&c.sex==request.sex&&c.hair==request.hair&&c.face==request.face&&
               c.size==request.size,"Created character does not match requested identity");
    }
}
void verify_created_roster(const Roster& roster,std::uint8_t country,std::uint8_t slot,
                           std::uint32_t character_id,std::string_view name){
    demand(roster.complete()&&country<=1&&slot<5&&character_id>0&&character_id<=0x7fffffffU&&
           !name.empty()&&name.size()<=19,"Invalid fresh roster verification context");
    demand(roster.country()==country,"Persisted country differs from requested country");
    const auto& c=roster.slots()[slot];
    demand(c.id==character_id&&c.name==name&&c.level==1&&!c.pending_delete&&!c.rename,
           "Fresh roster character differs from expected creation");
}
void Roster::receive(View p){
    demand(!complete()&&p.size()>=2,"Unexpected roster packet");
    if(word(p,0)==0x0109){
        demand(!country_received_&&p.size()==4&&p[2]<=2&&p[3]<=3,"Invalid country/growth packet");
        country_=p[2];max_grow_=p[3];country_received_=true;return;
    }
    demand(country_received_&&word(p,0)==0x0101&&(p.size()==7||p.size()==83)&&p[2]<5,
           "Invalid character slot packet");
    const auto index=p[2];demand(!seen_[index],"Duplicate character slot");
    Character character;character.id=dword(p,3);
    if(p.size()==7){demand(character.id==0,"Nonempty short character slot");}
    else {
        demand(character.id>0&&character.id<=0x7fffffffU,"Invalid character ID");
        for(const auto& existing:slots_)demand(existing.id!=character.id,"Duplicate character ID");
        character.created=dword(p,7);
        character.level=static_cast<std::uint16_t>(word(p,11));
        character.family=p[13];character.grow=p[14];character.hair=p[15];character.face=p[16];
        character.size=p[17];character.job=p[18];character.sex=p[19];
        // Diagnostic bounds, not a change to original game rules.
        demand(character.level>=1&&character.level<=60&&character.family<4&&
               character.grow<=3&&character.job<6,"Character outside EP4.5 diagnostic range");
        character.map=static_cast<std::uint16_t>(word(p,20));
        for(std::size_t i=0;i<character.stats.size();++i)character.stats[i]=static_cast<std::uint16_t>(word(p,22+2*i));
        std::copy_n(p.begin()+40,8,character.equipment_type.begin());
        std::copy_n(p.begin()+48,8,character.equipment_id.begin());
        const auto begin=p.begin()+56,limit=p.begin()+75;
        character.name.assign(begin,std::find(begin,limit,0)); // 19 bytes, flags at 75/76
        demand(!character.name.empty()&&p[75]<=1&&p[76]<=1,"Invalid character name/flags");
        character.pending_delete=p[75]!=0;character.rename=p[76]!=0;
        std::copy_n(p.begin()+77,6,character.cloak.begin());
    }
    slots_[index]=std::move(character);seen_[index]=true;
}
bool Roster::complete() const noexcept{
    return country_received_&&std::all_of(seen_.begin(),seen_.end(),[](bool v){return v;});
}
LoginReply read_login_reply(View p){
    demand(p.size()==24&&word(p,0)==0xa102,"Unexpected login reply");
    std::uint32_t uid=0;
    for(unsigned i=0;i<4;++i)uid|=std::uint32_t(p[3+i])<<(8*i);
    demand(p[2]<=14&&((p[2]==0&&uid>0&&uid<=0x7fffffffU)||(p[2]!=0&&uid==0)),
           "Invalid login reply identity");
    return {p[2],p[7],uid};
}
std::vector<Realm> read_realm_list(View p){
    demand(p.size()>=3&&word(p,0)==0xa201&&p[2]>0&&p[2]<=48&&p.size()==3+std::size_t(p[2])*38,
           "Invalid realm list");
    std::vector<Realm> result;
    std::set<unsigned> ids;
    for(std::size_t i=3;i<p.size();i+=38){
        demand(p[i]<254&&ids.insert(p[i]).second,"Invalid realm ID");
        const auto begin=p.begin()+i+6,limit=begin+32;
        const auto end=std::find(begin,limit,0);
        demand(end!=limit,"Unterminated realm name");
        result.push_back({p[i],p[i+1],static_cast<std::uint16_t>(word(p,i+2)),
                          static_cast<std::uint16_t>(word(p,i+4)),std::string(begin,end)});
    }
    return result;
}
}
