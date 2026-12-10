#include "Core/Holo.h"

#include <cstring>
#include <string>
#include <vector>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_win32.h>
#elif defined(__linux__)
#include <X11/Xlib.h>
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_xlib.h>
#endif

namespace {

struct MinimalVulkanState {
    int width = 760;
    int height = 520;
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    bool mouseDown = false;
    bool running = true;
    float volume = 0.65f;
    int saveCount = 0;
};

void buildMinimalUI(holo::Context& ui, MinimalVulkanState& state) {
    ui.beginFrame(
        static_cast<float>(state.width),
        static_cast<float>(state.height),
        state.mouseX,
        state.mouseY,
        state.mouseDown);

    const auto panelStyle = holo::style()
        .width(340)
        .margin(60, holo::Auto)
        .padding(20)
        .radius(16);

    const auto primaryStyle = holo::style()
        .background(holo::linearGradient(135.0f, "#4a8cff", "#7c3aed"))
        .color("#ffffff")
        .borderColor("transparent")
        .hover(holo::style().scale(1.02f))
        .active(holo::style().scale(0.98f))
        .transition(0.18f, holo::EaseOut);

    holo::window("Einstellungen", panelStyle);
    holo::text("Hallo aus dem Vulkan-Minimalbeispiel!");
    holo::slider("Lautstärke", state.volume, 0.0f, 1.0f);
    if (holo::button("Speichern", primaryStyle)) {
        state.saveCount += 1;
    }
    if (state.saveCount > 0) {
        holo::text(
            "Gespeichert (" + std::to_string(state.saveCount) + "x)",
            holo::style().fontSize(13).color(holo::var("success")));
    }
    holo::end();

    ui.endFrame();
}

int runVulkanLoop(
    VkInstance instance,
    VkSurfaceKHR surface,
    MinimalVulkanState& state,
    bool smokeTest,
    bool (*pumpEvents)(MinimalVulkanState&, void*),
    void* platformData) {
    uint32_t gpuCount = 0;
    vkEnumeratePhysicalDevices(instance, &gpuCount, nullptr);
    if (gpuCount == 0) {
        return 1;
    }
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    vkEnumeratePhysicalDevices(instance, &gpuCount, gpus.data());
    VkPhysicalDevice phys = gpus[0];

    uint32_t qCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qCount, nullptr);
    std::vector<VkQueueFamilyProperties> qProps(qCount);
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qCount, qProps.data());

    uint32_t qFamily = UINT32_MAX;
    for (uint32_t i = 0; i < qCount; i++) {
        VkBool32 sup = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(phys, i, surface, &sup);
        if ((qProps[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0u && sup == VK_TRUE) {
            qFamily = i;
            break;
        }
    }
    if (qFamily == UINT32_MAX) {
        return 1;
    }

    const float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = qFamily;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;

    const char* exts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = exts;

    VkDevice device = VK_NULL_HANDLE;
    if (vkCreateDevice(phys, &dci, nullptr, &device) != VK_SUCCESS) {
        return 1;
    }
    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(device, qFamily, 0, &queue);

    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys, surface, &caps);
    uint32_t fmtCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surface, &fmtCount, nullptr);
    std::vector<VkSurfaceFormatKHR> fmts(fmtCount);
    vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surface, &fmtCount, fmts.data());
    const VkSurfaceFormatKHR fmt = fmts[0];

    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX || extent.width == 0) {
        extent = {static_cast<uint32_t>(state.width), static_cast<uint32_t>(state.height)};
    }
    state.width = static_cast<int>(extent.width);
    state.height = static_cast<int>(extent.height);

    VkSwapchainCreateInfoKHR sci{};
    sci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    sci.surface = surface;
    sci.minImageCount = caps.minImageCount > 1 ? caps.minImageCount : 2;
    sci.imageFormat = fmt.format;
    sci.imageColorSpace = fmt.colorSpace;
    sci.imageExtent = extent;
    sci.imageArrayLayers = 1;
    sci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    sci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    sci.preTransform = caps.currentTransform;
    sci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    sci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    sci.clipped = VK_TRUE;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    if (vkCreateSwapchainKHR(device, &sci, nullptr, &swapchain) != VK_SUCCESS) {
        vkDestroyDevice(device, nullptr);
        return 1;
    }

    VkAttachmentDescription att{};
    att.format = fmt.format;
    att.samples = VK_SAMPLE_COUNT_1_BIT;
    att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    att.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 1;
    sub.pColorAttachments = &ref;

    VkRenderPassCreateInfo rpi{};
    rpi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpi.attachmentCount = 1;
    rpi.pAttachments = &att;
    rpi.subpassCount = 1;
    rpi.pSubpasses = &sub;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    vkCreateRenderPass(device, &rpi, nullptr, &renderPass);

    uint32_t imgCount = 0;
    vkGetSwapchainImagesKHR(device, swapchain, &imgCount, nullptr);
    std::vector<VkImage> imgs(imgCount);
    vkGetSwapchainImagesKHR(device, swapchain, &imgCount, imgs.data());

    std::vector<VkImageView> views(imgCount);
    std::vector<VkFramebuffer> fbs(imgCount);
    for (uint32_t i = 0; i < imgCount; i++) {
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = imgs[i];
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = fmt.format;
        vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        vi.subresourceRange.levelCount = 1;
        vi.subresourceRange.layerCount = 1;
        vkCreateImageView(device, &vi, nullptr, &views[i]);

        VkFramebufferCreateInfo fbi{};
        fbi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbi.renderPass = renderPass;
        fbi.attachmentCount = 1;
        fbi.pAttachments = &views[i];
        fbi.width = extent.width;
        fbi.height = extent.height;
        fbi.layers = 1;
        vkCreateFramebuffer(device, &fbi, nullptr, &fbs[i]);
    }

    VkCommandPoolCreateInfo cpi{};
    cpi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpi.queueFamilyIndex = qFamily;
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    vkCreateCommandPool(device, &cpi, nullptr, &cmdPool);

    VkCommandBufferAllocateInfo cba{};
    cba.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cba.commandPool = cmdPool;
    cba.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cba.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    vkAllocateCommandBuffers(device, &cba, &cmd);

    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, nullptr, 0};
    VkSemaphore acquireSem = VK_NULL_HANDLE;
    VkSemaphore renderSem = VK_NULL_HANDLE;
    vkCreateSemaphore(device, &si, nullptr, &acquireSem);
    vkCreateSemaphore(device, &si, nullptr, &renderSem);

    int code = 0;
    {
        holo::Context ui;
        holo::VulkanBackend backend(ui, phys, device, queue, qFamily, renderPass);
        if (!backend.isValid()) {
            code = 1;
        } else {
            int frames = 0;
            while (pumpEvents(state, platformData)) {
                uint32_t imgIdx = 0;
                if (vkAcquireNextImageKHR(
                        device,
                        swapchain,
                        UINT64_MAX,
                        acquireSem,
                        VK_NULL_HANDLE,
                        &imgIdx) != VK_SUCCESS) {
                    break;
                }

                buildMinimalUI(ui, state);

                vkResetCommandBuffer(cmd, 0);
                VkCommandBufferBeginInfo bi{};
                bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
                bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                vkBeginCommandBuffer(cmd, &bi);

                backend.prepareFrame(cmd);

                VkClearValue clearVal{};
                clearVal.color = {{0.09f, 0.09f, 0.13f, 1.0f}};

                VkRenderPassBeginInfo rpb{};
                rpb.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
                rpb.renderPass = renderPass;
                rpb.framebuffer = fbs[imgIdx];
                rpb.renderArea.extent = extent;
                rpb.clearValueCount = 1;
                rpb.pClearValues = &clearVal;

                vkCmdBeginRenderPass(cmd, &rpb, VK_SUBPASS_CONTENTS_INLINE);
                backend.render(cmd);
                vkCmdEndRenderPass(cmd);
                vkEndCommandBuffer(cmd);

                const VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
                VkSubmitInfo subInfo{};
                subInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
                subInfo.waitSemaphoreCount = 1;
                subInfo.pWaitSemaphores = &acquireSem;
                subInfo.pWaitDstStageMask = &waitStage;
                subInfo.commandBufferCount = 1;
                subInfo.pCommandBuffers = &cmd;
                subInfo.signalSemaphoreCount = 1;
                subInfo.pSignalSemaphores = &renderSem;
                vkQueueSubmit(queue, 1, &subInfo, VK_NULL_HANDLE);

                VkPresentInfoKHR pres{};
                pres.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
                pres.waitSemaphoreCount = 1;
                pres.pWaitSemaphores = &renderSem;
                pres.swapchainCount = 1;
                pres.pSwapchains = &swapchain;
                pres.pImageIndices = &imgIdx;
                vkQueuePresentKHR(queue, &pres);
                vkQueueWaitIdle(queue);

                frames += 1;
                if (smokeTest && frames >= 2) {
                    break;
                }
            }
        }
    }

    vkDeviceWaitIdle(device);
    vkDestroySemaphore(device, renderSem, nullptr);
    vkDestroySemaphore(device, acquireSem, nullptr);
    vkDestroyCommandPool(device, cmdPool, nullptr);
    for (uint32_t i = 0; i < imgCount; i++) {
        vkDestroyFramebuffer(device, fbs[i], nullptr);
        vkDestroyImageView(device, views[i], nullptr);
    }
    vkDestroyRenderPass(device, renderPass, nullptr);
    vkDestroySwapchainKHR(device, swapchain, nullptr);
    vkDestroyDevice(device, nullptr);
    return code;
}

#if defined(_WIN32)

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* state = reinterpret_cast<MinimalVulkanState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (msg == WM_NCCREATE) {
        const auto* cs = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    if (state != nullptr) {
        switch (msg) {
        case WM_MOUSEMOVE:
            state->mouseX = static_cast<float>(GET_X_LPARAM(lParam));
            state->mouseY = static_cast<float>(GET_Y_LPARAM(lParam));
            return 0;
        case WM_LBUTTONDOWN:
            state->mouseDown = true;
            SetCapture(hwnd);
            return 0;
        case WM_LBUTTONUP:
            state->mouseDown = false;
            ReleaseCapture();
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                state->running = false;
                PostQuitMessage(0);
            }
            return 0;
        case WM_CLOSE:
        case WM_DESTROY:
            state->running = false;
            PostQuitMessage(0);
            return 0;
        default:
            break;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool pumpWin32(MinimalVulkanState& state, void*) {
    MSG m{};
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
        if (m.message == WM_QUIT) {
            state.running = false;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }
    return state.running;
}

int runMinimalVulkan(bool smokeTest) {
    MinimalVulkanState state;
    HINSTANCE inst = GetModuleHandleW(nullptr);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"HoloVulkanMinimalWin";
    RegisterClassExW(&wc);

    RECT r{0, 0, state.width, state.height};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"HoloUI - Vulkan Minimal",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        r.right - r.left,
        r.bottom - r.top,
        nullptr,
        nullptr,
        inst,
        &state);
    if (hwnd == nullptr) {
        return 1;
    }
    ShowWindow(hwnd, smokeTest ? SW_HIDE : SW_SHOW);

    const char* exts[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "HoloExampleVulkan";
    app.applicationVersion = 1;
    app.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = 2;
    ci.ppEnabledExtensionNames = exts;

    int code = 1;
    VkInstance vkInst = VK_NULL_HANDLE;
    if (vkCreateInstance(&ci, nullptr, &vkInst) == VK_SUCCESS) {
        VkWin32SurfaceCreateInfoKHR si{};
        si.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
        si.hinstance = inst;
        si.hwnd = hwnd;
        VkSurfaceKHR surf = VK_NULL_HANDLE;
        if (vkCreateWin32SurfaceKHR(vkInst, &si, nullptr, &surf) == VK_SUCCESS) {
            code = runVulkanLoop(vkInst, surf, state, smokeTest, &pumpWin32, nullptr);
            vkDestroySurfaceKHR(vkInst, surf, nullptr);
        }
        vkDestroyInstance(vkInst, nullptr);
    }

    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, inst);
    return code;
}

#elif defined(__linux__)

struct X11Env {
    Display* display = nullptr;
    Atom wmDelete = None;
};

bool pumpX11(MinimalVulkanState& state, void* raw) {
    auto* env = static_cast<X11Env*>(raw);
    while (XPending(env->display) > 0) {
        XEvent ev{};
        XNextEvent(env->display, &ev);
        if (ev.type == MotionNotify) {
            state.mouseX = static_cast<float>(ev.xmotion.x);
            state.mouseY = static_cast<float>(ev.xmotion.y);
        } else if (ev.type == ButtonPress && ev.xbutton.button == Button1) {
            state.mouseDown = true;
        } else if (ev.type == ButtonRelease && ev.xbutton.button == Button1) {
            state.mouseDown = false;
        } else if (ev.type == ClientMessage && static_cast<Atom>(ev.xclient.data.l[0]) == env->wmDelete) {
            state.running = false;
        }
    }
    return state.running;
}

int runMinimalVulkan(bool smokeTest) {
    Display* dpy = XOpenDisplay(nullptr);
    if (dpy == nullptr) {
        return 1;
    }

    MinimalVulkanState state;
    Window win = XCreateSimpleWindow(
        dpy,
        DefaultRootWindow(dpy),
        0,
        0,
        static_cast<unsigned int>(state.width),
        static_cast<unsigned int>(state.height),
        1,
        0,
        0);
    XSelectInput(
        dpy,
        win,
        ExposureMask | KeyPressMask | ButtonPressMask |
            ButtonReleaseMask | PointerMotionMask | StructureNotifyMask);
    Atom wmDel = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(dpy, win, &wmDel, 1);
    if (!smokeTest) {
        XMapWindow(dpy, win);
    }

    const char* exts[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_XLIB_SURFACE_EXTENSION_NAME};
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "HoloExampleVulkan";
    app.applicationVersion = 1;
    app.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = 2;
    ci.ppEnabledExtensionNames = exts;

    int code = 1;
    VkInstance vkInst = VK_NULL_HANDLE;
    if (vkCreateInstance(&ci, nullptr, &vkInst) == VK_SUCCESS) {
        VkXlibSurfaceCreateInfoKHR si{};
        si.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
        si.dpy = dpy;
        si.window = win;
        VkSurfaceKHR surf = VK_NULL_HANDLE;
        if (vkCreateXlibSurfaceKHR(vkInst, &si, nullptr, &surf) == VK_SUCCESS) {
            X11Env env{dpy, wmDel};
            code = runVulkanLoop(vkInst, surf, state, smokeTest, &pumpX11, &env);
            vkDestroySurfaceKHR(vkInst, surf, nullptr);
        }
        vkDestroyInstance(vkInst, nullptr);
    }

    XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
    return code;
}

#endif

}

int main(int argc, char** argv) {
    bool smokeTest = false;
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--smoke-test") == 0) {
            smokeTest = true;
        }
    }
    return runMinimalVulkan(smokeTest);
}
