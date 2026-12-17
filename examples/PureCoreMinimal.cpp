#include "Core/Holo.h"

#include <cstring>

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        if (std::strcmp(argv[i], "--smoke-test") == 0) {
            break;
        }
    }

    holo::Context ui;
    ui.beginFrame(1280.0f, 720.0f, 100.0f, 100.0f, false);
    holo::window(
        "Pure Core Frame",
        holo::style().padding(16.0f).gap(8.0f).background("#161822").radius(12.0f));
    holo::text("Zero Graphics API dependencies linked.");
    holo::button("Action");
    holo::end();
    ui.endFrame();

    holo::RenderPlan plan;
    holo::RenderPlannerOptions options;
    holo::RenderPlanner::build(ui.drawList(), ui.fontAtlas(), ui.viewportSize(), options, plan);

    if (plan.steps.empty() ||
        plan.uiVertices.empty() ||
        plan.uiIndices.empty() ||
        plan.geometryHash == 0 ||
        holo::shader::uiHlslSource().empty() ||
        holo::shader::effectHlslSource().empty()) {
        return 1;
    }

    return 0;
}
