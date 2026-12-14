#include "world_host.hpp"
#include "zone_entry_binding.hpp"
#include "eternity/game/character_commands.hpp"
#include <stdexcept>
#include <utility>

namespace ep45::world {
namespace {
struct HostOwners {
    // Reverse destruction: owner, movement, user index, deployment resources.
    std::shared_ptr<void> dependencies;
    std::shared_ptr<WorldResources> resources;
    game::WorldUsers users;
    MovementBinding movement;
    std::unique_ptr<SessionOwner> owner;
    HostOwners(std::shared_ptr<void> life,std::shared_ptr<WorldResources> r,game::WorldUserPorts p)
        :dependencies(std::move(life)),resources(std::move(r)),users(std::move(p)){}
};
}
PreparedWorldHost prepare_world_host(Root::Strand strand,WorldHostInputs p){
    if(!strand.running_in_this_thread()||!p.lifetime||!p.resources||!p.network||
       p.realm>=254||!p.max_packets||!p.max_bytes||!p.database_executor||
       !p.world_users.entered||!p.world_users.left||!p.selection_failure||
       !p.death_metadata||!p.zone_completion||!p.schedule||!p.overruns||!p.failure||
       !p.local_time||!p.mob.unix_time)
        throw std::invalid_argument("Incomplete real world host dependencies");
    auto r=p.resources;
    if(!r->assets||!r->maps||!r->targeting||!r->objects||!r->items||!r->random||
       !r->ids||!r->creation||r->maps.get()!=&r->assets->maps||
       r->items.get()!=&r->objects->items)
        throw std::logic_error("Foreign world resource owners");
    if(p.runtime.actor_rules||p.runtime.experience||p.runtime.world_users||
       p.runtime.preparation||p.admission.select_zone||p.admission.packets||
       !p.runtime.actor_options||!p.runtime.configure_admission||
       !p.movement.inventory||p.mob.random.get()!=r->random.get())
        throw std::invalid_argument("Conflicting canonical host providers");
    auto selection=r->selection(p.save.database,p.save.database_id);
    auto selector=std::make_shared<ZoneSelector>(strand,r->maps,std::move(p.selection_failure));
    auto host=std::make_shared<HostOwners>(std::move(p.lifetime),r,std::move(p.world_users));
    // Actor restoration and every zone use the same immutable definitions and
    // actual pooled item allocations. The supplied options own original
    // country/billing/blessing/disconnection values, not invented defaults.
    p.runtime.actor_rules=[r]()->const game::ActorLoadRules&{return r->assets->actor_rules;};
    p.runtime.experience=&r->assets->experience;
    auto options=std::move(p.runtime.actor_options);
    p.runtime.actor_options=[r,options=std::move(options)](const game::PlayerSnapshot& snapshot){
        auto value=options(snapshot);
        if(value.inventory_pool&&value.inventory_pool!=r->items.get())
            throw std::logic_error("Actor restoration uses a foreign item pool");
        value.inventory_pool=r->items.get();return value;
    };
    auto configure=std::move(p.runtime.configure_admission);
    p.runtime.configure_admission=[configure=std::move(configure),metadata=std::move(p.death_metadata)](
        game::VerticalWorldSession& session,game::WorldAdmissionUser& user,const game::PlayerSnapshot& snapshot){
        if(!session.world_user()||&session.world_user()->admission!=&user)
            throw std::logic_error("Admission configuration lost actual actor");
        auto& actor=session.world_user()->actor;
        if(actor.death_metadata_bound())throw std::logic_error("Duplicate death metadata owner");
        actor.initialize_death_metadata(metadata(session));
        configure_initial_admission(session,user,snapshot);
        configure(session,user,snapshot);
    };
    p.admission.select_zone=[selector](game::VerticalWorldSession& session){return selector->select(session);};
    // Enforce resource identity on every resolved pickup/drop request.
    auto inventory=std::move(p.movement.inventory);
    p.movement.inventory=[r,inventory=std::move(inventory)](MoveSession& session,game::RuntimeZone& zone){
        auto value=inventory(session,zone);
        if(value.assets.get()!=r->assets.get()||value.pool.get()!=r->items.get())
            throw std::logic_error("Inventory resolver uses foreign world resources");
        return value;
    };
    auto preparation=make_save_preparation(std::move(p.save));
    // Character commands and SQL roster load use the same DB identity, same
    // creation definitions and UID generator. Load world base via its original
    // procedure; this may initialize a missing base in isolated SQL.
    eternity::storage::SqlServer db(selection.database);
    const auto world_base=game::load_world_base(db);
    auto commands=std::make_shared<game::CharacterCommands>(selection.database,
        game::CharacterCommandOptions{selection.database_id,world_base,"PS_GameData"},r->creation,r->ids);
    eternity::net::LoadCharacters roster=[sql=selection.database,id=selection.database_id,world_base]
        (const eternity::session::LoginSession& account){
        eternity::storage::SqlServer connection(sql);
        return game::Characters(connection,id,world_base).load(account.user_id);
    };
    eternity::net::DispatchCharacter dispatch=[commands](const eternity::session::LoginSession& account,
        game::CharacterRoster& roster,const eternity::net::Packet& packet){
        return commands->execute(account.user_id,account.username,roster,packet);
    };
    auto unix_time=p.mob.unix_time;
    auto mob=make_mob_runtime(r->targeting,p.mob_id_seed,p.mob_skill_id_seed,std::move(p.mob));
    auto zones=make_zone_inputs(*mob.pool,ZoneInputs{r->assets,r->objects,mob.dependencies,mob.init,
        std::move(p.objects),std::move(unix_time),std::move(p.local_time)});
    host->movement.install(p.runtime,p.zone_completion);
    host->owner=std::make_unique<SessionOwner>(strand,p.database_executor,host->users,
        p.max_packets,p.max_bytes,std::move(p.runtime),std::move(p.admission),p.network,p.realm,
        SessionOwner::PreparationProvider{},std::move(preparation));
    std::shared_ptr<SessionOwner> owner(host,host->owner.get());
    owner->install_transfer_directory();
    owner->install_retained_quest_zone_services(std::move(p.zone_disconnect),std::move(p.zone_completion));
    host->movement.bind(strand,owner,host->users,std::move(p.movement));
    auto schedule=p.schedule(owner,host->users,*mob.pool,mob.init,r);
    RootInputs inputs{r->maps,std::move(zones),std::move(mob.pool),std::move(p.transport),
        std::move(p.world),std::move(p.overruns),{},std::move(selector),std::move(p.failure)};
    auto root=compose_scheduled_root(strand,owner,std::move(inputs),std::move(schedule));
    return {std::move(owner),std::move(root),std::move(r),std::move(p.network),
            std::move(selection),std::move(roster),std::move(dispatch)};
}
void start_prepared_host(asio::io_context& socket_io,Root::Strand strand,
    PreparedWorldHost& host,const std::shared_ptr<eternity::auth::RealmDirectory>& realms,
    eternity::net::WorldServerOptions options,std::shared_ptr<eternity::net::WorldServer>& transport){
    if(!host.resources||!host.root||!host.owner||!host.network)
        throw std::invalid_argument("Missing prepared host");
    start_live_endpoint(socket_io,std::move(strand),host.root,host.owner,host.network,realms,
        std::move(options),host.roster,host.commands,host.selection,transport);
}
void start_prepared_endpoints(asio::io_context& io,Root::Strand strand,
    PreparedWorldHost& host,const std::shared_ptr<eternity::auth::RealmDirectory>& realms,
    eternity::net::LoginServerOptions login_options,eternity::net::Authenticate authenticate,
    eternity::net::WorldServerOptions world_options,std::shared_ptr<eternity::net::LoginServer>& login,
    std::shared_ptr<eternity::net::WorldServer>& world){
    if(!strand.running_in_this_thread()||!host.owner||!host.root||!host.network||
       !host.resources||!realms||!authenticate||login||world||
       login_options.address!="127.0.0.1"||world_options.address!="127.0.0.1"||
       world_options.realm>=254||!host.owner->registry().matches_network_binding(host.network,world_options.realm)||
       host.owner->registry().admission_closed()||!host.root->world_accepts_initialization()||
       host.root->world_send_running())
        throw std::invalid_argument("Incomplete or non-isolated host endpoints");
    auto configured=realms->snapshot();
    if(configured.size()!=1||configured.front().id!=world_options.realm||configured.front().status!=2)
        throw std::invalid_argument("Host endpoints require one offline realm");
    login_options.realms=configured;
    // Login constructor binds but does not accept. Keep its actual object
    // available for cleanup even if world listener binding or root start fails.
    login=std::make_shared<eternity::net::LoginServer>(io,std::move(login_options),
        std::move(authenticate),host.network,realms);
    start_prepared_host(io,strand,host,realms,std::move(world_options),world);
    login->start();
    // Neither listener submission nor a bound port proves readiness.
    // No realm publication, no fallback roster, no automatic retry.
}
std::unique_ptr<LiveWorldShutdown> take_host_shutdown(Root::Strand strand,PreparedWorldHost& host,
    std::shared_ptr<eternity::net::LoginServer>& login,
    std::shared_ptr<eternity::net::WorldServer>& world,
    const std::shared_ptr<eternity::auth::RealmDirectory>& realms,LiveShutdownInputs inputs){
    auto drain=std::make_unique<LiveWorldShutdown>(std::move(strand),host.root,host.owner,login,
        world,realms,std::move(inputs));
    // Retain the coordinator before begin() can attempt a throwing fence.
    host.root.reset();host.owner.reset();host.roster={};host.commands={};
    host.resources.reset();host.network.reset();host.selection={};
    login.reset();world.reset();
    return drain;
}
}
