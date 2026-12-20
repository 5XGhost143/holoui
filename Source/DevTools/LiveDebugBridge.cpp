#include "DevTools/LiveDebugBridge.h"

#include "Core/Context.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace holo {
namespace {
constexpr std::uintptr_t kInvalidSocketHandle = ~static_cast<std::uintptr_t>(0);

#if defined(_WIN32)
struct HoloWsaData {
    uint16_t version = 0;
    uint16_t highVersion = 0;
    uint16_t maxSockets = 0;
    uint16_t maxUdpDg = 0;
    char* vendorInfo = nullptr;
    char description[257]{};
    char systemStatus[129]{};
    uint64_t padding[16]{};
};

struct HoloSockAddrIn {
    int16_t sinFamily = 2;
    uint16_t sinPort = 0;
    uint32_t sinAddr = 0;
    char sinZero[8]{};
};

using WsaStartupFn = int(__stdcall*)(uint16_t, HoloWsaData*);
using WsaCleanupFn = int(__stdcall*)();
using SocketFn = std::uintptr_t(__stdcall*)(int, int, int);
using BindFn = int(__stdcall*)(std::uintptr_t, const void*, int);
using ListenFn = int(__stdcall*)(std::uintptr_t, int);
using AcceptFn = std::uintptr_t(__stdcall*)(std::uintptr_t, void*, int*);
using RecvFn = int(__stdcall*)(std::uintptr_t, char*, int, int);
using SendFn = int(__stdcall*)(std::uintptr_t, const char*, int, int);
using CloseSocketFn = int(__stdcall*)(std::uintptr_t);
using IoctlSocketFn = int(__stdcall*)(std::uintptr_t, long, unsigned long*);
using SetSockOptFn = int(__stdcall*)(std::uintptr_t, int, int, const char*, int);

struct WinSockApi {
    HMODULE module = nullptr;
    WsaStartupFn wsaStartup = nullptr;
    WsaCleanupFn wsaCleanup = nullptr;
    SocketFn createSocket = nullptr;
    BindFn bindSocket = nullptr;
    ListenFn listenSocket = nullptr;
    AcceptFn acceptSocket = nullptr;
    RecvFn recvData = nullptr;
    SendFn sendData = nullptr;
    CloseSocketFn closeSocket = nullptr;
    IoctlSocketFn ioctlSocket = nullptr;
    SetSockOptFn setSockOpt = nullptr;
    bool loaded = false;

    bool ensureLoaded() {
        if (loaded) {
            return true;
        }
        module = LoadLibraryW(L"ws2_32.dll");
        if (module == nullptr) {
            return false;
        }
        wsaStartup = reinterpret_cast<WsaStartupFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "WSAStartup")));
        wsaCleanup = reinterpret_cast<WsaCleanupFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "WSACleanup")));
        createSocket = reinterpret_cast<SocketFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "socket")));
        bindSocket = reinterpret_cast<BindFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "bind")));
        listenSocket = reinterpret_cast<ListenFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "listen")));
        acceptSocket = reinterpret_cast<AcceptFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "accept")));
        recvData = reinterpret_cast<RecvFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "recv")));
        sendData = reinterpret_cast<SendFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "send")));
        closeSocket = reinterpret_cast<CloseSocketFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "closesocket")));
        ioctlSocket = reinterpret_cast<IoctlSocketFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "ioctlsocket")));
        setSockOpt = reinterpret_cast<SetSockOptFn>(
            reinterpret_cast<void*>(GetProcAddress(module, "setsockopt")));
        loaded = wsaStartup != nullptr && wsaCleanup != nullptr && createSocket != nullptr &&
            bindSocket != nullptr && listenSocket != nullptr && acceptSocket != nullptr &&
            recvData != nullptr && sendData != nullptr && closeSocket != nullptr &&
            ioctlSocket != nullptr && setSockOpt != nullptr;
        return loaded;
    }
};

WinSockApi& winSock() {
    static WinSockApi api;
    return api;
}

uint16_t hostToNet16(uint16_t v) {
    return static_cast<uint16_t>((v >> 8) | ((v & 0xFFu) << 8));
}

uint32_t hostToNet32(uint32_t v) {
    return ((v & 0x000000FFu) << 24) |
        ((v & 0x0000FF00u) << 8) |
        ((v & 0x00FF0000u) >> 8) |
        ((v & 0xFF000000u) >> 24);
}
#endif

std::string extractJsonString(std::string_view json, std::string_view key) {
    const std::string needle = "\"" + std::string(key) + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string_view::npos) {
        return std::string();
    }
    pos = json.find(':', pos + needle.size());
    if (pos == std::string_view::npos) {
        return std::string();
    }
    pos += 1;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        pos += 1;
    }
    if (pos >= json.size() || json[pos] != '"') {
        return std::string();
    }
    pos += 1;
    std::string out;
    while (pos < json.size() && json[pos] != '"') {
        if (json[pos] == '\\' && pos + 1 < json.size()) {
            pos += 1;
        }
        out.push_back(json[pos]);
        pos += 1;
    }
    return out;
}

bool extractJsonDouble(std::string_view json, std::string_view key, double& outValue) {
    const std::string needle = "\"" + std::string(key) + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string_view::npos) {
        return false;
    }
    pos = json.find(':', pos + needle.size());
    if (pos == std::string_view::npos) {
        return false;
    }
    pos += 1;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        pos += 1;
    }
    if (pos >= json.size()) {
        return false;
    }
    const char* start = json.data() + pos;
    const char* end = json.data() + json.size();
    if (*start == '+' && start + 1 < end) {
        start += 1;
    }
    double val = 0.0;
    const std::from_chars_result res = std::from_chars(start, end, val);
    if (res.ec != std::errc{} || res.ptr == start) {
        return false;
    }
    outValue = val;
    return true;
}

bool extractJsonBool(std::string_view json, std::string_view key, bool& outValue) {
    const std::string needle = "\"" + std::string(key) + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string_view::npos) {
        return false;
    }
    pos = json.find(':', pos + needle.size());
    if (pos == std::string_view::npos) {
        return false;
    }
    pos += 1;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        pos += 1;
    }
    if (json.substr(pos).starts_with("true")) {
        outValue = true;
        return true;
    }
    if (json.substr(pos).starts_with("false")) {
        outValue = false;
        return true;
    }
    return false;
}

void writeTextFileAtomic(const std::filesystem::path& targetPath, std::string_view content) {
    std::error_code ec;
    std::filesystem::create_directories(targetPath.parent_path(), ec);
    const std::filesystem::path tempPath = targetPath.string() + ".tmp";
    {
        std::ofstream ofs(tempPath, std::ios::binary | std::ios::trunc);
        if (!ofs.good()) {
            return;
        }
        ofs.write(content.data(), static_cast<std::streamsize>(content.size()));
    }
    std::filesystem::rename(tempPath, targetPath, ec);
    if (ec) {
        std::filesystem::remove(targetPath, ec);
        std::filesystem::rename(tempPath, targetPath, ec);
    }
}

void sendHttpResponse(
    std::uintptr_t clientSock,
    int statusCode,
    std::string_view contentType,
    std::string_view body) {
    const char* statusText = statusCode == 200 ? "OK" : (statusCode == 400 ? "Bad Request" : "Not Found");
    char header[256];
    const int headerLen = std::snprintf(
        header,
        sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %.*s\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Content-Length: %zu\r\n"
        "Connection: close\r\n\r\n",
        statusCode,
        statusText,
        static_cast<int>(contentType.size()),
        contentType.data(),
        body.size());
    if (headerLen <= 0) {
        return;
    }
    auto sendAll = [clientSock](const char* data, size_t len) {
        size_t sentTotal = 0;
        while (sentTotal < len) {
            const int chunk = static_cast<int>(std::min<size_t>(len - sentTotal, 65536u));
#if defined(_WIN32)
            const int n = winSock().sendData(clientSock, data + sentTotal, chunk, 0);
#else
            const ssize_t n = ::send(static_cast<int>(clientSock), data + sentTotal, static_cast<size_t>(chunk), 0);
#endif
            if (n <= 0) {
                break;
            }
            sentTotal += static_cast<size_t>(n);
        }
    };
    sendAll(header, static_cast<size_t>(headerLen));
    if (!body.empty()) {
        sendAll(body.data(), body.size());
    }
}
}

LiveDebugBridge::~LiveDebugBridge() {
    stopHttpServer();
}

bool LiveDebugBridge::startHttpServer(uint16_t port) {
    stopHttpServer();
    if (port == 0) {
        return false;
    }
#if defined(_WIN32)
    WinSockApi& ws = winSock();
    if (!ws.ensureLoaded()) {
        return false;
    }
    HoloWsaData wsaData{};
    if (ws.wsaStartup(0x0202u, &wsaData) != 0) {
        return false;
    }
    _winsockInitialized = true;

    std::uintptr_t sock = ws.createSocket(2, 1, 6);
    if (sock == kInvalidSocketHandle) {
        stopHttpServer();
        return false;
    }

    int reuse = 1;
    ws.setSockOpt(sock, 0xFFFF, 0x0004, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    HoloSockAddrIn addr{};
    addr.sinFamily = 2;
    addr.sinPort = hostToNet16(port);
    addr.sinAddr = hostToNet32(0x7F000001u);
    if (ws.bindSocket(sock, &addr, sizeof(addr)) != 0 || ws.listenSocket(sock, 16) != 0) {
        ws.closeSocket(sock);
        stopHttpServer();
        return false;
    }

    unsigned long nonBlocking = 1;
    ws.ioctlSocket(sock, static_cast<long>(0x8004667EUL), &nonBlocking);
    _listenSocket = sock;
    _httpPort = port;
    return true;
#else
    const int sock = ::socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        return false;
    }
    int reuse = 1;
    ::setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(sock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0 ||
        ::listen(sock, 16) != 0) {
        ::close(sock);
        return false;
    }
    const int flags = ::fcntl(sock, F_GETFL, 0);
    if (flags >= 0) {
        ::fcntl(sock, F_SETFL, flags | O_NONBLOCK);
    }
    _listenSocket = static_cast<std::uintptr_t>(sock);
    _httpPort = port;
    return true;
#endif
}

void LiveDebugBridge::stopHttpServer() {
#if defined(_WIN32)
    if (_listenSocket != kInvalidSocketHandle && winSock().loaded) {
        winSock().closeSocket(_listenSocket);
    }
    _listenSocket = kInvalidSocketHandle;
    _httpPort = 0;
    if (_winsockInitialized && winSock().loaded) {
        winSock().wsaCleanup();
    }
    _winsockInitialized = false;
#else
    if (_listenSocket != kInvalidSocketHandle) {
        ::close(static_cast<int>(_listenSocket));
        _listenSocket = kInvalidSocketHandle;
    }
    _httpPort = 0;
#endif
}

bool LiveDebugBridge::isHttpRunning() const {
    return _listenSocket != kInvalidSocketHandle;
}

uint16_t LiveDebugBridge::httpPort() const {
    return _httpPort;
}

void LiveDebugBridge::setLiveJsonDirectory(std::string_view directoryPath, int minIntervalMs) {
    _jsonDir.assign(directoryPath);
    _minIntervalMs = std::max(0, minIntervalMs);
}

std::string_view LiveDebugBridge::liveJsonDirectory() const {
    return _jsonDir;
}

void LiveDebugBridge::setFrameCaptureCallback(FrameCaptureCallback cb) {
    _frameCapture = std::move(cb);
}

bool LiveDebugBridge::tick(Context& ctx, DevToolsState& state) {
    if (!ctx.uiDevMode()) {
        return false;
    }
    bool commandApplied = false;
    if (isHttpRunning()) {
        commandApplied = serveHttpClients(ctx, state);
    }
    if (!_jsonDir.empty()) {
        writeLiveFiles(ctx, state);
    }
    return commandApplied;
}

void LiveDebugBridge::writeLiveFiles(Context& ctx, const DevToolsState& state) {
    const auto now = std::chrono::steady_clock::now();
    const uint64_t currentHash = ctx.drawList().frameHash();
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - _lastWriteTime).count();
    if (_lastWrittenHash != 0 && currentHash == _lastWrittenHash) {
        return;
    }
    if (_lastWrittenHash != 0 && elapsedMs < _minIntervalMs) {
        return;
    }

    UiDebugOptions opts;
    opts.selectedNodeKey = state.selectedNodeKey;
    const std::string snap = UiDebugJson::exportSnapshot(ctx, opts);
    const std::string diff = UiDebugJson::exportDiff(ctx, _session);

    const std::filesystem::path dir(_jsonDir);
    writeTextFileAtomic(dir / "snapshot.json", snap);
    writeTextFileAtomic(dir / "diff.json", diff);
    _lastWrittenHash = currentHash;
    _lastWriteTime = now;
}

void LiveDebugBridge::applyCommandJson(std::string_view body, Context& ctx, DevToolsState& state) {
    const std::string cmd = extractJsonString(body, "cmd");
    if (cmd.empty()) {
        return;
    }

    if (cmd == "inspect") {
        double keyVal = 0.0;
        if (extractJsonDouble(body, "nodeKey", keyVal)) {
            state.selectedNodeKey = static_cast<uint64_t>(keyVal);
            state.followHover = false;
        }
    } else if (cmd == "setScale") {
        double scaleVal = 1.0;
        if (extractJsonDouble(body, "scale", scaleVal)) {
            ctx.setViewportScale(static_cast<float>(scaleVal));
        }
    } else if (cmd == "setScaleMode") {
        const std::string mode = extractJsonString(body, "mode");
        if (mode == "FixedLogical") {
            ctx.setScaleMode(ScaleMode::FixedLogical);
        } else if (mode == "DpiAware") {
            ctx.setScaleMode(ScaleMode::DpiAware);
        } else if (mode == "ReferenceHeight") {
            ctx.setScaleMode(ScaleMode::ReferenceHeight);
        } else if (mode == "ReferenceFit") {
            ctx.setScaleMode(ScaleMode::ReferenceFit);
        }
    } else if (cmd == "setResolution") {
        double wVal = 0.0;
        double hVal = 0.0;
        if (extractJsonDouble(body, "width", wVal) && extractJsonDouble(body, "height", hVal)) {
            state.simulatedWidth = std::max(0, static_cast<int>(wVal));
            state.simulatedHeight = std::max(0, static_cast<int>(hVal));
        }
    } else if (cmd == "setVar") {
        const std::string name = extractJsonString(body, "name");
        const std::string val = extractJsonString(body, "value");
        if (!name.empty() && !val.empty()) {
            ctx.setVar(name, val);
        } else {
            double numVal = 0.0;
            if (!name.empty() && extractJsonDouble(body, "value", numVal)) {
                ctx.setVar(name, static_cast<float>(numVal));
            }
        }
    } else if (cmd == "setTheme") {
        const std::string t = extractJsonString(body, "theme");
        if (t == "Dark") {
            ctx.setTheme(Theme::Dark);
        } else if (t == "Light") {
            ctx.setTheme(Theme::Light);
        } else if (t == "HighContrast") {
            ctx.setTheme(Theme::HighContrast);
        } else if (t == "Midnight") {
            ctx.setTheme(Theme::Midnight);
        } else if (t == "Nord") {
            ctx.setTheme(Theme::Nord);
        }
    } else if (cmd == "showOverlay") {
        bool openVal = false;
        if (extractJsonBool(body, "open", openVal)) {
            state.open = openVal;
        }
    } else if (cmd == "showIssues") {
        bool issuesVal = false;
        if (extractJsonBool(body, "enabled", issuesVal)) {
            state.showIssues = issuesVal;
        }
    } else if (cmd == "scroll") {
        double dyVal = 0.0;
        if (extractJsonDouble(body, "dy", dyVal)) {
            ctx.addScroll(0.0f, static_cast<float>(dyVal));
        }
    }
}

bool LiveDebugBridge::serveHttpClients(Context& ctx, DevToolsState& state) {
    bool commandApplied = false;
    for (int iter = 0; iter < 16; iter++) {
#if defined(_WIN32)
        const std::uintptr_t client = winSock().acceptSocket(_listenSocket, nullptr, nullptr);
        if (client == kInvalidSocketHandle) {
            break;
        }
        unsigned long blocking = 0;
        winSock().ioctlSocket(client, static_cast<long>(0x8004667EUL), &blocking);
#else
        const int clientFd = ::accept(static_cast<int>(_listenSocket), nullptr, nullptr);
        if (clientFd < 0) {
            break;
        }
        const int fdFlags = ::fcntl(clientFd, F_GETFL, 0);
        if (fdFlags >= 0 && (fdFlags & O_NONBLOCK) != 0) {
            ::fcntl(clientFd, F_SETFL, fdFlags & ~O_NONBLOCK);
        }
        const std::uintptr_t client = static_cast<std::uintptr_t>(clientFd);
#endif

        constexpr size_t kMaxHttpRequestBytes = 256u * 1024u;
        std::string req;
        std::array<char, 4096> chunkBuf{};
        size_t expectedTotal = std::string::npos;
        while (req.size() < kMaxHttpRequestBytes) {
#if defined(_WIN32)
            const int recvd = winSock().recvData(client, chunkBuf.data(), static_cast<int>(chunkBuf.size()), 0);
#else
            const int recvd = static_cast<int>(
                ::recv(static_cast<int>(client), chunkBuf.data(), chunkBuf.size(), 0));
#endif
            if (recvd <= 0) {
                break;
            }
            req.append(chunkBuf.data(), static_cast<size_t>(recvd));
            if (expectedTotal == std::string::npos) {
                const size_t headerEnd = req.find("\r\n\r\n");
                if (headerEnd != std::string::npos) {
                    size_t contentLen = 0;
                    const std::string_view headers(req.data(), headerEnd);
                    for (size_t pos = 0; pos < headers.size();) {
                        const size_t lineEnd = headers.find("\r\n", pos);
                        const std::string_view line = headers.substr(
                            pos,
                            lineEnd == std::string_view::npos ? headers.size() - pos : lineEnd - pos);
                        if (line.size() >= 15) {
                            constexpr std::string_view kClName = "content-length:";
                            bool match = true;
                            for (size_t k = 0; k < kClName.size(); k++) {
                                if (std::tolower(static_cast<unsigned char>(line[k])) != kClName[k]) {
                                    match = false;
                                    break;
                                }
                            }
                            if (match) {
                                size_t numStart = kClName.size();
                                while (numStart < line.size() &&
                                    std::isspace(static_cast<unsigned char>(line[numStart]))) {
                                    numStart += 1;
                                }
                                size_t parsedLen = 0;
                                const auto clRes = std::from_chars(
                                    line.data() + numStart,
                                    line.data() + line.size(),
                                    parsedLen);
                                if (clRes.ec == std::errc{}) {
                                    contentLen = std::min(parsedLen, kMaxHttpRequestBytes - (headerEnd + 4));
                                }
                                break;
                            }
                        }
                        if (lineEnd == std::string_view::npos) {
                            break;
                        }
                        pos = lineEnd + 2;
                    }
                    expectedTotal = headerEnd + 4 + contentLen;
                }
            }
            if (expectedTotal != std::string::npos && req.size() >= expectedTotal) {
                break;
            }
        }
        if (!req.empty()) {
            const std::string_view reqView(req);
            const size_t firstSpace = reqView.find(' ');
            const size_t secondSpace = firstSpace != std::string_view::npos
                ? reqView.find(' ', firstSpace + 1)
                : std::string_view::npos;
            const std::string_view method = firstSpace != std::string_view::npos
                ? reqView.substr(0, firstSpace)
                : std::string_view();
            const std::string_view path = (firstSpace != std::string_view::npos &&
                secondSpace != std::string_view::npos)
                ? reqView.substr(firstSpace + 1, secondSpace - firstSpace - 1)
                : std::string_view();

            if (method == "GET" && path == "/health") {
                sendHttpResponse(client, 200, "application/json", "{\"ok\":true,\"schema\":\"holoui.debug.v1\"}");
            } else if (method == "GET" && path == "/snapshot.json") {
                UiDebugOptions opts;
                opts.selectedNodeKey = state.selectedNodeKey;
                const std::string body = UiDebugJson::exportSnapshot(ctx, opts);
                sendHttpResponse(client, 200, "application/json", body);
            } else if (method == "GET" && path == "/diff.json") {
                const std::string body = UiDebugJson::exportDiff(ctx, _session);
                sendHttpResponse(client, 200, "application/json", body);
            } else if (method == "GET" && path == "/anomalies.json") {
                const std::string body = UiDebugJson::exportAnomaliesOnly(ctx);
                sendHttpResponse(client, 200, "application/json", body);
            } else if (method == "GET" && path == "/frame.ppm") {
                std::vector<uint8_t> rgba;
                int w = 0;
                int h = 0;
                if (_frameCapture && _frameCapture(rgba, w, h) && w > 0 && h > 0 &&
                    rgba.size() >= static_cast<size_t>(w) * static_cast<size_t>(h) * 4u) {
                    std::string ppm;
                    char hdr[48];
                    const int hdrLen = std::snprintf(hdr, sizeof(hdr), "P6\n%d %d\n255\n", w, h);
                    ppm.reserve(static_cast<size_t>(hdrLen) + static_cast<size_t>(w) * static_cast<size_t>(h) * 3u);
                    ppm.append(hdr, static_cast<size_t>(hdrLen));
                    const size_t pixelCount = static_cast<size_t>(w) * static_cast<size_t>(h);
                    for (size_t p = 0; p < pixelCount; p++) {
                        ppm.push_back(static_cast<char>(rgba[p * 4u + 0u]));
                        ppm.push_back(static_cast<char>(rgba[p * 4u + 1u]));
                        ppm.push_back(static_cast<char>(rgba[p * 4u + 2u]));
                    }
                    sendHttpResponse(client, 200, "image/x-portable-pixmap", ppm);
                } else {
                    sendHttpResponse(client, 404, "application/json", "{\"error\":\"no_frame_capture\"}");
                }
            } else if (method == "POST" && path == "/command") {
                const size_t bodyPos = reqView.find("\r\n\r\n");
                const std::string_view body = bodyPos != std::string_view::npos
                    ? reqView.substr(bodyPos + 4)
                    : std::string_view();
                applyCommandJson(body, ctx, state);
                commandApplied = true;
                sendHttpResponse(client, 200, "application/json", "{\"applied\":true}");
            } else {
                sendHttpResponse(client, 404, "application/json", "{\"error\":\"not_found\"}");
            }
        }

#if defined(_WIN32)
        winSock().closeSocket(client);
#else
        ::close(static_cast<int>(client));
#endif
    }
    return commandApplied;
}
}
