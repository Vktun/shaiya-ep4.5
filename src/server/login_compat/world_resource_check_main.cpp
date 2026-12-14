#include "world_resources.hpp"
#include <charconv>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
std::uint32_t number(std::string_view text,std::uint32_t maximum){
    std::uint32_t n=0;auto [end,error]=std::from_chars(text.data(),text.data()+text.size(),n);
    if(error!=std::errc{}||end!=text.data()+text.size()||n>maximum)
        throw std::invalid_argument("Invalid explicit numeric resource input");
    return n;
}
}
int main(int argc,char** argv){
    ep45::world::WorldResourceOptions p;
    try{
        if(argc!=9||std::string_view(argv[1])!="--authorized-reference")
            throw std::invalid_argument("Invalid arguments");
        p.map_ini=argv[2];p.mob_max_id=number(argv[3],65535);
        p.mob_skill_max_id=number(argv[4],65535);p.item_server_id=number(argv[5],255);
        p.item_start_id=number(argv[6],UINT32_MAX);p.item_object_serial=number(argv[7],UINT32_MAX);
        p.random_seed=number(argv[8],UINT32_MAX);
        if(!p.mob_max_id||!p.mob_skill_max_id||!p.item_server_id)throw std::invalid_argument("Missing original allocation values");
    }catch(const std::invalid_argument&){
        std::cerr<<"Usage: ep45-world-resource-check --authorized-reference Map.ini mob-max-id mob-skill-max-id item-server-id item-start-id item-object-serial random-seed\n";
        return 2;
    }
    try{
        auto r=ep45::world::WorldResources::load(eternity::storage::SqlServerConfig::from_environment(),
            p,ep45::world::make_world_item_clock(),std::cout);
        std::cout<<"World resources loaded: maps="<<r->maps->size()
            <<" mob_slots="<<r->targeting->mob_slots()<<" mob_skill_slots="<<r->targeting->skill_slots()
            <<" sequence_groups="<<r->loot->catalog().sequences.size()
            <<". No live world, listener or client readiness verified.\n";
        return 0;
    }catch(...){
        std::cerr<<"World resource bootstrap failed; verify isolated SQL and original resource inputs.\n";
        return 1;
    }
}
