#pragma once

#include "DevTools/UiDebugJson.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace holo {
class Context;

struct DevToolsState {
    bool open = false;
    bool showBoxModel = true;
    bool showIssues = true;
    bool followHover = true;
    int activeTab = 0;
    uint64_t selectedNodeKey = 0;
    uint32_t selectedNodeIndex = 0;
    std::string treeFilter;
    int simulatedWidth = 0;
    int simulatedHeight = 0;
    std::vector<UiDebugNodeCache> lastNodes;
    std::vector<UiLayoutAnomaly> lastAnomalies;
};

class LiveDebugBridge {
public:
    using FrameCaptureCallback = std::function<bool(std::vector<uint8_t>& outRgba, int& outW, int& outH)>;

    LiveDebugBridge() = default;
    ~LiveDebugBridge();

    LiveDebugBridge(const LiveDebugBridge&) = delete;
    LiveDebugBridge& operator=(const LiveDebugBridge&) = delete;

    bool startHttpServer(uint16_t port = 9229);
    void stopHttpServer();
    bool isHttpRunning() const;
    uint16_t httpPort() const;

    void setLiveJsonDirectory(std::string_view directoryPath, int minIntervalMs = 150);
    std::string_view liveJsonDirectory() const;
    void setFrameCaptureCallback(FrameCaptureCallback cb);

    bool tick(Context& ctx, DevToolsState& state);

private:
    void applyCommandJson(std::string_view body, Context& ctx, DevToolsState& state);
    void writeLiveFiles(Context& ctx, const DevToolsState& state);
    bool serveHttpClients(Context& ctx, DevToolsState& state);

    std::uintptr_t _listenSocket = ~static_cast<std::uintptr_t>(0);
#if defined(_WIN32)
    bool _winsockInitialized = false;
#endif
    uint16_t _httpPort = 0;
    std::string _jsonDir;
    int _minIntervalMs = 150;
    uint64_t _lastWrittenHash = 0;
    std::chrono::steady_clock::time_point _lastWriteTime{};
    UiDebugSession _session;
    FrameCaptureCallback _frameCapture;
};
}
