#pragma once

namespace holo {

struct PlatformCapabilities {
    static constexpr bool hasOpenGL() {
        return true;
    }

    static constexpr bool hasVulkan() {
#if defined(HOLO_HAS_VULKAN)
        return true;
#else
        return false;
#endif
    }

    static constexpr bool hasD3D11() {
#if defined(HOLO_HAS_D3D11)
        return true;
#else
        return false;
#endif
    }

    static constexpr bool hasD3D12() {
#if defined(HOLO_HAS_D3D12)
        return true;
#else
        return false;
#endif
    }
};

}
