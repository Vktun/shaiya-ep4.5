#include "recovery_path.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
#include <cstdlib>
namespace fs = std::filesystem;
int main() {
    char pattern[]="/tmp/ep45-recovery-XXXXXX";
    const auto* tmp=::mkdtemp(pattern);
    if (!tmp) return 1;
    const fs::path dir(tmp);
    struct Cleanup { fs::path path; ~Cleanup(){std::error_code ec;fs::remove_all(path,ec);} } cleanup{dir};
    try {
        auto a=ep45::runtime::reserve_recovery_path(dir,1,2);
        auto b=ep45::runtime::reserve_recovery_path(dir,1,2);
        struct stat st {};
        if(a==b || a.parent_path()!=dir || ::lstat(a.c_str(),&st)!=0 ||
           !S_ISREG(st.st_mode) || (st.st_mode&0777)!=0600 || st.st_size!=0)
            throw std::runtime_error("Recovery reservation mismatch");
        fs::create_directory(dir/"public");
        fs::permissions(dir/"public",fs::perms::all);
        fs::create_directory_symlink(dir,dir/"alias");
        for (const auto& path:{dir/"public",dir/"alias",dir/"missing",fs::path("relative")}) {
            bool rejected=false;
            try {(void)ep45::runtime::reserve_recovery_path(path,1,2);}
            catch(const std::exception&){rejected=true;}
            if(!rejected) throw std::runtime_error("Unsafe directory accepted");
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
