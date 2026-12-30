#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace b10or::geometry {

// Bounded value history for condition consumers. Publication is normally in
// order; reads remove a prefix and lastDate is constant time. No live-slot
// scan, repeated minimum search, hardware FIFO entry or STATUS state is used.
// The insertion path also accepts distinct out-of-order availability dates.
template<unsigned Capacity> class ConditionHistory {
    static_assert(Capacity != 0);
    struct Version { std::uint64_t at = 0; std::uint32_t value = 0; };
    std::array<Version, Capacity> versions{};
    unsigned first = 0, count = 0;
    std::uint32_t committed = 0;

    Version& slot(unsigned index) noexcept { return versions[(first + index) % Capacity]; }
    const Version& slot(unsigned index) const noexcept { return versions[(first + index) % Capacity]; }
public:
    void reset(std::uint32_t value = 0) noexcept {
        first = count = 0;
        committed = value;
    }
    std::uint32_t peek(std::uint64_t at) const noexcept {
        for (unsigned index = count; index; --index)
            if (slot(index - 1).at <= at) return slot(index - 1).value;
        return committed;
    }
    std::uint32_t read(std::uint64_t at) noexcept {
        // Sorted dates permit consuming a wholly mature prefix in constant
        // time, with the exact same first/count/committed state and raw slots.
        if(count && slot(count-1u).at<=at) {
            committed=slot(count-1u).value;
            first=(first+count)%Capacity;count=0;return committed;
        }
        while (count && slot(0).at <= at) {
            committed = slot(0).value;
            first = (first + 1u) % Capacity;
            --count;
        }
        return committed;
    }
    bool publish(std::uint32_t value, std::uint64_t issue, unsigned delay) noexcept {
        read(issue);
        if (count == Capacity) return false;
        const Version next{issue + delay, value};
        auto index = count;
        while (index && slot(index - 1).at > next.at) {
            slot(index) = slot(index - 1);
            --index;
        }
        slot(index) = next;
        ++count;
        return true;
    }
    // A native value region has already computed these publications and has
    // no observer between them. Retain the same ring slots, committed value
    // and due dates, while settling the incoming prefix only once.
    struct Publication {std::uint32_t value;std::uint64_t issue;};
    template<std::size_t Count>
    bool publishSeries(const std::array<Publication,Count>& incoming,unsigned delay) noexcept {
        static_assert(Count>0u);
        if constexpr(Count<=Capacity) {
            bool ordered=delay!=0u;
            for(std::size_t i=0;i<Count;++i) {
                if(incoming[i].issue>std::numeric_limits<std::uint64_t>::max()-delay ||
                   (i && incoming[i].issue<incoming[i-1u].issue))ordered=false;
            }
            if(ordered && (!count || lastDate()<=incoming[0].issue)) {
                read(incoming[0].issue);
                // With no incoming future versions and at most Capacity
                // publications, no intermediate publication can overflow.
                for(unsigned i=0;i<Count;++i)
                    slot(i)={incoming[i].issue+delay,incoming[i].value};
                unsigned mature=0;
                const auto lastIssue=incoming[Count-1u].issue;
                while(mature<Count && slot(mature).at<=lastIssue) {
                    committed=slot(mature).value;++mature;
                }
                first=(first+mature)%Capacity;
                count=static_cast<unsigned>(Count)-mature;
                return true;
            }
        }
        // Future inputs, unordered dates and exceptional ranges keep the
        // exact sequential behavior, including the first failing prefix.
        for(const auto& entry:incoming)
            if(!publish(entry.value,entry.issue,delay))return false;
        return true;
    }
    void finish() noexcept { read(std::numeric_limits<std::uint64_t>::max()); }
    unsigned pendingCount() const noexcept {return count;}
    // PX21 V59: leitura das versoes pendentes (retomada do programa direto).
    std::uint64_t pendingDate(unsigned index) const noexcept {return slot(index).at;}
    std::uint32_t pendingValue(unsigned index) const noexcept {return slot(index).value;}
    static constexpr unsigned capacity() noexcept {return Capacity;}
    std::uint64_t firstDate() const noexcept {return count?slot(0).at:0;}
    std::uint64_t lastDate() const noexcept { return count ? slot(count - 1).at : 0; }
};

} // namespace b10or::geometry
