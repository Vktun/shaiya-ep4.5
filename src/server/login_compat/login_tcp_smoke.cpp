// Authorized reference integration test, not a production endpoint.
#include "account_store.hpp"
#include "identity_gate.hpp"
#include "login_limiter.hpp"
#include "eternity/net/login_server.hpp"
#include "eternity/session/registry.hpp"
#include "login_peer.hpp"
#include "login_socket.hpp"
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
namespace net = eternity::net;
namespace auth = eternity::auth;
using namespace std::chrono_literals;
void require(bool result, const char* reason) {
    if (!result) throw std::runtime_error(reason);
}
struct TempDirectory {
    std::filesystem::path path;
    TempDirectory() {
        char pattern[]="/tmp/ep45-login-XXXXXX";
        const auto* created=::mkdtemp(pattern);
        if (!created) throw std::runtime_error("Cannot create temporary fixture");
        path=created;
    }
    ~TempDirectory() { std::error_code ec; std::filesystem::remove_all(path,ec); }
};
struct Peer {
    PeerSocket socket;
    LoginPeer protocol;
    explicit Peer(std::uint16_t port) : socket(port), protocol(socket.packet()) {
        socket.write(net::frame(protocol.exchange));
    }
    net::Packet login(const std::string& username,const std::string& password) {
        socket.write(net::frame(protocol.credentials(username,password)));
        return receive();
    }
    net::Packet receive() {
        auto packet=socket.packet();
        protocol.receive->crypt(packet);
        return packet;
    }
};
void check_result(const net::Packet& packet,bool accepted) {
    require(packet.size()==24 && packet[0]==2 && packet[1]==0xa1 &&
            packet[2]==(accepted?0:1),"Unexpected authentication response");
    const auto uid=std::uint32_t(packet[3]) | (std::uint32_t(packet[4])<<8) |
        (std::uint32_t(packet[5])<<16) | (std::uint32_t(packet[6])<<24);
    require(uid==(accepted?42U:0U),"Unexpected account identity in response");
}
}
int main() {
    try {
        TempDirectory tmp;
        ep45::auth::AccountStore store(tmp.path/"accounts.sqlite");
        store.initialize();
        store.create("TestUser","Fixture123",42);
        store.create("Foreign","Fixture123",43);
        store.create("Disabled","Fixture123",44);
        store.set_enabled("Disabled",false);
        std::atomic<unsigned> identity_checks{0};
        // Fixture only: intentionally no SQL, no world or public listener.
        ep45::auth::IdentityGate gate(store,[&](std::int32_t uid,std::string_view name) {
            ++identity_checks;
            return uid==42 && name=="TestUser";
        });
        ep45::auth::LoginLimiter limiter;
        asio::io_context io;
        auto registry=std::make_shared<eternity::session::Registry>();
        net::LoginServerOptions options;
        options.address="127.0.0.1"; options.port=0;
        options.maximum_connections=4; options.database_workers=2;
        options.realms={{0,2,0,16,"EP4.5 Test"}};
        net::LoginServer server(io,options,
            [&](const auth::Credentials& input,std::uint64_t id,const std::string& ip) {
                if (!limiter.admit(input.username,ip)) return auth::LoginResult{-3,0};
                const auto result=gate.authenticate(input.username,input.password,id);
                return auth::LoginResult{result.status,result.user_uid};
            },registry);
        std::exception_ptr io_failure;
        server.start();
        std::jthread runner([&]{
            try { io.run(); } catch (...) { io_failure=std::current_exception(); }
        });
        struct Join {
            asio::io_context& io; std::jthread& thread;
            ~Join() { if(thread.joinable()) {io.stop();thread.join();} }
        } join{io,runner};
        Peer peer(server.port());
        check_result(peer.login("TestUser","Wrong123"),false);
        check_result(peer.login("Missing","Fixture123"),false);
        check_result(peer.login("Disabled","Fixture123"),false);
        check_result(peer.login("Foreign","Fixture123"),false);
        require(identity_checks.load()==1,"Identity gate did not reject before SQL fixture");
        check_result(peer.login("TestUser","Fixture123"),true);
        require(identity_checks.load()==2,"Successful login bypassed identity gate");
        const auto realms=peer.receive();
        require(realms.size()==41 && realms[0]==1 && realms[1]==0xa2 &&
                realms[2]==1 && realms[3]==0 && realms[4]==2,"Realm was not offline");
        net::Packet select{2,0xa2,0,0xff,0xff,0xff,0xff};
        peer.protocol.send->crypt(select);
        peer.socket.write(net::frame(select));
        const auto refusal=peer.receive();
        require(refusal.size()==7 && refusal[0]==2 && refusal[1]==0xa2 &&
                refusal[2]==0xfe,"Offline realm accepted transfer");
        auto stopped=std::make_shared<std::promise<void>>();
        auto completion=stopped->get_future();
        server.stop([stopped]{stopped->set_value();});
        require(completion.wait_for(5s)==std::future_status::ready,"Login drain timed out");
        peer.socket.closed();
        runner.join();
        if(io_failure) std::rethrow_exception(io_failure);
        require(server.outstanding_authentication()==0,"Authentication work remained");
        std::cout<<"Actual loopback login TCP, SQLite credentials, identity fixture and drain passed. No SQL or gameplay.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr<<error.what()<<'\n';
        return 1;
    }
}
