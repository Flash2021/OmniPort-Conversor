#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cerrno>
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64

// Host measurements never change guest registers, virtual cycles or deadlines.
// Wall durations include waits. Nested stages must not be added together.
namespace px21CostsV9 {
using Clock = std::chrono::steady_clock;
enum Cost { Guest, Iop, Vu0, Vu1, Submit, SubmitPrepare, BackendLock,
            GpuSubmit, GpuReadback, CpuPresent, HostUpload, HostDraw,
            PacingWait, IdleWait, Costs };
inline constexpr const char *names[Costs] = {
    "guest", "iop", "vu0", "vu1", "submit", "submitPrepare", "backendLock",
    "gpuSubmit", "gpuReadback", "cpuPresent", "hostUpload", "hostDraw",
    "pacingWait", "idleWait"};
inline std::array<std::atomic<uint64_t>,Costs> calls{}, samples{}, nanos{};

// Fine-grained diagnostics are opt-in. These counters were previously on
// for every primitive, guest call and IOP safe point even in normal play.
// Disabling measurement never skips a guest call, lock, cycle or deadline.
inline bool fineProfileEnabledV43() noexcept {
    static const bool enabled=[] {
        const auto* value=PX21_CHAVE("PX21_FINE_PROFILE_V43");
        return value && std::strcmp(value,"1")==0;
    }();
    return enabled;
}
inline bool fineCostV43(Cost cost) noexcept {
    return cost==Guest || cost==Iop || cost==Vu0 || cost==Vu1 ||
           cost==Submit || cost==SubmitPrepare;
}
inline bool measurementsEnabled() noexcept {
    static const bool enabled=[] {
        const auto* value=PX21_CHAVE("PX21_PERFORMANCE_COUNTERS");
        return (value && std::strcmp(value,"1")==0) || fineProfileEnabledV43();
    }();
    return enabled;
}

inline uint64_t elapsed(Clock::time_point from) {
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now()-from).count());
}
inline void add(Cost cost, uint64_t ns) {
    nanos[cost].fetch_add(ns,std::memory_order_relaxed);
    samples[cost].fetch_add(1,std::memory_order_relaxed);
}
struct Timer {
    Cost cost; bool active; Clock::time_point start;
    explicit Timer(Cost c):cost(c),active(false) {
        if(!measurementsEnabled() || (fineCostV43(c) && !fineProfileEnabledV43()))return;
        active=true;
        const auto count=calls[c].fetch_add(1,std::memory_order_relaxed)+1;
        // IOP runs at hundreds of thousands of safe points per second. Only
        // its duration is sampled, and the output labels the estimate.
        if(c==Iop) active=((count*0x9e3779b97f4a7c15ull)^(count>>17u))>>58u==0u;
        if(active) start=Clock::now();
    }
    ~Timer() { if(active) add(cost,elapsed(start)); }
};
template<class Mutex> struct Lock {
    Mutex &mutex;
    explicit Lock(Mutex &value):mutex(value) {
        if(!mutex.try_lock()) {
            if(!measurementsEnabled()){mutex.lock();return;}
            const auto start=Clock::now(); mutex.lock();
            calls[BackendLock].fetch_add(1,std::memory_order_relaxed);
            add(BackendLock,elapsed(start));
        }
    }
    ~Lock() { mutex.unlock(); }
    Lock(const Lock&)=delete; Lock& operator=(const Lock&)=delete;
};
struct PcSlot {
    std::atomic<uint32_t> pc{0};
    std::atomic<uint64_t> calls{0}, inclusive{0}, self{0};
};
inline std::array<PcSlot,8192> pcs{};
inline PcSlot *slot(uint32_t pc) {
    if(!pc) return nullptr;
    auto index=((pc>>2u)*2654435761u)&8191u;
    for(size_t n=0;n<pcs.size();++n,index=(index+1u)&8191u) {
        auto &s=pcs[index]; auto key=s.pc.load(std::memory_order_relaxed);
        if(!key && s.pc.compare_exchange_strong(key,pc,std::memory_order_relaxed)) return &s;
        if(key==pc) return &s;
    }
     return nullptr;
}
struct PcScope;
inline thread_local PcScope *currentPc=nullptr;
struct PcScope {
    PcScope *parent; PcSlot *record; Clock::time_point start; uint64_t children=0;
    bool active;
    explicit PcScope(uint32_t pc):parent(nullptr),record(nullptr),active(fineProfileEnabledV43()) {
        // No hash-table probe, atomic update, clock read or parent-chain edit
        // in the normal path. The opt-in path keeps the original nested timer.
        if(!active)return;
        parent=currentPc;record=slot(pc);start=Clock::now();currentPc=this;
    }
    ~PcScope() {
        if(!active)return;
        const auto ns=elapsed(start); currentPc=parent;
        if(parent) parent->children+=ns;
        else { calls[Guest].fetch_add(1,std::memory_order_relaxed); add(Guest,ns); }
        if(record) {
            record->calls.fetch_add(1,std::memory_order_relaxed);
            record->inclusive.fetch_add(ns,std::memory_order_relaxed);
            record->self.fetch_add(ns>children?ns-children:0,std::memory_order_relaxed);
        }
    }
};
inline bool reportDue(bool force=false) {
    if(!measurementsEnabled())return false;
    static auto next=Clock::now(); const auto now=Clock::now();
    if(!force && now<next) return false;
    next=now+std::chrono::seconds(2); return true;
}
inline void activate() {
    if(!measurementsEnabled())return;
    
    (void)true;
}
inline void report(uint64_t cycles,uint64_t fields) {
    if(!measurementsEnabled())return;
    static auto begin=Clock::now();
    const unsigned mxcsr=_mm_getcsr(); const int error=errno;
    for(unsigned c=0;c<Costs;++c) {
        // Missing fine counters mean unmeasured, never zero execution cost.
        if(!fineProfileEnabledV43() && fineCostV43(static_cast<Cost>(c)))continue;
        const auto n=calls[c].load(),s=samples[c].load(),ns=nanos[c].load();
        
    }
    if(!fineProfileEnabledV43()) {_mm_setcsr(mxcsr);errno=error;return;}
    struct Entry { uint32_t pc; uint64_t calls,ns,self; };
    std::array<Entry,8> top{};
    for(const auto &s:pcs) {
        Entry e{s.pc.load(),s.calls.load(),s.inclusive.load(),s.self.load()};
        if(!e.pc || !e.calls) continue;
        for(size_t i=0;i<top.size();++i) if(e.self>top[i].self) {
            for(size_t j=top.size()-1;j>i;--j) top[j]=top[j-1]; top[i]=e; break;
        }
    }
    static auto nextFullV14=Clock::now();const auto nowFullV14=Clock::now(); // Limita o inventario completo a uma publicacao por dez segundos.
    if(nowFullV14>=nextFullV14){nextFullV14=nowFullV14+std::chrono::seconds(10); // Preserva o ranking anterior e publica todas as funcoes instrumentadas.
    } // Mantem a restauracao original de MXCSR e errno abaixo.
    _mm_setcsr(mxcsr); errno=error;
}
}
