#include "protocol.hpp"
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
bool printable(std::string_view input){
    return !input.empty()&&input.size()<=12&&std::all_of(input.begin(),input.end(),
        [](unsigned char c){return c>=33&&c<=126;});
}
template<std::size_t N> struct Secret {
    std::array<std::uint8_t,N> bytes{};
    ~Secret(){OPENSSL_cleanse(bytes.data(),bytes.size());}
};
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
}
LoginExchange::~LoginExchange()=default;
Bytes LoginExchange::credentials(std::string_view name,std::string_view password){
    demand(!submitted_&&printable(name)&&printable(password),"Invalid or repeated credentials");
    Secret<47> packet;
    packet.bytes[0]=2;packet.bytes[1]=0xa1;
    std::copy(name.begin(),name.end(),packet.bytes.begin()+2);
    std::copy(password.begin(),password.end(),packet.bytes.begin()+34);
    submitted_=true;
    outbound_->apply(packet.bytes);
    return Bytes(packet.bytes.begin(),packet.bytes.end());
}
void LoginExchange::decrypt(std::span<std::uint8_t> message){
    demand(submitted_,"No credentials submitted");
    inbound_->apply(message);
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
