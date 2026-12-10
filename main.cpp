#include "Core/Holo.h"

#include <iostream>

int main() {
    holo::Context ui;
    ui.beginFrame(1280.0f, 720.0f, 240.0f, 160.0f, false);
    ui.drawList().addFilledRect(holo::Rect(40.0f, 40.0f, 320.0f, 180.0f), holo::Color::fromHex("#1e1e2e"));
    ui.drawList().addFilledRect(holo::Rect(60.0f, 60.0f, 160.0f, 44.0f), holo::Color::fromHex("#4a8cff"));
    ui.endFrame();

    const holo::DrawList& list = ui.drawList();
    std::cout << "HoloUI Phase 1 ready - vertices: " << list.vertices().size()
              << ", indices: " << list.indices().size()
              << ", commands: " << list.commands().size() << "\n";
    return 0;
}
