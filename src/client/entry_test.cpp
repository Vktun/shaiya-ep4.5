#include "entry.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>
using namespace ep45::client;
namespace {
void check(bool ok){if(!ok)throw std::runtime_error("Entry fixture mismatch");}
template<class F>void reject(F f){try{f();}catch(const std::exception&){return;}throw std::runtime_error("Invalid entry accepted");}
}
int main(){
    try{
        Block seed{};for(unsigned i=0;i<16;++i)seed[i]=static_cast<std::uint8_t>(i);
        WorldXor xor_stream(seed);
        Bytes data(16);for(unsigned i=0;i<16;++i)data[i]=static_cast<std::uint8_t>(i);
        xor_stream.apply(data);check(data==Bytes({0x43,0xc7,0x9a,0x53,0xa7,0xd9,0xe3,0xf9,0xd3,0xaf,0x93,0x23,0xe2,0x37,0x87,0x9e}));
        xor_stream.apply(data);for(unsigned i=0;i<16;++i)check(data[i]==i);
        reject([&]{Bytes too_big(2047);xor_stream.apply(too_big);});
        Roster roster;roster.receive(Bytes{9,1,1,2});
        Bytes hero(83);hero[0]=1;hero[1]=1;hero[2]=2;hero[3]=73;hero[11]=1;hero[56]='T';
        roster.receive(hero);for(unsigned i:{0,1,3,4})roster.receive(Bytes{1,1,static_cast<std::uint8_t>(i),0,0,0,0});
        check(selection_request(roster,2)==Bytes({4,1,73,0,0,0}));reject([&]{selection_request(roster,0);});
        EntryPreparation invalid(73);reject([&]{invalid.receive(Bytes{4,1,0,74,0,0,0});});
        reject([&]{invalid.receive(Bytes{4,1,0,73,0,0,0});});
        EntryPreparation entry(73);
        reject([&]{entry.character();});
        entry.receive(Bytes{0x0b,5,73,0,0,0,2,50,0});
        entry.receive(Bytes{4,1,0,73,0,0,0});entry.receive(Bytes{4,4,1,0,0,0});
        Bytes body(59);body[0]=5;body[1]=1;body[6]=100;body[8]=50;body[10]=75;
        entry.receive(body);entry.receive(Bytes{8,1,0});entry.receive(Bytes{0x14,1,1,0,0,0});
        entry.receive(Bytes{0x1b,2,0,1});entry.receive(Bytes{0x0b,1,0});
        check(entry.complete()&&entry.character().max_hp==100&&entry.world_day()==1);
        reject([&]{entry.receive(Bytes{0x0b,1,0});});
        EntryPreparation short_entry(73);short_entry.receive(Bytes{4,1,0,73,0,0,0});short_entry.receive(Bytes{4,4,0,0,0,0});
        reject([&]{short_entry.receive(Bytes{0x0b,1,0});});
        EntryPreparation early(73);reject([&]{early.receive(body);});
        EntryPreparation foreign(73);reject([&]{foreign.receive(Bytes{0x0b,5,74,0,0,0,2,50,0});});
        EntryPreparation malformed(73);malformed.receive(Bytes{4,1,0,73,0,0,0});malformed.receive(Bytes{4,4,0,0,0,0});
        auto nonfinite=body;nonfinite[32]=128;nonfinite[33]=127;
        reject([&]{malformed.receive(nonfinite);});
        check(entry.character_id()==73&&entry.other_packets()==1);
        std::cout<<"Selection, preparation and world XOR fixtures passed.\n";return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
