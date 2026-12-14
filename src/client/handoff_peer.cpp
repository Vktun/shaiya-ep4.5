// Test-only synthetic login/world peer. The Python harness owns both sockets.
// RSA private operations independently derive the expected client secrets.
#include "entry.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <openssl/bn.h>
#include <openssl/core_names.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rsa.h>
using namespace ep45::client;
namespace {
void check(bool value){if(!value)throw std::runtime_error("Synthetic handoff peer mismatch");}
void emit(View data){
    static constexpr char digits[]="0123456789abcdef";
    for(auto b:data)std::cout<<digits[b>>4]<<digits[b&15];
    std::cout<<std::endl;
}
Bytes input(){
    std::string text;check(bool(std::getline(std::cin,text))&&text.size()%2==0&&text.size()<=4092);
    Bytes data;
    auto nibble=[](char c)->unsigned{
        if(c>='0'&&c<='9')return unsigned(c-'0');
        if(c>='a'&&c<='f')return unsigned(c-'a'+10);
        throw std::runtime_error("Invalid fixture hex");
    };
    for(std::size_t i=0;i<text.size();i+=2)data.push_back(static_cast<std::uint8_t>((nibble(text[i])<<4)|nibble(text[i+1])));
    return data;
}
void send(CounterStream& stream,Bytes payload){stream.apply(payload);emit(payload);}
Bytes receive(CounterStream& stream){auto p=input();stream.apply(p);return p;}
}
int main(int argc,char** argv){
    const bool create=argc==2&&std::string_view(argv[1])=="create";
    const bool reject_create=argc==2&&std::string_view(argv[1])=="reject";
    const bool creation=create||reject_create;
    const bool select_mismatch=argc==2&&std::string_view(argv[1])=="select-mismatch";
    const bool zone_xor=argc==2&&(std::string_view(argv[1])=="zone-xor"||std::string_view(argv[1])=="zone-xor-missing-self");
    const bool zone_bad=argc==2&&(std::string_view(argv[1])=="zone-missing-self"||std::string_view(argv[1])=="zone-xor-missing-self");
    const bool zone=(argc==2&&std::string_view(argv[1])=="zone")||zone_bad||zone_xor;
    const bool select=(argc==2&&std::string_view(argv[1])=="select")||select_mismatch||zone;
    const bool verify_mismatch=argc==2&&std::string_view(argv[1])=="verify-mismatch";
    try{
        using Number=std::unique_ptr<BIGNUM,decltype(&BN_clear_free)>;
        std::unique_ptr<EVP_PKEY_CTX,decltype(&EVP_PKEY_CTX_free)> generator(EVP_PKEY_CTX_new_id(EVP_PKEY_RSA,nullptr),EVP_PKEY_CTX_free);
        check(generator&&EVP_PKEY_keygen_init(generator.get())==1&&EVP_PKEY_CTX_set_rsa_keygen_bits(generator.get(),1024)==1);
        EVP_PKEY* raw=nullptr;check(EVP_PKEY_keygen(generator.get(),&raw)==1);
        std::unique_ptr<EVP_PKEY,decltype(&EVP_PKEY_free)> rsa(raw,EVP_PKEY_free);
        auto param=[&](const char* name){
            BIGNUM* n=nullptr;check(EVP_PKEY_get_bn_param(rsa.get(),name,&n)==1);return Number(n,BN_clear_free);
        };
        const auto n=param(OSSL_PKEY_PARAM_RSA_N),e=param(OSSL_PKEY_PARAM_RSA_E),d=param(OSSL_PKEY_PARAM_RSA_D);
        Bytes greeting(197);greeting[0]=1;greeting[1]=0xa1;greeting[3]=4;greeting[4]=128;
        check(BN_bn2lebinpad(n.get(),greeting.data()+69,128)==128&&BN_bn2lebinpad(e.get(),greeting.data()+5,4)==4);
        emit(greeting);
        const auto request=input();check(request.size()==131&&request[0]==1&&request[1]==0xa1&&request[2]==128);
        Number encrypted(BN_lebin2bn(request.data()+3,128,nullptr),BN_clear_free),plain(BN_new(),BN_clear_free);
        std::unique_ptr<BN_CTX,decltype(&BN_CTX_free)> context(BN_CTX_new(),BN_CTX_free);
        check(encrypted&&plain&&context&&BN_mod_exp(plain.get(),encrypted.get(),d.get(),n.get(),context.get())==1);
        std::array<std::uint8_t,128> secret{};check(BN_bn2lebinpad(plain.get(),secret.data(),128)==128);
        std::array<std::uint8_t,32> digest{};unsigned len=0;
        check(HMAC(EVP_sha256(),secret.data(),128,greeting.data()+69,128,digest.data(),&len)&&len==32);
        Block key{},iv{};std::copy_n(digest.begin(),16,key.begin());std::copy_n(digest.begin()+16,16,iv.begin());
        CounterStream login_read(key,iv),login_write(key,iv);
        const auto creds=receive(login_read);Bytes expected(47);expected[0]=2;expected[1]=0xa1;
        std::string username="TestUser",password="Fixture123";
        std::copy(username.begin(),username.end(),expected.begin()+2);
        std::copy(password.begin(),password.end(),expected.begin()+34);check(creds==expected);
        Bytes reply(24);reply[0]=2;reply[1]=0xa1;reply[3]=42;reply[7]=11;
        Block token{};for(unsigned i=0;i<16;++i)token[i]=static_cast<std::uint8_t>(i+100);
        std::copy(token.begin(),token.end(),reply.begin()+8);send(login_write,reply);
        Bytes list(41);list[0]=1;list[1]=0xa2;list[2]=1;list[3]=0;list[7]=16;list[9]='T';
        send(login_write,list);
        check(receive(login_read)==Bytes({2,0xa2,0,255,255,255,255}));
        send(login_write,{2,0xa2,0,127,0,0,1});
        check(receive(login_read)==Bytes({2,0}));
        std::cout<<"CLOSE"<<std::endl;
        Bytes claim{1,0xa3,42,0,0,0};claim.insert(claim.end(),token.begin(),token.end());
        check(input()==claim);
        check(EVP_Digest(iv.data(),iv.size(),digest.data(),&len,EVP_sha256(),nullptr)==1&&len==32);
        Block game_iv{};std::copy_n(digest.begin(),16,game_iv.begin());
        CounterStream game_read(key,game_iv),game_write(key,game_iv);
        Block zone_seed{};for(unsigned i=0;i<16;++i)zone_seed[i]=static_cast<std::uint8_t>(i+11);
        Bytes world(20,0);world[0]=1;world[1]=0xa3;world[3]=2;
        std::copy(zone_seed.begin(),zone_seed.end(),world.begin()+4);send(game_write,world);
        send(game_write,{9,1,static_cast<std::uint8_t>(creation?2:verify_mismatch?0:1),2});
        if(creation){
            for(unsigned i=0;i<5;++i)send(game_write,{1,1,static_cast<std::uint8_t>(i),0,0,0,0});
            check(receive(game_read)==Bytes({9,1,0}));
            Bytes request(31);request[0]=2;request[1]=1;request[2]=2;request[4]=1;
            request[5]=1;request[6]=2;request[7]=3;
            std::string name="FixtureHero";std::copy(name.begin(),name.end(),request.begin()+10);
            check(receive(game_read)==request);
            send(game_write,{2,1,static_cast<std::uint8_t>(reject_create?1:0)});
        }
        if(!reject_create){
        for(unsigned i:{0,1,3,4})send(game_write,{1,1,static_cast<std::uint8_t>(i),0,0,0,0});
        Bytes character(83);character[0]=1;character[1]=1;character[2]=2;character[3]=73;
        character[11]=1;character[20]=7;character[22]=10;character[40]=1;character[48]=3;
        const std::string name="FixtureHero";std::copy(name.begin(),name.end(),character.begin()+56);
        if(creation){character[14]=1;character[15]=1;character[16]=2;character[17]=3;}
        send(game_write,character);
        }
        if(verify_mismatch)return 0;
        if(select){
            check(receive(game_read)==Bytes({4,1,73,0,0,0}));
            send(game_write,{0x0b,5,73,0,0,0,2,50,0});
            send(game_write,{4,1,0,static_cast<std::uint8_t>(select_mismatch?74:73),0,0,0});
            if(select_mismatch)return 0;
            send(game_write,{4,4,1,0,0,0});
            Bytes data(59);data[0]=5;data[1]=1;data[6]=100;data[8]=50;data[10]=75;
            send(game_write,data);
            send(game_write,{8,1,0});
            send(game_write,{0x14,1,1,0,0,0});
            send(game_write,{0x1b,2,0,1});
            send(game_write,{0x0b,1,0});
        }
        if(zone){
            check(receive(game_read)==Bytes({1,2}));
            Bytes view(29);view[0]=1;view[1]=2;view[2]=static_cast<std::uint8_t>(zone_bad?74:73);
            view[6]=1;view[9]=0;view[10]=0;view[11]=0x80;view[12]=0x3f; // x=1
            WorldXor xor_cipher(zone_seed);
            auto scene_send=[&](Bytes p){if(zone_xor){xor_cipher.apply(p);emit(p);}else send(game_write,std::move(p));};
            scene_send(view);
            scene_send({0x1c,5,73,0,0,0,3,4});
            scene_send({0x51,4,0,1,2});
            if(zone_bad)return 0;
        }
        check(receive(game_read)==Bytes({2,0}));
        std::cout<<"CLOSE"<<std::endl;
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
