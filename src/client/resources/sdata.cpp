#include "sdata.hpp"
#include <algorithm>
#include <bit>
#include <stdexcept>
#include <string_view>
namespace ep45::client::resources {
namespace {
constexpr std::string_view signature="0001CBCEBC5B2784D3FC9A2A9DB84D1C3FEB6E99";
void need(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
struct Reader {
    std::span<const std::uint8_t> rest;
    std::span<const std::uint8_t> take(std::size_t n){need(n<=rest.size(),"Truncated Monster.SData");auto p=rest.first(n);rest=rest.subspan(n);return p;}
    std::uint32_t num(unsigned n){auto p=take(n);std::uint32_t value=0;for(unsigned i=0;i<n;++i)value|=std::uint32_t(p[i])<<(8*i);return value;}
    std::string name(){
        auto n=num(4);need(n<=256,"Monster name too long");
        auto p=take(n);if(!p.empty()&&p.back()==0)p=p.first(p.size()-1);
        need(std::find(p.begin(),p.end(),0)==p.end(),"Embedded NUL in monster name");
        return std::string(p.begin(),p.end());
    }
};
}
bool has_seed_header(std::span<const std::uint8_t> p) noexcept{
    return p.size()>=signature.size()&&std::equal(signature.begin(),signature.end(),p.begin());
}
std::vector<MonsterRecord> read_plain_monsters(std::span<const std::uint8_t> data){
    need(!has_seed_header(data),"SEED-encrypted SData: decrypt with an authorized tool first");
    Reader r{data};const auto count=r.num(4);
    // Each record has a 4-byte name length plus 31 fixed bytes.
    need(count<=200000&&count<=r.rest.size()/35,"Invalid monster record count");
    std::vector<MonsterRecord> out;out.reserve(count);
    for(std::uint32_t i=0;i<count;++i){
        MonsterRecord m;m.name=r.name();
        m.model=std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(r.num(2)));
        m.level=std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(r.num(2)));
        m.ai=static_cast<std::uint8_t>(r.num(1));m.hp=std::bit_cast<std::int32_t>(r.num(4));
        r.take(1);m.size=static_cast<std::uint8_t>(r.num(1));m.element=static_cast<std::uint8_t>(r.num(1));
        r.take(4+1+4+1+7+2);
        out.push_back(std::move(m));
    }
    need(r.rest.empty(),"Monster.SData record layout mismatch");return out;
}
}
