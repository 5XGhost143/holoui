#pragma once

#include "Drawing/Color.h"
#include "Drawing/DrawList.h"
#include "Geometry/Rect.h"
#include "Geometry/Transform2D.h"
#include "Icons/SvgPath.h"

#include <string_view>
#include <vector>

namespace holo {
struct SvgShape {
    std::vector<SvgSubpath> subpaths;
    Color fillColor = Color(0.0f, 0.0f, 0.0f, 1.0f);
    bool hasFill = true;
    Color strokeColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
    bool hasStroke = false;
    float strokeWidth = 1.0f;
    float opacity = 1.0f;
    Transform2D transform;
};

struct SvgDocumentData {
    float viewBoxX = 0.0f;
    float viewBoxY = 0.0f;
    float viewBoxWidth = 24.0f;
    float viewBoxHeight = 24.0f;
    std::vector<SvgShape> shapes;

    bool isValid() const {
        return viewBoxWidth > 0.0f && viewBoxHeight > 0.0f && !shapes.empty();
    }
};

class SvgDocument {
public:
    static SvgDocumentData parse(std::string_view svgXml);
    static SvgDocumentData parseFile(std::string_view filePath);
    static void draw(
        DrawList& drawList,
        const SvgDocumentData& doc,
        const Rect& targetBounds,
        const Color& tint = Color(1.0f, 1.0f, 1.0f, 1.0f),
        float globalOpacity = 1.0f);
};
}
