#pragma once

#include "Core/Accessibility.h"

#include <cstdint>
#include <span>

namespace holo {
class Context;

class Win32Accessibility {
public:
    static void attachWindow(void* nativeWindowHandle, Context& context);
    static void detachWindow(void* nativeWindowHandle);
    static void syncTree(
        void* nativeWindowHandle,
        Context& context,
        std::span<const AccessibleNode> nodes,
        float effectiveScale);
    static bool handleGetObject(
        void* nativeWindowHandle,
        uint64_t wParam,
        int64_t lParam,
        Context& context,
        int64_t& outResult);
};
}
