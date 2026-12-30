#pragma once
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

// BEN10-DOC-DISC-MAPPING-V1: the IOP publishes actual virtual-disc extents.
// Saving can add directory sectors. EE reads must use that exact LSN space.
namespace ben10_disc_mapping {
struct Extent { std::filesystem::path path; uint32_t lsn=0,size=0; };
inline std::mutex mutex;
inline std::vector<Extent> files;
inline void clear() { std::lock_guard lock(mutex); files.clear(); }
inline void publish(std::string_view path,uint32_t lsn,uint32_t size) {
    std::lock_guard lock(mutex);
    const std::filesystem::path host{std::string(path)};
    auto found=std::find_if(files.begin(),files.end(),[&](const auto &e){return e.path==host;});
    if(found!=files.end()) *found={host,lsn,size}; else files.push_back({host,lsn,size});
}
inline std::optional<Extent> resolve(uint32_t lsn,uint32_t sectors) {
    std::lock_guard lock(mutex);
    for(const auto &file:files) {
        const uint64_t end=uint64_t(file.lsn)+(uint64_t(file.size)+2047u)/2048u;
        if(lsn>=file.lsn && uint64_t(lsn)+sectors<=end) return file;
    }
    return std::nullopt;
}
}
