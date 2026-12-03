#pragma once
#include <boundary.hpp>

namespace srz80::sdk {
class FetchWindow {
    const SrhHostMemoryV1 *memory = nullptr;
    SrhHandle owner = 0;
    SrhHandle space = 0;
    SrhFetchWindow window{SRH_INIT(SrhFetchWindow), 0, 0, 0, nullptr, nullptr};

public:
    void bind(const SrhHostMemoryV1 *api, SrhHandle master, SrhHandle memory_space) {
        window.revision = nullptr;
        memory = nullptr;
        owner = master;
        space = memory_space;
        if (valid(api) && has_field(api, &SrhHostMemoryV1::fetch_window) && api->fetch_window)
            memory = api;
    }

    const uint8_t *lookup(uint32_t address, uint32_t size, bool fetch = true) {
        const uint64_t last = uint64_t(address) + size - 1;
        if (!size || last > UINT32_MAX) return nullptr;
        if (window.revision && *window.revision == window.stamp &&
            address >= window.first && last <= window.last)
            return window.bytes + (address - window.first);
        if (!memory || !fetch) return nullptr;
        if (memory->fetch_window(memory->context, owner, space, address, &window) != SRH_OK ||
            !window.revision || !window.bytes || address < window.first || last > window.last) {
            window.revision = nullptr;
            return nullptr;
        }
        return window.bytes + (address - window.first);
    }
};

inline const SrhHostMemoryV1 *host_memory(const ShouryoHost *host) {
    const void *extension = nullptr;
    if (!host->query || host->query(host->context, "host.memory.v1", &extension) != SRH_OK)
        return nullptr;
    auto *memory = static_cast<const SrhHostMemoryV1 *>(extension);
    return valid(memory) ? memory : nullptr;
}
}
