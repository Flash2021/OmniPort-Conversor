#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace b10or::geometry {

// A native draw-preparation request. No renderer API, instruction decoder or
// VIF register block belongs to this contract. The stream adapter translates
// its source format once before passing a request to the geometry processor.
enum class Invocation : std::uint8_t { Start, Continue };
enum class PacketObservation : std::uint8_t { Precise, RegionExit };

struct GeometryJob {
    Invocation invocation = Invocation::Start;
    std::uint32_t entry = 0;
    std::uint32_t drawBase = 0;
    std::uint32_t elementBase = 0;
    std::uint32_t workLimit = 65536;
    // RegionExit is valid only for a sink that consumes completed packet bytes
    // without observing intermediate producer state. No work crosses a job,
    // source upload, input upload or new packet-open boundary.
    PacketObservation packetObservation = PacketObservation::Precise;
};

// Explicit input/output ownership: the caller retains this arena during the
// synchronous job. A resumed job may observe uploads made between submissions.
// No worker may retain a span after the submission returns.
struct GeometryInputs {
    std::span<std::uint8_t> arena;
};

// This view is accepted only by the source-format adapter/binder. The native
// execution loop receives linked routines, never source instruction words.
struct ProgramSource {
    std::span<const std::uint8_t> bytes;
    std::uint64_t generation = 0;
    bool tracked = false;
};

} // namespace b10or::geometry
