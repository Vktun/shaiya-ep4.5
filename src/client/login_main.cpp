#include "protocol.hpp"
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
    if((mode!="--greeting-only"&&mode!="--login")||argc!=3){
        std::cerr<<"Usage: ep45-client-login --greeting-only|--login PORT (127.0.0.1 only)\n";
        return 2;
    }
    const std::string_view text=argv[2];
    unsigned port=0;
    auto parsed=std::from_chars(text.data(),text.data()+text.size(),port);
    if(parsed.ec!=std::errc{}||parsed.ptr!=text.data()+text.size()||port<1||port>65535)return 2;
    try{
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
        auto reply=socket.packet();exchange.decrypt(reply);
        const auto result=read_login_reply(reply);
        OPENSSL_cleanse(reply.data(),reply.size());
        std::cout<<"Login result="<<unsigned(result.result)<<" UID="<<result.uid<<'\n';
        if(result.result!=0)return 1;
        // One packet is enough for the current single-realm local server.
        // No world selection, session transfer or gameplay is implemented.
        auto list=socket.packet();exchange.decrypt(list);
        for(const auto& realm:read_realm_list(list))
            std::cout<<"Realm "<<unsigned(realm.id)<<" status="<<unsigned(realm.status)
                     <<" users="<<realm.users<<" capacity="<<realm.capacity<<'\n';
        std::cout<<"First realm list packet received. No world session requested.\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 2;}
}
