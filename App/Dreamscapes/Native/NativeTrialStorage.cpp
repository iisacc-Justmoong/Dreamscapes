#include "NativeTrialStorage.h"
#include <atomic>
#include <memory>
#include <string>
#if defined(__linux__)
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace dreamscapes::native {
using namespace iisacc::accounts::native;
#if defined(__linux__)
namespace {
struct Store final {
    std::filesystem::path directory;
    std::string name;
    std::atomic<unsigned> sequence{0};
    int openDirectory() const {
        if (directory.empty() || !directory.is_absolute()) return -1;
        std::error_code error;
        const bool created=std::filesystem::create_directories(directory,error);
        if (error) return -1;
        if (created && ::chmod(directory.c_str(),0700)!=0) return -1;
        const int fd=::open(directory.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
        struct stat info{};
        if (fd<0) return -1;
        if (::fstat(fd,&info)!=0 || !S_ISDIR(info.st_mode) || info.st_uid!=::geteuid() || (info.st_mode&0077)) {
            ::close(fd);return -1;
        }
        return fd;
    }
    SecretResult read() const {
        const int dir=openDirectory();if(dir<0) return {SecretResult::Status::error,{}};
        const int fd=::openat(dir,name.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW);const int failure=errno;::close(dir);
        if(fd<0) return {failure==ENOENT?SecretResult::Status::not_found:SecretResult::Status::error,{}};
        struct stat info{};
        if (::fstat(fd,&info)!=0 || !S_ISREG(info.st_mode) || info.st_uid!=::geteuid() ||
            (info.st_mode&0077) || info.st_size<0 || info.st_size>4096) {
            ::close(fd);return {SecretResult::Status::error,{}};
        }
        std::string bytes(static_cast<std::size_t>(info.st_size),'\0');std::size_t offset=0;
        while(offset<bytes.size()) {
            const auto count=::read(fd,bytes.data()+offset,bytes.size()-offset);
            if(count<0 && errno==EINTR) continue;
            if(count<=0) {::close(fd);return {SecretResult::Status::error,{}};}
            offset+=static_cast<std::size_t>(count);
        }
        ::close(fd);return {SecretResult::Status::found,std::move(bytes)};
    }
    bool write(std::string_view bytes) {
        if(bytes.size()>4096) return false;
        const int dir=openDirectory();if(dir<0) return false;
        const auto temporary=".trial-"+std::to_string(::getpid())+"-"+std::to_string(sequence.fetch_add(1));
        const int fd=::openat(dir,temporary.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
        if(fd<0) {::close(dir);return false;}
        std::size_t offset=0;bool ok=true;
        while(offset<bytes.size()) {
            const auto count=::write(fd,bytes.data()+offset,bytes.size()-offset);
            if(count<0 && errno==EINTR) continue;
            if(count<=0) {ok=false;break;}offset+=static_cast<std::size_t>(count);
        }
        if(ok) ok=::fsync(fd)==0;
        if(::close(fd)!=0) ok=false;
        if(ok) ok=::renameat(dir,temporary.c_str(),dir,name.c_str())==0;
        if(ok) ok=::fsync(dir)==0;
        if(!ok) (void)::unlinkat(dir,temporary.c_str(),0);
        ::close(dir);return ok;
    }
};
}
#endif
SessionPersistence trialFilePersistence(std::filesystem::path directory,int major) {
#if defined(__linux__)
    auto store=std::make_shared<Store>();store->directory=std::move(directory);
    store->name="trial-"+std::to_string(major)+".json";
    return {.read=[store] {return store->read();},.write=[store](std::string_view value) {return store->write(value);}};
#else
    (void)directory;(void)major;return {};
#endif
}
}
