#pragma once
// Ben 10 Omni-Recomp: host-only diagnostics shared by EE, VU and IOP.
// No guest layout changes. All file operations preserve errno and FP state.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <cstdint>
#include <atomic>
#include <cfenv>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>
#if defined(__x86_64__) || defined(_M_X64)
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64
#endif
namespace b10or::diagnostics {
using Clock=std::chrono::steady_clock;
inline uint64_t nowNs() noexcept {return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count());}
struct HostGuard {
    fenv_t environment{}; int error=errno; bool valid=std::fegetenv(&environment)==0;
#if defined(__x86_64__) || defined(_M_X64)
    unsigned csr=_mm_getcsr();
#endif
    ~HostGuard(){if(valid)std::fesetenv(&environment);
#if defined(__x86_64__) || defined(_M_X64)
        _mm_setcsr(csr);
#endif
        errno=error;
    }
};
inline uint64_t option(const char*name,uint64_t fallback,uint64_t maximum) noexcept {
    const char*p=std::getenv(name); if(!p || !*p)return fallback;
    uint64_t n=0; for(;*p;++p){if(*p<'0'||*p>'9'||n>maximum/10)return fallback;n=n*10+unsigned(*p-'0');if(n>maximum)return fallback;}return n;
}
struct Output {
    std::string directory;std::mutex io;
    uint64_t limit=option("PX21_AUDIO_CAPTURE_MIB",1024,16384)*1024*1024;
    std::atomic<uint64_t>used{0},ioErrors{0},deniedBytes{0}; uint64_t origin=nowNs();
    explicit Output(const char*path):directory(path?path:""){
        if(!directory.empty()){std::error_code ec;std::filesystem::create_directories(directory,ec);if(ec)++ioErrors;}
    }
    bool binary(const std::string&name,const void*data,size_t bytes,bool quota=true) noexcept {
        if(directory.empty())return false;HostGuard guard;std::lock_guard<std::mutex>lock(io);
        if(quota && (bytes>limit || used>limit-bytes)){deniedBytes+=bytes;return false;}
        try{auto path=std::filesystem::path(directory)/name;auto tmp=path;tmp+=".tmp";
            FILE*f=std::fopen(tmp.string().c_str(),"wb");if(!f){++ioErrors;return false;}
            const bool wrote=bytes==0||std::fwrite(data,1,bytes,f)==bytes;const bool closed=std::fclose(f)==0;
            if(!wrote||!closed){++ioErrors;std::error_code ec;std::filesystem::remove(tmp,ec);return false;}
            std::error_code ec;std::filesystem::rename(tmp,path,ec);
            if(ec){std::filesystem::remove(path,ec);ec.clear();std::filesystem::rename(tmp,path,ec);}
            if(ec){++ioErrors;return false;}if(quota)used+=bytes;return true;
        }catch(...){++ioErrors;return false;}
    }
    bool append(const std::string&name,const void*data,size_t bytes) noexcept {
        if(directory.empty())return false;HostGuard guard;std::lock_guard<std::mutex>lock(io);
        if(bytes>limit||used>limit-bytes){deniedBytes+=bytes;return false;}
        try{FILE*f=std::fopen((std::filesystem::path(directory)/name).string().c_str(),"ab");if(!f){++ioErrors;return false;}
            const bool wrote=bytes==0||std::fwrite(data,1,bytes,f)==bytes;const bool closed=std::fclose(f)==0;
            if(!wrote||!closed){++ioErrors;return false;}used+=bytes;return true;
        }catch(...){++ioErrors;return false;}
    }
};
inline Output&output(){static auto*p=new Output(nullptr);return *p;}
inline bool enabled() noexcept {static const bool on=[](){return false;}();return on;}
inline bool audioPayloadsEnabled() noexcept {static const bool on=enabled()&&option("PX21_AUDIO_PAYLOADS",0,1)!=0;return on;}
inline uint64_t hashBytes(const void*data,size_t n) noexcept {auto*p=static_cast<const unsigned char*>(data);uint64_t h=14695981039346656037ull;for(size_t i=0;i<n;++i){h^=p[i];h*=1099511628211ull;}return h;}
inline std::string hex64(uint64_t value){char b[24];std::snprintf(b,sizeof(b),"%016llx",(unsigned long long)value);return b;}
inline std::string jsonString(const std::string&s){std::string r="\"";for(unsigned char c:s){if(c=='"'||c=='\\'){r+='\\';r+=char(c);}else if(c<32){char b[8];std::snprintf(b,sizeof(b),"\\u%04x",unsigned(c));r+=b;}else r+=char(c);}return r+'"';}
inline unsigned phase() noexcept {
    // Single game-thread polling; no terminal reader competes with the runner.
    static thread_local uint64_t next=0;static thread_local unsigned current=0;
    if(!enabled())return 0;const auto n=nowNs();if(n<next)return current;next=n+500000000ull;
    HostGuard guard;try{auto path=std::filesystem::path(output().directory)/"phase.txt";if(FILE*f=std::fopen(path.string().c_str(),"rb")){unsigned p=0;if(std::fscanf(f,"%u",&p)==1&&p<8)current=p;std::fclose(f);}}catch(...){}return current;
}
inline constexpr const char*phases[]={"inicio","cg","menu","3d","inimigo","ataque","falha","outro"};
} // namespace b10or::diagnostics
