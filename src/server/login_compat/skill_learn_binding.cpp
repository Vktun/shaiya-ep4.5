#include "skill_learn_binding.hpp"
#include <functional>
#include <stdexcept>

namespace ep45::world {
namespace game=eternity::game;
namespace net=eternity::net;
namespace {
class LearnPorts final:public game::UserSkillLearnWorld {
public:
    LearnPorts(game::UserSkillLearnWorld& real,std::function<void()> live,
               std::function<void(const net::Packet&)> deliver)
        :real_(real),live_(std::move(live)),deliver_(std::move(deliver)) {}
    std::uint32_t tick_ms() override {live_();auto tick=real_.tick_ms();live_();return tick;}
    void apply_passive(game::UserSkillRuntime& skills,const game::UserSkillDefinition& def) override {
        live_();real_.apply_passive(skills,def);live_();
    }
    void send_database(const net::Packet& packet) override {live_();deliver_(packet);live_();}
    void populate_log(game::Actor& actor,std::span<std::uint8_t> bytes) override {
        live_();real_.populate_log(actor,bytes);live_();
    }
    void send_log(const net::Packet& packet) override {live_();real_.send_log(packet);live_();}
private:
    game::UserSkillLearnWorld& real_;
    std::function<void()> live_;
    std::function<void(const net::Packet&)> deliver_;
};
}
void learn_retained_skill(Root::Strand strand,const std::shared_ptr<SessionOwner>& owner,
    const std::shared_ptr<game::VerticalWorldSession>& session,game::UserSkillRuntime& skills,
    game::PlayerCore& core,std::int32_t id,std::int32_t level,game::UserSkillLearnWorld& real) {
    if(!strand.running_in_this_thread()||!owner||!session)
        throw std::invalid_argument("Skill learning requires live world strand");
    auto& actor=skills.actor();
    auto* zone=session->admission().zone;
    auto binding=owner->runtime().save_binding(*session);
    auto live=[&] {
        if(!zone||!zone->users||session->closing()||session->dispatch_failed()||
           !session->character()||!session->world_user()||&session->world_user()->actor!=&actor||
           session->character()->pipeline().result().actor.get()!=&actor||
           session->admission().location!=4||session->admission().zone!=zone||
           zone->users->find_actor(actor.id())!=&actor||
           actor.account_id()!=session->account_id()||core.user_id!=actor.account_id()||
           core.character.id!=actor.id()||owner->registry().retain_actor(actor)!=session||
           !binding||!binding->owns_session(*session))
            throw std::logic_error("Foreign or expired skill learning owner");
    };
    live();
    std::lock_guard lock(binding->save_mutex());
    // The live runtime, mutable core and DB-agent cache must already agree.
    // In particular, the original replica may report applied despite allocation
    // failure; compare the actual rows, not just the acknowledgement.
    auto consistent=[&] {
        live();
        const auto& replica=session->character()->replica();
        const auto rows=replica.skills().learned();
        const auto count=skills.learned_count();
        if(count<0||count>255||rows.size()!=static_cast<std::size_t>(count)||
           replica.core().skill_points!=core.skill_points)
            throw std::logic_error("Skill points or learned count differs from replica");
        for(std::int32_t i=0;i<count;++i) {
            auto skill=skills.slot(static_cast<std::uint32_t>(i));
            if(!skill||skill->number!=static_cast<std::uint32_t>(i)||
               rows[i].number!=i||rows[i].id!=skill->skill_id||rows[i].level!=skill->level)
                throw std::logic_error("Learned skill differs from retained replica");
        }
    };
    consistent();
    auto deliver=[&](const net::Packet& packet) {
        if(packet.size()!=11||packet[0]!=1||packet[1]!=8)
            throw std::logic_error("Unexpected skill learning DB packet");
        std::uint32_t account=0;
        for(unsigned i=0;i<4;++i) account|=std::uint32_t(packet[2+i])<<(8*i);
        const auto points=static_cast<std::uint16_t>(packet[6]|(std::uint16_t(packet[7])<<8));
        if(account!=actor.account_id()||points!=core.skill_points)
            throw std::logic_error("Skill learning DB identity or points mismatch");
        if(binding->apply(packet)!=game::InventoryReplicaResult::applied)
            throw std::logic_error("Skill learning replica rejected");
        // Runs before the original success packet and log are sent.
        consistent();
    };
    LearnPorts ports(real,live,deliver);
    skills.learn(core,id,level,ports);
    consistent();
}
}
