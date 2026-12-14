// Authorized, isolated loopback test. The roster and SQL identity are fixtures.
#include "account_store.hpp"
#include "identity_gate.hpp"
#include "login_limiter.hpp"
#include "eternity/net/login_server.hpp"
#include "eternity/net/world_server.hpp"
#include "eternity/session/registry.hpp"
#include "login_peer.hpp"
#include "login_socket.hpp"
#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace {
namespace game = eternity::game;
namespace auth = eternity::auth;
namespace net = eternity::net;
namespace session = eternity::session;
using namespace std::chrono_literals;

void ensure(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct PrivateDirectory {
    std::filesystem::path path;
    PrivateDirectory() {
        char pattern[]="/tmp/ep45-handoff-XXXXXX";
        const char* created=::mkdtemp(pattern);
        if (!created) throw std::runtime_error("Cannot create test directory");
        path=created;
    }
    ~PrivateDirectory() {
        std::error_code error;
        std::filesystem::remove_all(path,error);
    }
};

struct LoginClient {
    PeerSocket socket;
    LoginPeer crypto;
    explicit LoginClient(std::uint16_t port) : socket(port), crypto(socket.packet()) {
        socket.write(net::frame(crypto.exchange));
    }
    net::Packet receive() {
        auto packet=socket.packet();
        crypto.receive->crypt(packet);
        return packet;
    }
    void send(net::Packet packet) {
        crypto.send->crypt(packet);
        socket.write(net::frame(packet));
    }
};

net::Packet claim_packet(const net::Packet& reply) {
    ensure(reply.size()==24 && reply[0]==2 && reply[1]==0xa1 && reply[2]==0,
           "Login response invalid");
    net::Packet packet{1,0xa3};
    packet.insert(packet.end(),reply.begin()+3,reply.begin()+7);
    packet.insert(packet.end(),reply.begin()+8,reply.end());
    return packet;
}

net::SessionSecrets world_secrets(const LoginPeer& peer) {
    net::SessionSecrets result{};
    const auto key=session::game_key(peer.secrets);
    std::copy_n(key.begin(),16,result.key.begin());
    std::copy_n(key.begin()+16,16,result.iv.begin());
    return result;
}

net::Packet decrypted(PeerSocket& socket,net::LegacyCipher& cipher) {
    auto packet=socket.packet();
    cipher.crypt(packet);
    return packet;
}

void run() {
    PrivateDirectory directory;
    ep45::auth::AccountStore store(directory.path/"auth.sqlite");
    store.initialize();
    store.create("HandoffTest","Fixture123",42);
    ep45::auth::IdentityGate gate(store,[](std::int32_t uid,std::string_view name) {
        return uid==42 && name=="HandoffTest";
    });
    ep45::auth::LoginLimiter limiter;
    auto registry=std::make_shared<session::Registry>();
    asio::io_context io;
    std::atomic<unsigned> loads{0};
    game::CharacterRoster roster;
    roster.country=1;
    game::CharacterSummary hero;
    hero.id=73;hero.slot=2;hero.level=1;hero.name="FixtureHero";
    roster.slots[2]=hero;
    // Capture the real upstream roster encoder output, not a second synthetic
    // protocol implementation. This is a transport assertion, not a SQL oracle.
    const auto expected_roster=game::character_list(roster);
    net::WorldServerOptions world_options;
    world_options.address="127.0.0.1";world_options.port=0;world_options.realm=0;
    net::WorldServer world(io,world_options,registry,
        [&](const session::LoginSession& owner) {
            ensure(owner.user_id==42 && owner.username=="HandoffTest" &&
                   owner.world_reservation && owner.realm==0,
                   "World loader did not retain authenticated identity");
            ++loads;
            return roster;
        });
    net::LoginServerOptions login_options;
    login_options.address="127.0.0.1";login_options.port=0;
    login_options.realms={{0,0,0,16,"EP4.5 Test"}};
    net::LoginServer login(io,login_options,
        [&](const auth::Credentials& input,std::uint64_t id,const std::string& ip) {
            if (!limiter.admit(input.username,ip)) return auth::LoginResult{-3,0};
            const auto result=gate.authenticate(input.username,input.password,id);
            return auth::LoginResult{result.status,result.user_uid};
        },registry);
    std::exception_ptr failure;
    world.start();login.start();
    std::jthread worker([&]{
        try { io.run(); } catch (...) { failure=std::current_exception(); }
    });
    struct Join {
        asio::io_context& io;
        std::jthread& worker;
        ~Join(){if(worker.joinable()){io.stop();worker.join();}}
    } join{io,worker};
    LoginClient client(login.port());
    client.socket.write(net::frame(client.crypto.credentials("HandoffTest","Fixture123")));
    const auto accepted=client.receive();
    const auto claim=claim_packet(accepted);
    ensure(accepted[3]==42 && accepted[4]==0 && accepted[5]==0 && accepted[6]==0,
           "Login returned wrong UID");
    const auto listing=client.receive();
    ensure(listing.size()==41 && listing[0]==1 && listing[1]==0xa2 &&
           listing[2]==1 && listing[3]==0 && listing[4]==0,
           "Fixture realm not advertised online");
    client.send({2,0xa2,0,0xff,0xff,0xff,0xff});
    ensure(client.receive()==net::Packet({2,0xa2,0,127,0,0,1}),
           "Realm selection rejected or wrong endpoint");
    client.send({2,0});
    client.socket.closed();
    {
        const auto owner=registry->find(42);
        ensure(owner && owner->location==session::LoginSession::Location::handoff,
               "Login close lost pending handoff");
    }
    // Incorrect token must not reach the roster loader or consume the handoff.
    {
        PeerSocket invalid(world.port());
        auto bad=claim;bad.back()^=0x80;
        invalid.write(net::frame(bad));invalid.closed();
        const auto owner=registry->find(42);
        ensure(owner && owner->location==session::LoginSession::Location::handoff &&
               loads.load()==0,"Invalid token consumed legitimate handoff");
    }
    PeerSocket game_client(world.port());
    net::LegacyCipher incoming(world_secrets(client.crypto));
    const auto framed=net::frame(claim);
    // Fragment the transport header to exercise actual framing.
    game_client.write(std::span(framed).first(1));
    game_client.write(std::span(framed).subspan(1));
    const auto greeting=decrypted(game_client,incoming);
    ensure(greeting.size()==20 && greeting[0]==1 && greeting[1]==0xa3 &&
           greeting[2]==0 && greeting[3]==2,"World greeting failed");
    for (const auto& packet:expected_roster)
        ensure(decrypted(game_client,incoming)==packet,"Roster delivery differed from encoder");
    ensure(loads.load()==1,"Roster loader invoked more than once");
    // The original allows a bounded number of duplicate claims on a socket.
    // Do not treat the first rejected replay as a connection-close contract.
    {
        PeerSocket replay(world.port());
        net::Packet batch;
        for (unsigned i=0;i<11;++i) batch.insert(batch.end(),framed.begin(),framed.end());
        replay.write(batch);replay.closed();
        const auto owner=registry->find(42);
        ensure(owner && owner->location==session::LoginSession::Location::world &&
               loads.load()==1,"Replay reached roster or displaced actual owner");
    }
    // Drain both transports; hold the real owner until the socket close and
    // its roster application's cleanup have completed.
    auto login_done=std::make_shared<std::promise<void>>();
    auto world_done=std::make_shared<std::promise<bool>>();
    auto lf=login_done->get_future();auto wf=world_done->get_future();
    login.stop([login_done]{login_done->set_value();});
    world.stop([world_done](bool ok){world_done->set_value(ok);});
    ensure(lf.wait_for(5s)==std::future_status::ready &&
           wf.wait_for(5s)==std::future_status::ready && wf.get(),"Transport drain failed");
    game_client.closed();
    worker.join();
    if(failure) std::rethrow_exception(failure);
    ensure(registry->size()==0 && !registry->world_reserved(42,0) &&
           registry->failed_world_reservations().empty() &&
           login.outstanding_authentication()==0 && world.application_failures()==0,
           "Handoff or application retained after shutdown");
}
}

int main() {
    try {
        run();
        std::cout<<"Loopback login-to-roster handoff, invalid token, replay and drain passed (fixture data only).\n";
        return 0;
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
