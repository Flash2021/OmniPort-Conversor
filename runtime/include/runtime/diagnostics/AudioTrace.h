#pragma once
#include "runtime/reescrita/px21_chaves.h"
#include <cstdlib>
#include "runtime/diagnostics/CaptureSupport.h"
#include <array>
#include <sstream>
#include <unordered_set>
// This traces the existing audio route. It never creates voices or fakes RPCs.
namespace b10or::diagnostics::audio {
enum Kind:uint32_t {Device=1,PcmInput,PcmStop,VagInput,VagDecoded,SoundRpc,PlayRequest,PlayResult,SpuRegister,SpuDma,RpcBegin,RpcEnd,FileImport,FileResult,Module,DeviceOutput,UnknownImport,PcmSignal};
struct Event {uint64_t timeNs;uint32_t kind,phase;uint64_t a,b,c,d;};
static_assert(sizeof(Event)==48);
struct Trace {
    std::mutex mutex;std::array<uint64_t,32>counts{};
    std::vector<Event> pending;std::unordered_set<uint64_t>dmaContents;
    uint64_t eventLimit=option("PX21_AUDIO_EVENTS",2000000,20000000),events=0,discarded=0,payloads=0,missingPayloads=0;
    std::atomic<uint64_t>callbacks{0},frames{0},nonzeroCallbacks{0};
    uint64_t nextReport=0,blobBytes=0;
    Trace(){pending.reserve(512);std::atexit(&finish);}
    void flush(){if(pending.empty())return;if(!output().append("audio-events.bin",pending.data(),pending.size()*sizeof(Event)))discarded+=pending.size();pending.clear();}
    void report(){
    return; // V80pe: relatorios periodicos so com PX21_RELATORIOS=1
        
    }
    static void finish();
};
inline Trace&trace(){static auto*p=new Trace;return *p;}
inline void Trace::finish(){if(!enabled())return;auto&t=trace();std::lock_guard<std::mutex>lock(t.mutex);t.flush();t.report();}
inline void event(Kind kind,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint64_t d=0) noexcept {
    if(!enabled())return;HostGuard guard;try{auto&t=trace();const auto n=nowNs();const unsigned p=phase();std::lock_guard<std::mutex>lock(t.mutex);++t.counts[unsigned(kind)];
        // Register traces are diagnostic-only; normal performance retains totals.
        if(kind!=SpuRegister||audioPayloadsEnabled()){
            if(t.events<t.eventLimit){t.pending.push_back({n,uint32_t(kind),p,a,b,c,d});++t.events;if(t.pending.size()==512)t.flush();}else ++t.discarded;
        }
        if(n>=t.nextReport){t.nextReport=n+5000000000ull;t.flush();t.report();}
    }catch(...){}
}
inline void callback(unsigned frames,bool nonzero) noexcept {
    // Initialized by setAudioReady before callback installation; no allocation,
    // IO, mutex, clocks or floating-point operations on the audio thread.
    if(!enabled())return;auto&t=trace();t.callbacks.fetch_add(1,std::memory_order_relaxed);t.frames.fetch_add(frames,std::memory_order_relaxed);if(nonzero)t.nonzeroCallbacks.fetch_add(1,std::memory_order_relaxed);
}
inline bool blob(const char*kind,uint64_t a,const void*data,size_t bytes,bool unique=false) noexcept {
    if(!enabled()||!data||!bytes)return false;HostGuard guard;
    try{auto&t=trace();std::lock_guard<std::mutex>lock(t.mutex);
        if(bytes>output().limit/4||t.blobBytes>output().limit/4-bytes){++t.missingPayloads;return false;}
        const uint64_t h=hashBytes(data,bytes);if(unique&&t.dmaContents.contains(h))return true;
        const auto name=std::string("audio-")+kind+"-"+std::to_string(++t.payloads)+"-"+hex64(a)+"-"+hex64(h)+".bin";
        if(output().binary(name,data,bytes)){
            t.blobBytes+=bytes;if(unique)t.dmaContents.insert(h);
            const auto metadata=std::string("{\"file\":")+jsonString(name)+",\"kind\":"+jsonString(kind)+",\"key\":"+std::to_string(a)+",\"bytes\":"+std::to_string(bytes)+",\"time_ns\":"+std::to_string(nowNs())+",\"phase\":"+std::to_string(phase())+"}\n";
            if(!output().append("audio-payloads.jsonl",metadata.data(),metadata.size()))++t.missingPayloads;return true;
        }++t.missingPayloads;return false;
    }catch(...){return false;}
}
inline void dma(unsigned core,uint32_t control,uint32_t address,uint64_t bytes,const uint8_t*ram,size_t ramBytes,const std::vector<uint32_t>&registers) noexcept {
    event(SpuDma,core,control,address,bytes);if(!enabled()||!audioPayloadsEnabled())return;
    const size_t phys=address&0x1fffffffu;
    if(bytes && phys<=ramBytes && bytes<=ramBytes-phys)blob("spu-dma",(uint64_t(core)<<32)|address,ram+phys,size_t(bytes),true);
    else event(PlayResult,0,0,0,0xBAD0u);
    blob("spu-registers",core,registers.data(),registers.size()*4);
}

inline void probePcm(unsigned core,const void*data,size_t bytes) noexcept {
    if(!enabled()||!data||core>1||bytes>65536)return;
    HostGuard guard;const auto*p=static_cast<const uint8_t*>(data);uint64_t nonzero=0,peak=0;
    for(size_t i=0;i+1<bytes;i+=2){int16_t x;std::memcpy(&x,p+i,2);nonzero+=x!=0;peak=std::max<uint64_t>(peak,x<0?-int32_t(x):int32_t(x));}
    event(PcmSignal,core,bytes,nonzero,peak);
    if(!audioPayloadsEnabled())return;
    static thread_local std::array<unsigned,16>saved{};const unsigned slot=phase()*2+core;
    if(saved[slot]<4 || (nonzero&&saved[slot]==4)){++saved[slot];blob("pcm-input",(uint64_t(slot)<<32)|unsigned(bytes),data,bytes);}
}



struct Rpc {
    uint32_t sid,fn;const void*receive;size_t receiveBytes;
    Rpc(uint32_t s,uint32_t f,const void*send,size_t n,const void*r,size_t rn):sid(s),fn(f),receive(r),receiveBytes(rn){event(RpcBegin,s,f,n,rn);if(audioPayloadsEnabled()&&send&&n<=65536)blob("rpc-send",(uint64_t(s)<<32)|f,send,n,true);}
    ~Rpc(){event(RpcEnd,sid,fn,receiveBytes);if(audioPayloadsEnabled()&&receive&&receiveBytes<=65536)blob("rpc-receive",(uint64_t(sid)<<32)|fn,receive,receiveBytes,true);}
};
} // namespace b10or::diagnostics::audio
