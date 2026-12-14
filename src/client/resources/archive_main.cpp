#include "archive.hpp"
#include <iostream>
#include <stdexcept>
#include <openssl/evp.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
using ep45::client::resources::Archive;
int main(int argc,char** argv){
    if(!((argc==4&&std::string_view(argv[3])=="list")||(argc==5&&(std::string_view(argv[3])=="stat"||std::string_view(argv[3])=="sha256"||std::string_view(argv[3])=="read")))){
        std::cerr<<"Usage: ep45-client-assets DATA.SAH DATA.SAF list | stat PATH | sha256 PATH | read PATH\n";
        return 2;
    }
    try{
        Archive archive(argv[1],argv[2]);
        const std::string_view command=argv[3];
        if(command=="list"){
            std::cout<<"SAH version="<<archive.version()<<" files="<<archive.assets().size()<<" SAF bytes="<<archive.data_size()<<'\n';
            for(const auto& [key,asset]:archive.assets())std::cout<<asset.size<<'\t'<<asset.path<<'\n';
        }else if(command=="stat"){
            const auto& asset=archive.find(argv[4]);
            std::cout<<"offset="<<asset.offset<<" size="<<asset.size<<" version="<<asset.version<<'\n';
        }else{
            const auto data=archive.read(argv[4]);
            if(command=="read"){
#ifdef _WIN32
                if(_setmode(_fileno(stdout),_O_BINARY)==-1)throw std::runtime_error("Cannot configure binary output");
#endif
                if(!data.empty())std::cout.write(reinterpret_cast<const char*>(data.data()),static_cast<std::streamsize>(data.size()));
            }else{
                unsigned char digest[32]{};unsigned length=0;
                if(EVP_Digest(data.data(),data.size(),digest,&length,EVP_sha256(),nullptr)!=1||length!=32)throw std::runtime_error("SHA256 failed");
                const char hex[]="0123456789abcdef";
                for(auto value:digest)std::cout<<hex[value>>4]<<hex[value&15];
                std::cout<<'\n';
            }
        }
        if(!std::cout)throw std::runtime_error("Resource output failed");
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
