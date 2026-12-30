#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace b10or::geometry {
// Conservative output footprint for a native batch. One bit owns an entire
// 16-byte record, including partial-component writes. This contains no data
// snapshot and does not read back graphics memory.
class ArenaWriteSet {
    std::array<std::uint64_t,16> records{};
public:
    template<unsigned Stride,unsigned Period>
    void includeProgression(unsigned first,unsigned count) noexcept {
        static_assert(Stride<1024u && Period>0u && Period<=1024u);
        static_assert(((Stride*Period)&1023u)==0u);
        // Period is the generator-proven modular address period. Visiting it
        // once covers all later iterations, including a 16-bit counter wrap.
        count=std::min(count,Period);
        if constexpr(Stride==1u) {
            // The same contiguous footprint is set a word at a time, including
            // circular wrap and complete-period coverage.
            first&=1023u;
            const auto contiguous=std::min(count,1024u-first);
            includeRange(first,contiguous);
            if(contiguous<count)includeRange(0u,count-contiguous);
            return;
        }
        for(unsigned n=0;n<count;++n){
            const auto record=first&1023u;
            records[record/64u]|=std::uint64_t(1)<<(record&63u);
            first+=Stride;
        }
    }
    // Test the same conservative record bitmap by word ranges. The packet
    // reader uses this only after proving a payload/header's extent.
    bool intersectsCircular(unsigned first,unsigned count) const noexcept {
        if(!count)return false;
        if(count>=1024u) {
            for(auto word:records)if(word)return true;
            return false;
        }
        first&=1023u;
        const auto contiguous=std::min(count,1024u-first);
        if(intersectsRange(first,contiguous))return true;
        return contiguous<count && intersectsRange(0u,count-contiguous);
    }
private:
    bool intersectsRange(unsigned first,unsigned count) const noexcept {
        if(!count)return false;
        const unsigned last=first+count-1u;
        const auto leading=~std::uint64_t(0)<<(first&63u);
        const auto trailing=~std::uint64_t(0)>>(63u-(last&63u));
        if(first/64u==last/64u)return bool(records[first/64u]&leading&trailing);
        if(records[first/64u]&leading || records[last/64u]&trailing)return true;
        for(unsigned word=first/64u+1u;word<last/64u;++word)
            if(records[word])return true;
        return false;
    }
    void includeRange(unsigned first,unsigned count) noexcept {
        if(!count)return;
        const unsigned last=first+count-1u;
        const auto leading=~std::uint64_t(0)<<(first&63u);
        const auto trailing=~std::uint64_t(0)>>(63u-(last&63u));
        if(first/64u==last/64u){records[first/64u]|=leading&trailing;return;}
        records[first/64u]|=leading;records[last/64u]|=trailing;
        for(unsigned word=first/64u+1u;word<last/64u;++word)
            records[word]=~std::uint64_t(0);
    }
public:
    bool contains(unsigned record) const noexcept {
        record&=1023u;
        return bool(records[record/64u]&(std::uint64_t(1)<<(record&63u)));
    }
};
}
