#include "protocol.hpp"
#include "entry.hpp"
#include "zone_observation.hpp"
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <openssl/crypto.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace {
using namespace ep45::client;
#ifdef _WIN32
using Socket=SOCKET;
constexpr Socket invalid=INVALID_SOCKET;
void close_socket(Socket s){closesocket(s);}
struct Platform {
    Platform(){WSADATA data{};if(WSAStartup(MAKEWORD(2,2),&data)!=0)throw std::runtime_error("Winsock unavailable");}
    ~Platform(){WSACleanup();}
};
#else
using Socket=int;
constexpr Socket invalid=-1;
void close_socket(Socket s){::close(s);}
struct Platform {};
#endif
struct Connection {
    Socket fd=invalid;
    explicit Connection(unsigned port){
        fd=::socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        if(fd==invalid)throw std::runtime_error("Socket failed");
        try {
#ifdef _WIN32
            DWORD ms=5000;
            if(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,reinterpret_cast<const char*>(&ms),sizeof(ms))||
               setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,reinterpret_cast<const char*>(&ms),sizeof(ms)))
#else
            timeval ms{5,0};
            if(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&ms,sizeof(ms))||
               setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&ms,sizeof(ms)))
#endif
                throw std::runtime_error("Socket timeout setup failed");
            sockaddr_in addr{};
            addr.sin_family=AF_INET;addr.sin_port=htons(static_cast<unsigned short>(port));
            addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
            if(::connect(fd,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))!=0)
                throw std::runtime_error("Local login endpoint unavailable");
        }catch(...){close_socket(fd);fd=invalid;throw;}
    }
    ~Connection(){if(fd!=invalid)close_socket(fd);}
    Connection(const Connection&)=delete;
    void expect_close(){
        char b=0;
        if(::recv(fd,&b,1,0)!=0)throw std::runtime_error("Expected server TCP close");
    }
    void read(std::span<std::uint8_t> remaining){
        while(!remaining.empty()){
            auto n=::recv(fd,reinterpret_cast<char*>(remaining.data()),static_cast<int>(remaining.size()),0);
            if(n<=0)throw std::runtime_error("TCP receive failed or timed out");
            remaining=remaining.subspan(static_cast<std::size_t>(n));
        }
    }
    Bytes packet(){
        std::array<std::uint8_t,2> header{};
        read(header);
        Bytes payload(payload_length(header));
        read(payload);
        return payload;
    }
    void send_packet(View data){
        const auto framed=envelope(data);
        View remaining(framed);
        while(!remaining.empty()){
            const auto n=::send(fd,reinterpret_cast<const char*>(remaining.data()),
                static_cast<int>(remaining.size()),
#ifdef _WIN32
                0
#else
                MSG_NOSIGNAL
#endif
            );
            if(n<=0)throw std::runtime_error("TCP send failed or timed out");
            remaining=remaining.subspan(static_cast<std::size_t>(n));
        }
    }
};
struct Wipe {
    Bytes& value;
    ~Wipe(){if(!value.empty())OPENSSL_cleanse(value.data(),value.size());}
};
unsigned parse_number(std::string_view text,unsigned minimum,unsigned maximum){
    unsigned value=0;
    const auto parsed=std::from_chars(text.data(),text.data()+text.size(),value);
    if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||value<minimum||value>maximum)
        throw std::invalid_argument("Invalid numeric option");
    return value;
}
struct Password {
    std::string value;
    ~Password(){if(!value.empty())OPENSSL_cleanse(value.data(),value.size());}
};
void read_password(Password& password){
#ifdef _WIN32
    HANDLE input=GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode=0;
    const bool console=GetConsoleMode(input,&mode)!=0;
    if(console&&!SetConsoleMode(input,mode&~ENABLE_ECHO_INPUT))throw std::runtime_error("Cannot disable echo");
    struct Restore{HANDLE h;DWORD m;bool active;~Restore(){if(active)SetConsoleMode(h,m);}} restore{input,mode,console};
#else
    const bool console=isatty(STDIN_FILENO);
    termios mode{};
    if(console){
        if(tcgetattr(STDIN_FILENO,&mode)!=0)throw std::runtime_error("Cannot read terminal settings");
        auto hidden=mode;hidden.c_lflag&=~ECHO;
        if(tcsetattr(STDIN_FILENO,TCSANOW,&hidden)!=0)throw std::runtime_error("Cannot disable echo");
    }
    struct Restore{termios m;bool active;~Restore(){if(active)tcsetattr(STDIN_FILENO,TCSANOW,&m);}} restore{mode,console};
#endif
    std::cerr<<"Password: ";
    if(!std::getline(std::cin,password.value))throw std::runtime_error("No password provided");
    if(console)std::cerr<<'\n';
}
}
int main(int argc,char** argv){
    const std::string_view mode=argc>1?argv[1]:"";
    const bool create_mode=mode=="--create-test";
    const bool verify_mode=mode=="--verify-created";
    const bool zone_xor=mode=="--zone-xor-test";
    const bool zone_mode=mode=="--zone-test"||zone_xor;
    const bool select_mode=mode=="--select-test"||zone_mode;
    const bool roster_mode=mode=="--roster"||create_mode||verify_mode||select_mode;
    if(!((argc==3&&(mode=="--greeting-only"||mode=="--login"))||(argc==5&&mode=="--roster")||(argc==15&&create_mode)||(argc==10&&verify_mode)||(argc==8&&select_mode))){
        std::cerr<<"Usage: ep45-client-login --greeting-only|--login PORT | --roster LOGIN_PORT WORLD_PORT REALM_ID | --select-test|--zone-test|--zone-xor-test LOGIN_PORT WORLD_PORT REALM_ID SLOT UID CHAR_ID (disposable local SQL only) | --create-test LOGIN_PORT WORLD_PORT REALM_ID COUNTRY SLOT FAMILY GROW HAIR FACE SIZE JOB SEX NAME (disposable local SQL only) | --verify-created LOGIN_PORT WORLD_PORT REALM_ID COUNTRY SLOT UID CHAR_ID NAME\n";
        return 2;
    }
    try{
        const auto port=parse_number(argv[2],1,65535);
        const auto world_port=roster_mode?parse_number(argv[3],1,65535):0;
        const auto selected=roster_mode?parse_number(argv[4],0,253):0;
        const auto slot_index=select_mode?parse_number(argv[5],0,4):0;
        CreateCharacter create;
        std::uint8_t country=2;
        if(create_mode){
            country=static_cast<std::uint8_t>(parse_number(argv[5],0,1));
            create.slot=static_cast<std::uint8_t>(parse_number(argv[6],0,4));
            create.family=static_cast<std::uint8_t>(parse_number(argv[7],0,3));
            create.grow=static_cast<std::uint8_t>(parse_number(argv[8],0,3));
            create.hair=static_cast<std::uint8_t>(parse_number(argv[9],0,255));
            create.face=static_cast<std::uint8_t>(parse_number(argv[10],0,255));
            create.size=static_cast<std::uint8_t>(parse_number(argv[11],0,255));
            create.job=static_cast<std::uint8_t>(parse_number(argv[12],0,5));
            create.sex=static_cast<std::uint8_t>(parse_number(argv[13],0,1));
            create.name=argv[14];
        }
        std::uint32_t expected_uid=0,expected_id=0;
        std::uint8_t expected_slot=0;
        std::string_view expected_name;
        if(verify_mode){
            country=static_cast<std::uint8_t>(parse_number(argv[5],0,1));
            expected_slot=static_cast<std::uint8_t>(parse_number(argv[6],0,4));
            expected_uid=parse_number(argv[7],1,2147483647);
            expected_id=parse_number(argv[8],1,2147483647);
            expected_name=argv[9];
            if(expected_name.size()<2||expected_name.size()>19)
                throw std::invalid_argument("Invalid expected character name");
        }
        if(select_mode){
            expected_uid=parse_number(argv[6],1,2147483647);
            expected_id=parse_number(argv[7],1,2147483647);
        }
        [[maybe_unused]] Platform platform;
        Connection socket(port);
        auto key=read_advertisement(socket.packet());
        std::cout<<"Login advertisement validated (protocol shape only).\n"<<std::flush;
        if(mode=="--greeting-only")return 0;
        std::string name;
        std::cerr<<"Username: ";
        if(!std::getline(std::cin,name))throw std::runtime_error("No username provided");
        Password password;read_password(password);
        LoginExchange exchange(key);
        auto request=exchange.credentials(name,password.value);
        OPENSSL_cleanse(password.value.data(),password.value.size());password.value.clear();
        socket.send_packet(exchange.request());socket.send_packet(request);
        auto reply=socket.packet();Wipe wipe_reply{reply};exchange.decrypt(reply);
        const auto result=exchange.accept_login(reply);
        OPENSSL_cleanse(reply.data(),reply.size());
        std::cout<<"Login result="<<unsigned(result.result)<<" UID="<<result.uid<<'\n';
        if(result.result!=0)return 1;
        if((verify_mode||select_mode)&&result.uid!=expected_uid)throw std::runtime_error("Authenticated UID differs from expected test account");
        // Current local server advertises exactly one list packet.
        auto list=socket.packet();exchange.decrypt(list);
        const auto realms=read_realm_list(list);
        bool available=false;
        for(const auto& realm:realms){
            if(realm.id==selected&&realm.status==0)available=true;
            std::cout<<"Realm "<<unsigned(realm.id)<<" status="<<unsigned(realm.status)
                     <<" users="<<realm.users<<" capacity="<<realm.capacity<<'\n';
        }
        if(!roster_mode){
            std::cout<<"First realm list packet received. No world session requested.\n";
            return 0;
        }
        if(!available){std::cerr<<"Requested realm unavailable in first list\n";return 1;}
        socket.send_packet(exchange.select_realm(static_cast<std::uint8_t>(selected)));
        auto selection=socket.packet();exchange.decrypt(selection);
        if(!exchange.accept_selection(selection)){std::cerr<<"Realm selection refused\n";return 1;}
        socket.send_packet(exchange.close_request());
        socket.expect_close();
        auto session=exchange.take_world();
        Connection world(world_port);
        {
            auto claim=session->take_claim();Wipe wipe_claim{claim};
            world.send_packet(claim);
        }
        auto greeting=world.packet();session->decrypt(greeting);session->accept_greeting(greeting);
        Roster roster;
        for(unsigned n=0;n<6;++n){auto packet=world.packet();session->decrypt(packet);roster.receive(packet);}
        if(!roster.complete())throw std::runtime_error("Incomplete roster");
        if(create_mode){
            // Validate the entire create request before any country write.
            (void)creation_request(roster,create,country);
            if(roster.country()!=country){
                world.send_packet(session->choose_country(roster,country));
                std::cout<<"Country request sent (no wire acknowledgement).\n";
            }
            std::cout<<"Sending one explicit create attempt; committed SQL changes may remain.\n"<<std::flush;
            world.send_packet(session->create_character(roster,create));
            auto response=world.packet();session->decrypt(response);
            const auto code=session->accept_create(response);
            if(code!=0){
                std::cerr<<"Create rejected, result="<<unsigned(code)<<"; no retry. Check database state.\n";
                world.send_packet(session->close_request());world.expect_close();return 1;
            }
            auto fresh=Roster::refresh(roster,country);
            for(unsigned n=0;n<5;++n){auto packet=world.packet();session->decrypt(packet);fresh.receive(packet);}
            verify_creation(roster,fresh,create);
            roster=std::move(fresh);
            std::cout<<"Creation response and refreshed roster verified; reconnect to confirm country and persistence.\n";
        }
        if(verify_mode){
            verify_created_roster(roster,country,expected_slot,expected_id,expected_name);
        }
        std::cout<<(create_mode?"Country (requested/cached)=":"Country=")<<unsigned(roster.country())<<" MaxGrow="<<unsigned(roster.max_grow())<<'\n';
        for(std::size_t i=0;i<roster.slots().size();++i){
            const auto& slot=roster.slots()[i];
            std::cout<<"Slot "<<i;
            if(slot.id)std::cout<<" CharID="<<slot.id<<" level="<<slot.level<<" map="<<slot.map;
            else std::cout<<" empty";
            std::cout<<'\n';
        }
        if(select_mode){
            world.send_packet(session->select_character(roster,static_cast<std::uint8_t>(slot_index),expected_id));
            EntryPreparation preparation(expected_id);
            while(!preparation.complete()){
                auto packet=world.packet();session->decrypt(packet);preparation.receive(packet);
            }
            session->finish_preparation(preparation);
            const auto& c=preparation.character();
            std::cout<<"Character preparation markers received. MaxHP="<<c.max_hp<<" MaxMP="<<c.max_mp
                     <<" MaxSP="<<c.max_sp<<" Position="<<c.x<<','<<c.y<<','<<c.z
                     <<" WorldDay="<<preparation.world_day()<<" Money="<<c.money<<" Experience="<<c.experience
                     <<" OtherPackets="<<preparation.other_packets()<<'\n';
            if(zone_mode){
                // Operator selects the test endpoint's explicit boundary.
                world.send_packet(session->request_zone(zone_xor?ZoneReceiveMode::xor_world:ZoneReceiveMode::aes));
                ZoneObservation observation(expected_id);
                while(!observation.complete()){
                    auto packet=world.packet();session->decrypt(packet);observation.receive(packet);
                }
                session->finish_zone_observation(observation);
                const auto& view=observation.self();
                std::cout<<"Initial zone snapshot observed. CharID="<<view.id
                         <<" Position="<<view.x<<','<<view.y<<','<<view.z
                         <<" AttackSpeed="<<unsigned(observation.attack_speed())
                         <<" MoveSpeed="<<unsigned(observation.move_speed())
                         <<" Weather="<<unsigned(observation.weather_type())
                         <<" Players="<<observation.scene().entities(SceneKind::player).size()
                         <<" NPCs="<<observation.scene().entities(SceneKind::npc).size()
                         <<" Mobs="<<observation.scene().entities(SceneKind::mob).size()
                         <<" Items="<<observation.scene().entities(SceneKind::item).size()
                         <<" Corpses="<<observation.scene().entities(SceneKind::corpse).size()
                         <<" Doors="<<observation.scene().doors().size()
                         <<" OtherPackets="<<observation.other_packets()<<'\n';
            }
            // No automatic cipher detection or gameplay. Selection/admission can affect SQL.
        }
        world.send_packet(session->close_request());world.expect_close();
        if(zone_mode)std::cout<<"Zone observation closed; full admission and native cipher boundary unverified. Receive profile="<<(zone_xor?"XOR":"AES")<<'\n';
        else std::cout<<"Five-slot roster received; world session closed. No map entry.\n";
        if(verify_mode)std::cout<<"Fresh login roster identity and country verified (no create request).\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
