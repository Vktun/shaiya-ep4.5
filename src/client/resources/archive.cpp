#include "archive.hpp"
#include <algorithm>
#include <array>
#include <limits>
#include <set>
#include <span>
#include <stdexcept>

namespace ep45::client::resources {
namespace {
constexpr std::uint32_t max_files=500000,max_dirs=100000;
constexpr std::uint64_t max_index=128ULL*1024*1024;
constexpr std::size_t max_path=1024;
void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
std::uint64_t length(std::ifstream& file){
    require(bool(file),"Cannot open resource archive");
    file.seekg(0,std::ios::end);
    const auto pos=file.tellg();
    require(pos>=0,"Cannot determine archive length");
    file.seekg(0);
    require(bool(file),"Cannot seek archive");
    return static_cast<std::uint64_t>(pos);
}
std::string component(std::string_view name){
    require(!name.empty()&&name.size()<=255&&name!="."&&name!="..","Invalid resource name");
    for(unsigned char c:name)require(c>=32&&c!=127&&c!='/'&&c!='\\'&&c!=':',"Unsafe resource name");
    return std::string(name);
}
std::string key(std::string_view path){
    require(!path.empty()&&path.size()<=max_path,"Invalid archive path length");
    std::string result;
    for(std::size_t start=0;;){
        const auto end=path.find_first_of("/\\",start);
        auto part=component(path.substr(start,end==std::string_view::npos?end:end-start));
        if(!result.empty())result+='/';
        for(unsigned char c:part)result+=static_cast<char>(c>='A'&&c<='Z'?c+32:c);
        if(end==std::string_view::npos)break;
        start=end+1;
    }
    return result;
}
struct Reader {
    std::ifstream& in;
    std::uint64_t remaining;
    void bytes(std::span<std::uint8_t> out){
        require(out.size()<=remaining,"Truncated SAH index");
        if(!out.empty())require(bool(in.read(reinterpret_cast<char*>(out.data()),static_cast<std::streamsize>(out.size()))),"Truncated SAH read");
        remaining-=out.size();
    }
    std::uint64_t integer(unsigned n){
        std::array<std::uint8_t,8> v{};bytes(std::span(v).first(n));
        std::uint64_t result=0;
        for(unsigned i=0;i<n;++i)result|=std::uint64_t(v[i])<<(i*8);
        return result;
    }
    std::uint32_t dword(){return static_cast<std::uint32_t>(integer(4));}
    std::string name(){
        const auto size=dword();
        require(size<=256,"Unsupported SAH name length");
        std::array<std::uint8_t,256> raw{};bytes(std::span(raw).first(size));
        // Parsec's writer includes the terminator in the byte count. An
        // un-terminated length-prefixed name is also accepted; embedded NUL isn't.
        std::size_t used=size;
        if(used&&raw[used-1]==0)--used;
        require(std::find(raw.begin(),raw.begin()+used,0)==raw.begin()+used,"Embedded NUL in SAH name");
        return std::string(raw.begin(),raw.begin()+used);
    }
};
struct Index {
    Reader& r;
    std::uint64_t saf_size;
    std::uint32_t total,dirs=0;
    std::map<std::string,Asset>& assets;
    std::set<std::string> directories;
    void folder(const std::string& parent,unsigned depth){
        require(depth<=32&&++dirs<=max_dirs,"SAH directory limit exceeded");
        const auto name=r.name();
        std::string prefix;
        if(depth==0){if(!name.empty())(void)component(name);}
        else{
            prefix=parent.empty()?component(name):parent+'/'+component(name);
            auto normalized=key(prefix);
            require(!assets.contains(normalized)&&directories.insert(normalized).second,"Conflicting archive directory");
        }
        const auto count=r.dword();
        require(count<=total-assets.size(),"SAH file count mismatch");
        for(std::uint32_t i=0;i<count;++i){
            const auto name=component(r.name());
            const auto offset=r.integer(8);
            const auto size=r.dword(),version=r.dword();
            require(offset<=saf_size&&size<=0x7fffffffU&&std::uint64_t(size)<=saf_size-offset,
                    "SAF range outside data file");
            const auto path=prefix.empty()?name:prefix+'/'+name;
            auto normalized=key(path);
            require(!directories.contains(normalized)&&assets.emplace(std::move(normalized),Asset{path,offset,size,version}).second,
                    "Duplicate or conflicting archive path");
        }
        const auto subdirs=r.dword();
        require(subdirs<=max_dirs-dirs,"SAH directory count exceeds limit");
        for(std::uint32_t i=0;i<subdirs;++i)folder(prefix,depth+1);
    }
};
}
Archive::Archive(const std::filesystem::path& sah,const std::filesystem::path& saf)
    :data_(saf,std::ios::binary){
    data_size_=length(data_);
    std::ifstream index(sah,std::ios::binary);
    const auto size=length(index);
    require(size>=63&&size<=max_index,"Unsupported SAH index size");
    Reader reader{index,size};
    std::array<std::uint8_t,3> signature{};reader.bytes(signature);
    require(signature==std::array<std::uint8_t,3>{'S','A','H'},"Unsupported SAH signature (encrypted variants not supported)");
    version_=reader.dword();
    const auto count=reader.dword();
    require(count<=max_files,"SAH file count exceeds limit");
    std::array<std::uint8_t,40> reserved{};reader.bytes(reserved);
    Index tree{reader,data_size_,count,0,assets_,{}};
    tree.folder("",0);
    require(assets_.size()==count,"SAH total file count mismatch");
    if(reader.remaining==8){
        std::array<std::uint8_t,8> tail{};reader.bytes(tail);
        require(std::all_of(tail.begin(),tail.end(),[](auto b){return b==0;}),"Unknown SAH trailer");
    }
    require(reader.remaining==0,"Unexpected SAH trailing bytes");
}
const Asset& Archive::find(std::string_view name) const{
    const auto found=assets_.find(key(name));
    require(found!=assets_.end(),"Resource not found");
    return found->second;
}
std::vector<std::uint8_t> Archive::read(std::string_view name,std::size_t max_bytes){
    const auto& entry=find(name);
    require(entry.size<=max_bytes&&entry.size<=64ULL*1024*1024,"Resource exceeds read limit");
    require(entry.offset<=static_cast<std::uint64_t>(std::numeric_limits<std::streamoff>::max()),"Resource offset not representable");
    data_.clear();data_.seekg(static_cast<std::streamoff>(entry.offset));
    require(bool(data_),"SAF seek failed");
    std::vector<std::uint8_t> result(entry.size);
    if(!result.empty())require(bool(data_.read(reinterpret_cast<char*>(result.data()),static_cast<std::streamsize>(result.size()))),"SAF data truncated");
    return result;
}
}
