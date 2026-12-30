#pragma once

#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

// PX21's frame-transfer poll, not a generic replacement for DMA waits.
// The original VBlank callback increments the counter. The original DMA1
// handler clears the flag. Neither writer, nor the ten-tick timeout, changes.
namespace px21NativeWaitV7
{
    inline constexpr uint32_t type = 0x50583257u; // PX2W, private External wait.
    inline constexpr uint32_t object = px21end::E_268540;
    inline constexpr uint32_t resumePc = px21end::E_12E590;
    inline std::atomic<uint64_t> blocked{0}, flagReleased{0}, timeoutReleased{0};

    inline bool enabled()
    {
        return true;
    }

    inline bool target(const R5900Context &context)
    {
        const uint32_t caller = getRegU32(&context, 31);
        return context.pc == resumePc && getRegU32(&context, 4) == object &&
               (caller == px21end::E_143B04 || caller == px21end::E_143DB8);
    }

    // 0 = keep waiting; 1 = original DMA flag cleared; 2 = original timeout.
    inline unsigned ready(const uint8_t *ram, const R5900Context &context)
    {
        uint32_t flag, counter;
        std::memcpy(&flag, ram + object + 8u, sizeof(flag));
        if ((flag & 0x10u) == 0u) return 1u;
        std::memcpy(&counter, ram + object + 12u, sizeof(counter));
        const int64_t limit = static_cast<int64_t>(_mm_extract_epi64(context.r[3], 0));
        return static_cast<int64_t>(static_cast<int32_t>(counter)) >= limit ? 2u : 0u;
    }

    inline void begin()
    {
    }

    inline void completed(unsigned reason)
    {
        auto &counter = reason == 1u ? flagReleased : timeoutReleased;
        counter.fetch_add(1u, std::memory_order_relaxed);
        
    }
}
