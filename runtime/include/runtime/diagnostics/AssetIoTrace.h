#pragma once

// Optional observation only: no file cache, preload, eviction or allocator.
// The two channels measured here are IOP host reads and IOP -> EE copies;
// they do not stand for every asset operation performed by the original game.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace b10or::diagnostics::assetio {
inline bool enabledV42() noexcept {
    static const bool enabled=[] {
        const auto* value=PX21_CHAVE("PX21_ASSET_IO_V42");
        return value && std::strcmp(value,"1")==0;
    }();
    return enabled;
}
inline void openedV42(const void* owner,std::uint64_t handle,std::string_view path,std::uint64_t bytes) noexcept {
    if(!enabledV42())return;
    // Log the basename only; the stable key distinguishes same-named files
    // without exposing the user's host directory or reading any file data.
    std::uint64_t key=14695981039346656037ull;
    for(const auto character:path){key^=static_cast<unsigned char>(character);key*=1099511628211ull;}
    const auto slash=path.find_last_of("/\\");if(slash!=std::string_view::npos)path.remove_prefix(slash+1u);
    char name[97]{};const auto count=std::min<std::size_t>(path.size(),96u);
    for(std::size_t i=0;i<count;++i){const auto c=static_cast<unsigned char>(path[i]);name[i]=c>=33u && c<=126u?char(c):'_';}
}

struct TotalsV42 {std::uint64_t calls=0,bytes=0,nanoseconds=0,maximum=0,failures=0;};
inline TotalsV42& readTotalsV42() noexcept {static thread_local TotalsV42 value;return value;}
inline TotalsV42& copyTotalsV42() noexcept {static thread_local TotalsV42 value;return value;}
inline void closedV42(const void* owner,std::uint64_t handle) noexcept {
    if(!enabledV42())return;
    
}
class ReadScopeV42 {
    bool enabled=enabledV42();
    const void* owner;std::uint64_t handle,offset,requested,read=0;bool success=false;
    std::chrono::steady_clock::time_point start{};
public:
    ReadScopeV42(const void* instance,std::uint64_t file,std::uint64_t at,std::uint64_t bytes) noexcept
        :owner(instance),handle(file),offset(at),requested(bytes) {
        if(enabled)start=std::chrono::steady_clock::now();
    }
    void completed(std::uint64_t bytes,bool ok) noexcept {read=bytes;success=ok;}
    ~ReadScopeV42() {
        if(!enabled)return;
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
        const auto elapsed=ns>0?static_cast<std::uint64_t>(ns):0u;
        auto& totals=readTotalsV42();
        ++totals.calls;totals.bytes+=read;totals.nanoseconds+=elapsed;
        totals.maximum=std::max(totals.maximum,elapsed);totals.failures+=!success;
        // First 32768 operations, every 256th later operation, and every slow
        // or failed read. Aggregates always include unsampled operations.
        const bool detail=totals.calls<=32768u || (totals.calls&255u)==0u || elapsed>=2000000u || !success;
        if(!detail)return;
    }
};

class CopyScopeV42 {
    bool enabled=enabledV42();
    std::uint32_t destination;std::uint64_t bytes;
    std::chrono::steady_clock::time_point start{};
public:
    CopyScopeV42(std::uint32_t target,std::uint64_t size) noexcept:destination(target),bytes(size) {
        if(enabled)start=std::chrono::steady_clock::now();
    }
    ~CopyScopeV42() {
        if(!enabled)return;
        const auto ns=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count();
        const auto elapsed=ns>0?static_cast<std::uint64_t>(ns):0u;
        auto& totals=copyTotalsV42();
        ++totals.calls;totals.bytes+=bytes;totals.nanoseconds+=elapsed;totals.maximum=std::max(totals.maximum,elapsed);
    }
};
} // namespace b10or::diagnostics::assetio
