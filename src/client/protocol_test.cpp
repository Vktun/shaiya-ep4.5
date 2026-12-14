#include "protocol.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <openssl/bn.h>
#include <openssl/hmac.h>
#include <openssl/evp.h>
#include <openssl/core_names.h>
#include <openssl/rsa.h>
using namespace ep45::client;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("Protocol fixture mismatch");}
template<class F> void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Invalid fixture accepted");}
Bytes hex(std::string_view text){
    Bytes result;for(std::size_t i=0;i<text.size();i+=2)result.push_back(static_cast<std::uint8_t>(std::stoi(std::string(text.substr(i,2)),nullptr,16)));
    return result;
}
}
int main(){
    try{
        check(envelope(Bytes{1,0xa1})==Bytes({4,0,1,0xa1}));
        check(payload_length(Bytes{0,8})==2046);
        reject([]{payload_length(Bytes{1,0});});reject([]{payload_length(Bytes{1,8});});
        reject([]{envelope(Bytes(2047));});
        Block zero{};
        CounterStream stream(zero,zero);
        Bytes data(32);
        stream.apply(std::span(data).first(7));stream.apply(std::span(data).subspan(7));
        check(data==hex("66e94bd4ef8a2c3b884cfa59ca342b2e47711816e91d6ff059bbbf2bf58e0fd3"));
        CounterStream inverse(zero,zero);inverse.apply(data);check(data==Bytes(32));
        // Independent RSA private operation checks the real client exchange.
        std::unique_ptr<EVP_PKEY_CTX,decltype(&EVP_PKEY_CTX_free)> generator(EVP_PKEY_CTX_new_id(EVP_PKEY_RSA,nullptr),EVP_PKEY_CTX_free);
        check(generator&&EVP_PKEY_keygen_init(generator.get())==1&&EVP_PKEY_CTX_set_rsa_keygen_bits(generator.get(),1024)==1);
        EVP_PKEY* raw=nullptr;check(EVP_PKEY_keygen(generator.get(),&raw)==1);
        std::unique_ptr<EVP_PKEY,decltype(&EVP_PKEY_free)> rsa(raw,EVP_PKEY_free);
        auto param=[&](const char* name){
            BIGNUM* n=nullptr;check(EVP_PKEY_get_bn_param(rsa.get(),name,&n)==1);
            return std::unique_ptr<BIGNUM,decltype(&BN_clear_free)>(n,BN_clear_free);
        };
        auto n=param(OSSL_PKEY_PARAM_RSA_N),e=param(OSSL_PKEY_PARAM_RSA_E),d=param(OSSL_PKEY_PARAM_RSA_D);
        Bytes greeting(197);greeting[0]=1;greeting[1]=0xa1;greeting[3]=4;greeting[4]=128;
        check(BN_bn2lebinpad(n.get(),greeting.data()+69,128)==128&&BN_bn2lebinpad(e.get(),greeting.data()+5,4)==4);
        auto server=read_advertisement(greeting);
        reject([&]{auto invalid=greeting;invalid[3]=65;read_advertisement(invalid);});
        LoginExchange exchange(server),another(server);
        check(exchange.request()!=another.request()&&exchange.request().size()==131);
        std::unique_ptr<BIGNUM,decltype(&BN_clear_free)> c(BN_lebin2bn(exchange.request().data()+3,128,nullptr),BN_clear_free),m(BN_new(),BN_clear_free);
        std::unique_ptr<BN_CTX,decltype(&BN_CTX_free)> context(BN_CTX_new(),BN_CTX_free);
        check(c&&m&&context&&BN_mod_exp(m.get(),c.get(),d.get(),n.get(),context.get())==1);
        std::array<std::uint8_t,128> secret{};check(BN_bn2lebinpad(m.get(),secret.data(),128)==128);
        std::array<std::uint8_t,32> digest{};unsigned length=0;
        check(HMAC(EVP_sha256(),secret.data(),128,server.modulus.data(),128,digest.data(),&length)&&length==32);
        Block key{},iv{};std::copy_n(digest.begin(),16,key.begin());std::copy_n(digest.begin()+16,16,iv.begin());
        CounterStream server_receive(key,iv),server_send(key,iv);
        reject([&]{exchange.credentials("TooLong123456","Fixture123");});
        auto credentials=exchange.credentials("TestUser","Fixture123");
        server_receive.apply(credentials);
        check(credentials.size()==47&&credentials[0]==2&&credentials[1]==0xa1&&
              std::string(credentials.begin()+2,credentials.begin()+10)=="TestUser"&&
              std::string(credentials.begin()+34,credentials.begin()+44)=="Fixture123");
        reject([&]{exchange.credentials("TestUser","Fixture123");});
        Bytes reply(24);reply[0]=2;reply[1]=0xa1;reply[3]=42;reply[7]=11;
        for(unsigned i=0;i<16;++i)reply[8+i]=static_cast<std::uint8_t>(i+1);
        server_send.apply(reply);exchange.decrypt(reply);check(exchange.accept_login(reply).uid==42);
        reject([&]{exchange.accept_login(reply);});
        reject([&]{exchange.take_world();});
        Bytes realms(41);realms[0]=1;realms[1]=0xa2;realms[2]=1;realms[4]=2;realms[9]='T';
        server_send.apply(realms);exchange.decrypt(realms);check(read_realm_list(realms).front().status==2);
        realms.pop_back();reject([&]{read_realm_list(realms);});
        auto select=exchange.select_realm(0);server_receive.apply(select);
        check(select==Bytes({2,0xa2,0,255,255,255,255}));
        reject([&]{exchange.select_realm(0);});
        check(exchange.accept_selection(Bytes{2,0xa2,0,127,0,0,1}));
        auto close=exchange.close_request();server_receive.apply(close);check(close==Bytes({2,0}));
        auto world=exchange.take_world();reject([&]{exchange.take_world();});
        auto claim=world->take_claim();check(claim.size()==22&&claim[2]==42&&claim[6]==1&&claim[21]==16);
        reject([&]{world->take_claim();});
        check(EVP_Digest(iv.data(),iv.size(),digest.data(),&length,EVP_sha256(),nullptr)==1&&length==32);
        Block game_iv{};std::copy_n(digest.begin(),16,game_iv.begin());
        CounterStream world_sender(key,game_iv),world_receiver(key,game_iv);
        Bytes welcome(20);welcome[0]=1;welcome[1]=0xa3;welcome[3]=2;
        world_sender.apply(welcome);world->decrypt(welcome);world->accept_greeting(welcome);
        auto world_close=world->close_request();world_receiver.apply(world_close);check(world_close==Bytes({2,0}));
        Roster roster;
        reject([&]{roster.receive(Bytes{1,1,0,0,0,0,0});});
        roster.receive(Bytes{9,1,2,2});reject([&]{roster.receive(Bytes{9,1,2,2});});
        roster.receive(Bytes{1,1,0,0,0,0,0});
        reject([&]{roster.receive(Bytes{1,1,0,0,0,0,0});});
        reject([&]{roster.receive(Bytes{1,1,5,0,0,0,0});});
        check(!roster.complete());
        for(unsigned i=1;i<5;++i)roster.receive(Bytes{1,1,static_cast<std::uint8_t>(i),0,0,0,0});
        check(roster.complete()&&roster.country()==2);
        reject([&]{roster.receive(Bytes{1,1,0,0,0,0,0});});
        std::cout<<"Client framing, RSA, AES counter and login parsing passed.\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
