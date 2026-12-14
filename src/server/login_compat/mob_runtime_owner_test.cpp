#include "mob_runtime_owner.hpp"
#include <iostream>
#include <stdexcept>

namespace {
using namespace ep45::world;
void require(bool b, const char* text) { if (!b) throw std::runtime_error(text); }

class FixtureSkills final : public game::MobAppliedSkillsRuntimeServices,
                            public game::MobAppliedSkillsCatalogPorts {
public:
    unsigned binds = 0;
    game::MobAppliedSkillsCatalogPorts& ports(game::MobRuntime&) override { ++binds; return *this; }
    std::uint32_t tick() noexcept override { return 77; }
    void log(const game::MobAppliedSkill&, std::string_view, std::uint8_t) noexcept override { std::terminate(); }
    void rebuild_attack(game::MobRuntime&) noexcept override { std::terminate(); }
    void send_speed(game::MobRuntime&) noexcept override { std::terminate(); }
    bool damage_periodic(game::MobRuntime&,std::uint32_t,std::uint32_t,game::MobAppliedSkillDamage&) noexcept override { std::terminate(); }
    bool damage_hp(game::MobRuntime&,std::uint32_t,std::uint32_t,std::uint32_t) noexcept override { std::terminate(); }
    void death(game::MobRuntime&,std::uint32_t,std::uint32_t) noexcept override { std::terminate(); }
    void send_result(game::MobRuntime&,const game::MobAppliedSkillDamagePacket&,float,std::uint8_t) noexcept override { std::terminate(); }
};
}

int main() {
    try {
        using namespace ep45::world;
        auto fixture = std::make_shared<FixtureSkills>();
        eternity::storage::ResultSet empty;
        auto catalog = std::make_shared<game::MobTargetingBindingCatalog>(
            game::MobTargetingBindingCatalog::load(0, 0, empty, empty));
        unsigned released = 0, stack = 0, lua = 0;
        int lua_token = 0;
        MobRuntimePorts ports;
        ports.lifetime = fixture;
        ports.random = std::make_shared<game::MicrosoftRandom>(17);
        ports.skills = fixture;
        ports.unix_time = [] { return 123456U; };
        ports.tick = [] { return 77U; };
        ports.compiled_ai = [](game::MobRuntime&, std::uint8_t) -> bool {
            throw std::logic_error("Unexpected compiled AI in allocation fixture");
        };
        ports.lua_ai = [](game::MobRuntime&) { throw std::logic_error("Unexpected Lua init"); };
        ports.release_compiled_ai = [&](game::MobRuntime&) { ++released; };
        ports.release_stack_ai = [&](game::MobRuntime&) { ++stack; };
        ports.close_lua = [&](void* token) { require(token == &lua_token, "Wrong Lua owner"); ++lua; };
        auto invalid = ports; invalid.skills.reset();
        bool rejected = false;
        try { (void)make_mob_runtime(catalog, 100, 0, invalid); }
        catch (const std::invalid_argument&) { rejected = true; }
        require(rejected, "Missing real skill provider");
        {
            auto resources = make_mob_runtime(catalog, 100, 0, ports);
            require(resources.pool->has_applied_skills_runtime(), "Unbound runtime");
            auto* mob = resources.pool->allocate();
            require(mob && mob->id == 101 && mob->has_applied_skills() && mob->damage, "Fresh mob");
            require(fixture->binds == 1 && resources.init->tick() == 77, "Shared skill/clock owner");
            mob->damage->add(1, 42, 5, 7, 0);
            game::MobDamageRecord record{};
            require(mob->damage->maximum_damage(record) && record.id == 42, "Actual damage ledger");
            mob->state_stack.emplace();
            mob->lua_state = &lua_token;
            mob->lua_ai = 1;
            resources.pool->release(*mob);
            require(released == 1 && stack == 1 && lua == 1, "Real cleanup callbacks");
            require(!mob->state_stack && !mob->lua_state && mob->lua_ai == 0, "AI state retired");
            auto* reused = resources.pool->allocate();
            require(reused == mob && reused->id == 102 && fixture->binds == 1, "Pool reuse");
            reused->damage->reset();
            resources.pool->release(*reused);
            require(resources.pool->available() == 1, "Returned to pool");
        }
        require(released == 3 && stack == 1 && lua == 1, "Destructor cleanup");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n'; return 1;
    }
}
