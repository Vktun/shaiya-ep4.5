#include "archive.hpp"
#include "texture.hpp"
#include "sdata.hpp"
#include <iostream>
#include <stdexcept>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using namespace ep45::client::resources;
int main(int argc,char** argv){
    if(argc!=5){std::cerr<<"Usage: ep45-client-decode SAH SAF dds-info|dds-rgba|monster-info PATH\n";return 2;}
    try{
        Archive a(argv[1],argv[2]);auto data=a.read(argv[4]);std::string_view command=argv[3];
        if(command=="monster-info"){
            const auto monsters=read_plain_monsters(data);
            std::cout<<"Monster records="<<monsters.size()<<'\n';
            for(std::size_t i=0;i<monsters.size();++i){
                const auto& m=monsters[i];std::cout<<"row="<<i<<" model="<<m.model<<" level="<<m.level<<" hp="<<m.hp
                    <<" ai="<<unsigned(m.ai)<<" size="<<unsigned(m.size)<<" element="<<unsigned(m.element)<<'\n';
            }
        }else if(command=="dds-info"||command=="dds-rgba"){
            const auto t=decode_dds(data);
            if(command=="dds-info")std::cout<<"DDS "<<format_name(t.format)<<" width="<<t.width<<" height="<<t.height<<" mips="<<t.mips<<'\n';
            else{
#ifdef _WIN32
                if(_setmode(_fileno(stdout),_O_BINARY)==-1)throw std::runtime_error("Cannot configure binary output");
#endif
                std::cout.write(reinterpret_cast<const char*>(t.rgba.data()),static_cast<std::streamsize>(t.rgba.size()));
            }
        }else throw std::runtime_error("Unknown decode command");
        if(!std::cout)throw std::runtime_error("Output failed");return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
