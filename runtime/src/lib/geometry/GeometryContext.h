#pragma once
#include "geometry/VectorMath.h"
#include "geometry/GeometryConditions.h"
#include "geometry/GeometryArena.h"
#include "geometry/GeometryAdmission.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>

namespace b10or::geometry {
// Value lifetime at the native ABI. These are latest SSA values and dates,
// not hardware write FIFO entries or a simulated register-file retirement.
struct IntegerValue {
    std::int32_t value=0,visible=0;std::uint64_t available=0;
    std::int32_t oldVisible(std::uint64_t at) const noexcept {
        return available<=at?value:visible;
    }
    void write(std::int32_t next,std::uint64_t at,unsigned delay) noexcept {
        visible=oldVisible(at);value=static_cast<std::int16_t>(next);available=at+delay;
    }
};

// CPU-owned packet lifetime at the renderer boundary. It reads only bytes
// whose producer version is valid at that date, and never advances one cycle
// at a time. A memory producer synchronizes this cursor before replacing data.
class PacketStream {
public:
    using Submit=void(*)(void*,const std::uint8_t*,std::uint32_t);
    // A fault replaces the old undifferentiated failure bit. First failure
    // wins, so later unwinding cannot hide the original transport detector.
    enum class Fault : std::uint8_t {None,MissingSource,OverlappingOpen,Capacity,UnsupportedFormat,PayloadInvariant};
private:
    std::array<std::uint8_t,65536> bytes{};
    std::uint8_t*source=nullptr;std::uint32_t sourceBytes=0;
    Submit submit=nullptr;void*owner=nullptr;
    std::uint32_t begin=0,copied=0,tagEnd=0;
    std::uint64_t nextRead=0,lastRead=0,deferredReadUntil=0;
    bool active=false,eop=false,deferred=false,completed=false,hasDeferredRead=false;
    Fault failure=Fault::None;
    std::uint64_t tagAtFailure=0;
    void setFault(Fault reason,std::uint64_t tag=0) noexcept {
        if(failure==Fault::None){failure=reason;tagAtFailure=tag;}
    }
    void copy(unsigned count) noexcept {
        unsigned offset=(begin+copied)%sourceBytes;
        while(count){
            const unsigned part=std::min(count,sourceBytes-offset);
            std::memcpy(bytes.data()+copied,source+offset,part);
            copied+=part;count-=part;offset=0;
        }
    }
    static bool decodeTag(std::uint64_t tag,unsigned start,unsigned& end,bool& stop) noexcept {
        const auto loops=tag&32767u,format=(tag>>58u)&3u;
        auto registers=(tag>>60u)&15u;if(!registers)registers=16;
        std::uint64_t length=16;
        if(format==0)length+=loops*registers*16;
        else if(format==1)length+=((loops*registers+1)&~std::uint64_t(1))*8;
        else if(format==2)length+=loops*16;
        else return false;
        if(start>65536u || length>65536u-start)return false;
        end=start+static_cast<unsigned>(length);stop=bool(tag&32768u);return true;
    }
    bool readTag() noexcept {
        std::uint64_t tag=0;std::memcpy(&tag,bytes.data()+copied-16,8);
        if(decodeTag(tag,copied-16,tagEnd,eop))return true;
        setFault(((tag>>58u)&3u)==3u?Fault::UnsupportedFormat:Fault::Capacity,tag);
        return false;
    }
    bool canReadAhead(std::uint64_t until,const ArenaWriteSet& writes,const std::uint8_t* arena) const noexcept {
        if(fault())return false;
        if(!active || nextRead>until)return true;
        if(source!=arena || sourceBytes!=16384u || !regionWithoutObserver(until))return false;
        auto offset=copied,end=tagEnd;
        auto at=nextRead;
        auto stop=eop;
        // Inspect headers individually, but prove each payload's immutable
        // circular record range in bitmap words rather than one record at a time.
        // All reads stay at the same dates; a failed proof mutates no state.
        while(at<=until){
            if(offset>65536u-16u)return false;
            const auto record=((begin+offset)&16383u)/16u;
            if(!end){
                if(writes.contains(record))return false;
                std::uint64_t tag=0;std::memcpy(&tag,source+record*16u,8);
                if(!decodeTag(tag,offset,end,stop))return false;
            }
            if(end<=offset || end>65536u || ((end-offset)&15u))return false;
            const auto available=1u+(until-at)/2u;
            const auto quads=static_cast<unsigned>(std::min<std::uint64_t>(available,(end-offset)/16u));
            if(!quads || writes.intersectsCircular(record,quads))return false;
            offset+=quads*16u;at+=2u*quads;
            if(offset==end){
                if(stop)return true;
                end=0;stop=false;
            }
        }
        return true;
    }
    void complete() {
        active=false;
        if(deferred)completed=true;
        else if(submit)submit(owner,bytes.data(),copied);
    }
public:
    void bind(std::uint8_t*data,unsigned size,Submit fn,void*object) noexcept {
        source=data;sourceBytes=size;submit=fn;owner=object;
    }
    void reset() noexcept {active=deferred=completed=hasDeferredRead=false;failure=Fault::None;tagAtFailure=0;begin=copied=tagEnd=0;nextRead=lastRead=deferredReadUntil=0;eop=false;}
    bool pending() const noexcept {return active;}
    bool fault() const noexcept {return failure!=Fault::None;}
    const char* faultReason() const noexcept {
        switch(failure){
        case Fault::None:return "none";
        case Fault::MissingSource:return "missing-source";
        case Fault::OverlappingOpen:return "overlapping-packet-open";
        case Fault::Capacity:return "packet-capacity";
        case Fault::UnsupportedFormat:return "unsupported-tag-format";
        case Fault::PayloadInvariant:return "payload-invariant";
        }
        return "invalid-fault-code";
    }
    std::uint64_t faultTag() const noexcept {return tagAtFailure;}
    std::uint32_t copiedBytes() const noexcept {return copied;}
    std::uint32_t expectedEnd() const noexcept {return tagEnd;}
    std::uint64_t lastDate() const noexcept {return lastRead;}
    bool regionWithoutObserver(std::uint64_t until) const noexcept {
        if(deferred)return true;
        if(!active)return true;
        // Stay strictly inside a parsed payload. Parsing a later tag or
        // completing this one can invoke a consumer, so those are boundaries.
        if(!tagEnd || tagEnd<=copied)return false;
        const auto quads=(tagEnd-copied)/16u;
        return quads && until<nextRead+2u*(quads-1u);
    }
    bool protectReadOnlyBatch(std::uint64_t until,const ArenaWriteSet& writes,const std::uint8_t* arena) {
        // Failure of the proof must not consume a header, publish a callback,
        // mutate a cursor or mark a fault. The ordinary path remains valid.
        if(!canReadAhead(until,writes,arena))return false;
        // These are the same reads/copies as normal advance(), moved across
        // disjoint writes only. Completion stays at the native-region boundary
        // when deferred; a precise observer admits no early completion at all.
        advance(until);return !fault();
    }
    bool open(unsigned qword,std::uint64_t issue) noexcept {
        if(active || completed){setFault(Fault::OverlappingOpen);return false;}
        if(!source || sourceBytes<16){setFault(Fault::MissingSource);return false;}
        begin=(qword*16u)%sourceBytes;copied=tagEnd=0;eop=false;active=true;nextRead=issue+1;return true;
    }
    void sourceRead(std::uint64_t at) {
        if(!active)return; // No cursor or pending horizon exists without an active packet.
        // A value region without a precise observer only READS this arena at
        // a load. Packet reads commute with it: retain their horizon and copy
        // once before the next store, explicit advance or region exit.
        if(deferred){
            deferredReadUntil=hasDeferredRead?std::max(deferredReadUntil,at):at;
            hasDeferredRead=true;return;
        }
        advance(at);
    }
    void advance(std::uint64_t until) {
        // A store must never overwrite bytes ahead of a postponed read.
        // Include earlier load horizons even if a caller supplies an older
        // date. This preserves the original monotonic packet cursor.
        if(hasDeferredRead){until=std::max(until,deferredReadUntil);hasDeferredRead=false;}
        while(active && nextRead<=until){
            if(!tagEnd){
                if(copied>bytes.size()-16){setFault(Fault::Capacity);active=false;return;}
                copy(16);lastRead=nextRead;nextRead+=2;
                if(!readTag()){active=false;return;}
            } else {
                if(tagEnd<copied || tagEnd>bytes.size()){
                    setFault(Fault::PayloadInvariant);active=false;return;
                }
                const auto available=1+(until-nextRead)/2;
                const auto quads=std::min<std::uint64_t>(available,(tagEnd-copied)/16);
                if(!quads){setFault(Fault::PayloadInvariant);active=false;return;}
                copy(static_cast<unsigned>(quads*16));lastRead=nextRead+2*(quads-1);nextRead+=2*quads;
            }
            if(copied==tagEnd){
                if(eop)complete();
                else {tagEnd=0;eop=false;}
            }
        }
    }
    bool drain(std::uint64_t limit,std::uint64_t&date) {
        advance(limit);
        date=active?limit:std::max(date,lastRead);
        return !active && !fault();
    }
    void beginValueRegion(bool deferCompletion) noexcept {deferred=deferCompletion;}
    void endValueRegion() {
        // Also flush on a failed/short region that did not reach its final
        // advance(). Keep completion deferred until its native frame is ready.
        if(hasDeferredRead)advance(deferredReadUntil);
        deferred=false;
        if(completed){
            // A value region contains no packet-open operation. Its completed
            // bytes therefore remain owned and immutable in this buffer; no
            // extra allocation, copy or asynchronous pointer is introduced.
            completed=false;
            if(submit)submit(owner,bytes.data(),copied);
        }
    }
};

struct GeometryContext {
    using Vector=math::Vector;
    // The generated native stage uses constant field indexes, which permits
    // normal C++ propagation and register allocation across mathematical nodes.
    alignas(16) Vector vectors[32]{};
    alignas(16) Vector visibleVectors[32]{};
    Vector accumulator=_mm_setzero_ps();
    std::array<IntegerValue,16> integers{};
    std::array<std::array<std::uint64_t,4>,32> vectorDates{};
    std::uint32_t immediate=0,q=0;
    std::uint32_t qNext=0,clipHistory=0;std::uint64_t qDate=0;
    ConditionHistory<4> mac;ConditionHistory<8> clip;
    std::uint8_t*data=nullptr;std::uint32_t dataBytes=0;
    PacketStream packets;
    GeometryAdmission admission;
    // Completion summary: old mature dates do not need a per-job array scan.
    // Every supported vector writer has delay four; its last due date is
    // monotonic. A one-cycle integer is ready when its issued pair returns.
    std::uint64_t latestVectorDate=0;
    std::uint32_t pendingIntegerMask=0;
    std::uint64_t date=0;
    std::uint32_t top=0,itop=0;
    bool failed=false;
    // Zero means no delayed branch input. The old integer value already
    // lives in integers[branchInput].visible; keep one selector, no second
    // copy of the value or separate validity state.
    std::uint8_t branchInput=0;

    void reset() noexcept {
        for(auto&v:vectors)v=_mm_setzero_ps();vectors[0]=_mm_setr_ps(0,0,0,1);
        for(unsigned r=0;r<32;++r)visibleVectors[r]=vectors[r];
        accumulator=_mm_setzero_ps();integers={};vectorDates={};
        latestVectorDate=0;pendingIntegerMask=0;
        immediate=q=0;qNext=clipHistory=0;qDate=0;
        mac.reset();clip.reset();packets.reset();admission.reset();date=0;top=itop=0;
        failed=false;
        branchInput=0;
    }
    std::int32_t integer(unsigned n) const noexcept {return n?integers[n].value:0;}
    template<unsigned Reg,unsigned Mask> void writeVector(Vector value,std::uint64_t at,unsigned delay) noexcept {
        static_assert(Reg<32 && Mask<16);
        if constexpr(Reg!=0 && Mask!=0){
            unsigned publish=0;
            const auto ready=at+delay;
            latestVectorDate=std::max(latestVectorDate,ready);
            for(unsigned lane=0;lane<4;++lane)if(Mask&(8u>>lane)){
                if(vectorDates[Reg][lane]<=at)publish|=8u>>lane;
                vectorDates[Reg][lane]=ready;
            }
            // SSE2 bit selection publishes only visible lanes without a pair
            // of temporary float arrays or float load/store reconstruction.
            visibleVectors[Reg]=math::mergeSelected(visibleVectors[Reg],vectors[Reg],publish);
            vectors[Reg]=math::merge<Mask>(vectors[Reg],value);
        }
    }
    template<unsigned Mask> void writeAccumulator(Vector value) noexcept {
        accumulator=math::merge<Mask>(accumulator,value);
    }
    void begin(unsigned inputTop,unsigned inputItop,bool resume) noexcept {
        top=inputTop;itop=inputItop;failed=false;
        if(resume)return;
        latestVectorDate=0;pendingIntegerMask=0;
        for(unsigned reg=1;reg<32;++reg){
            unsigned publish=0;
            for(unsigned lane=0;lane<4;++lane)
                if(vectorDates[reg][lane]<=date)publish|=8u>>lane;
            vectors[reg]=visibleVectors[reg]=math::mergeSelected(visibleVectors[reg],vectors[reg],publish);
            vectorDates[reg]={};
        }
        for(auto&v:integers){v.value=v.oldVisible(date);v.visible=v.value;v.available=0;}
        scalar(date);qDate=0;qNext=q;mac.reset(mac.read(date));clipHistory=clip.read(date);clip.reset(clipHistory);
        packets.reset();
        branchInput=0;vectors[0]=visibleVectors[0]=_mm_setr_ps(0,0,0,1);integers[0]={};
    }
    std::int32_t branchInteger(unsigned n) const noexcept {
        return !n?0:branchInput==n?integers[n].visible:integers[n].value;
    }
    void writeInteger(unsigned n,std::int32_t value,std::uint64_t at,unsigned delay,bool backup) noexcept {
        if(n){
            integers[n].write(value,at,delay);
            pendingIntegerMask=(pendingIntegerMask&~(1u<<n))|(delay>1u?(1u<<n):0u);
            if(backup)branchInput=static_cast<std::uint8_t>(n);
        }
    }
    std::uint32_t scalar(std::uint64_t at) noexcept {
        if(qDate && qDate<=at){q=qNext;qDate=0;}return q;
    }
    void writeScalar(float value,std::uint64_t at,unsigned delay) noexcept {
        scalar(at);qNext=std::bit_cast<std::uint32_t>(value);qDate=at+delay;
    }
    bool writeMac(std::uint32_t value,std::uint64_t at) noexcept {
        if(!mac.publish(value,at,4)){failed=true;return false;}return true;
    }
    void appendClip(std::uint32_t bits,std::uint64_t at) noexcept {
        clipHistory=((clipHistory<<6)|bits)&0x00ffffffu;
        if(!clip.publish(clipHistory,at,4))failed=true;
    }
    void setClip(std::uint32_t bits,std::uint64_t at) noexcept {
        clipHistory=bits&0x00ffffffu;if(!clip.publish(clipHistory,at,4))failed=true;
    }
    Vector load(unsigned qword,std::uint64_t at) {
        packets.sourceRead(at);const unsigned address=(qword*16)&(dataBytes-1);
        return _mm_castsi128_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(data+address)));
    }
    template<unsigned Mask> void store(unsigned qword,Vector value,std::uint64_t at) {
        packets.advance(at);const unsigned address=(qword*16)&(dataBytes-1);
        const auto before=_mm_castsi128_ps(_mm_loadu_si128(reinterpret_cast<const __m128i*>(data+address)));
        const auto output=math::merge<Mask>(before,value);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(data+address),_mm_castps_si128(output));
    }
    // PX21 V63: jump/jumpFixed/after (usados so pelas fronteiras do catalogo) removidos.
};
} // namespace b10or::geometry
