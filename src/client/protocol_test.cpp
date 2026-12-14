#include "protocol.hpp"
#include <algorithm>
#include <utility>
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
        for(const auto& denied:std::vector<Bytes>{{2,0xa2,0,10,0,0,1},{2,0xa2,1,127,0,0,1},
                                                 {2,0xa2,254,0,0,0,0},{2,0xa2}}){
            LoginExchange session(server);
            (void)session.credentials("TestUser","Fixture123");
            session.accept_login(reply);(void)session.select_realm(0);
            if(denied.size()==7&&denied[2]==254)check(!session.accept_selection(denied));
            else reject([&]{session.accept_selection(denied);});
            reject([&]{session.accept_selection(Bytes{2,0xa2,0,127,0,0,1});});
            reject([&]{session.close_request();});reject([&]{session.take_world();});
        }
        LoginExchange missing(server);(void)missing.credentials("TestUser","Fixture123");
        auto empty_token=reply;std::fill(empty_token.begin()+8,empty_token.end(),0);
        reject([&]{missing.accept_login(empty_token);});
        reject([&]{missing.select_realm(0);});
        Roster populated;populated.receive(Bytes{9,1,1,2});
        Bytes hero(83);hero[0]=1;hero[1]=1;hero[2]=2;hero[3]=73;hero[7]=99;
        hero[11]=60;hero[13]=1;hero[14]=2;hero[15]=3;hero[16]=4;hero[17]=5;hero[18]=2;
        hero[20]=7;hero[22]=14;hero[45]=1;hero[53]=3;hero[56]='T';hero[75]=1;hero[77]=9;
        for(const auto [offset,value]:std::array<std::pair<std::size_t,std::uint8_t>,7>{{{11,0},{11,61},{13,4},{14,4},{18,6},{6,128},{75,2}}}){
            auto invalid=hero;invalid[offset]=value;
            reject([&]{populated.receive(invalid);});
        }
        populated.receive(hero);
        const auto& character=populated.slots()[2];
        check(character.id==73&&character.created==99&&character.level==60&&character.map==7&&
              character.family==1&&character.grow==2&&character.hair==3&&character.face==4&&
              character.size==5&&character.job==2&&character.stats[0]==14&&
              character.equipment_type[5]==1&&character.equipment_id[5]==3&&
              character.name=="T"&&character.pending_delete&&character.cloak[0]==9);
        hero[2]=1;reject([&]{populated.receive(hero);});
        for(auto slot:{0,1,3,4})populated.receive(Bytes{1,1,static_cast<std::uint8_t>(slot),0,0,0,0});
        check(populated.complete());
        // Creation request/refresh validation (no SQL writes in this fixture).
        Roster empty;
        empty.receive(Bytes{9,1,2,2});
        for(unsigned i=0;i<5;++i)empty.receive(Bytes{1,1,static_cast<std::uint8_t>(i),0,0,0,0});
        CreateCharacter request;request.slot=2;request.grow=1;request.hair=1;request.face=2;request.size=3;request.name="TestHero";
        check(country_request(empty,0)==Bytes({9,1,0}));
        reject([&]{country_request(populated,0);});
        const auto create=creation_request(empty,request,0);
        check(create.size()==31&&create[0]==2&&create[1]==1&&create[2]==2&&create[4]==1&&create[5]==1&&create[6]==2&&create[7]==3&&create[10]=='T');
        reject([&]{creation_request(empty,request,2);});
        reject([&]{creation_request(populated,request,0);});
        auto invalid_request=request;invalid_request.job=2;reject([&]{creation_request(empty,invalid_request,0);});
        invalid_request=request;invalid_request.grow=3;reject([&]{creation_request(empty,invalid_request,0);});
        invalid_request=request;invalid_request.name="Bad Name";reject([&]{creation_request(empty,invalid_request,0);});
        auto refreshed=Roster::refresh(empty,0);
        Bytes new_hero(83);new_hero[0]=1;new_hero[1]=1;new_hero[2]=2;new_hero[3]=74;
        new_hero[11]=1;new_hero[14]=1;new_hero[15]=1;new_hero[16]=2;new_hero[17]=3;
        std::copy(request.name.begin(),request.name.end(),new_hero.begin()+56);
        refreshed.receive(new_hero);
        reject([&]{verify_creation(empty,refreshed,request);});
        for(unsigned i:{0,1,3,4})refreshed.receive(Bytes{1,1,static_cast<std::uint8_t>(i),0,0,0,0});
        verify_creation(empty,refreshed,request);
        verify_created_roster(refreshed,0,2,74,"TestHero");
        reject([&]{verify_created_roster(refreshed,1,2,74,"TestHero");});
        reject([&]{verify_created_roster(refreshed,0,2,75,"TestHero");});
        reject([&]{verify_created_roster(refreshed,0,3,74,"TestHero");});
        reject([&]{verify_created_roster(refreshed,0,2,74,"WrongHero");});
        invalid_request=request;invalid_request.sex=2;reject([&]{creation_request(empty,invalid_request,0);});
        invalid_request=request;invalid_request.name="OtherHero";reject([&]{verify_creation(empty,refreshed,invalid_request);});
        std::cout<<"Client framing, RSA, AES, handoff rejection and full roster parsing passed.\n";
        return 0;
    }catch(const std::exception& error){std::cerr<<error.what()<<'\n';return 1;}
}
