#include "Icons/SvgDocument.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <string>

namespace holo {
namespace {
constexpr float kSvgDocPi = 3.14159265358979323846f;
constexpr int kEllipseSteps = 24;

struct SvgPaintState {
    Color fill = Color(0.0f, 0.0f, 0.0f, 1.0f);
    bool hasFill = true;
    Color stroke = Color(0.0f, 0.0f, 0.0f, 0.0f);
    bool hasStroke = false;
    float strokeWidth = 1.0f;
    float opacity = 1.0f;
    float fillOpacity = 1.0f;
    float strokeOpacity = 1.0f;
    Transform2D transform;
};

std::string trimView(std::string_view s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) {
        a += 1;
    }
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) {
        b -= 1;
    }
    return std::string(s.substr(a, b - a));
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (size_t i = 0; i < a.size(); i++) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

float parseSvgNumber(std::string_view str, float fallback = 0.0f) {
    if (str.empty()) {
        return fallback;
    }
    const std::string copy = trimView(str);
    char* endPtr = nullptr;
    const float val = std::strtof(copy.c_str(), &endPtr);
    return endPtr != copy.c_str() ? val : fallback;
}

bool parseSvgColor(std::string_view raw, Color& outColor, bool& outPresent) {
    const std::string val = trimView(raw);
    if (val.empty() || equalsIgnoreCase(val, "none") || equalsIgnoreCase(val, "transparent")) {
        outPresent = false;
        outColor = Color(0.0f, 0.0f, 0.0f, 0.0f);
        return true;
    }
    if (val[0] == '#') {
        outPresent = true;
        outColor = Color::fromHex(val);
        return true;
    }
    if (equalsIgnoreCase(val, "white")) {
        outPresent = true;
        outColor = Color(1.0f, 1.0f, 1.0f, 1.0f);
        return true;
    }
    if (equalsIgnoreCase(val, "black")) {
        outPresent = true;
        outColor = Color(0.0f, 0.0f, 0.0f, 1.0f);
        return true;
    }
    if (equalsIgnoreCase(val, "red")) {
        outPresent = true;
        outColor = Color(1.0f, 0.0f, 0.0f, 1.0f);
        return true;
    }
    if (equalsIgnoreCase(val, "green")) {
        outPresent = true;
        outColor = Color(0.0f, 0.5f, 0.0f, 1.0f);
        return true;
    }
    if (equalsIgnoreCase(val, "blue")) {
        outPresent = true;
        outColor = Color(0.0f, 0.0f, 1.0f, 1.0f);
        return true;
    }
    if (equalsIgnoreCase(val, "gray") || equalsIgnoreCase(val, "grey")) {
        outPresent = true;
        outColor = Color(0.5f, 0.5f, 0.5f, 1.0f);
        return true;
    }
    if (val.rfind("rgb(", 0) == 0 || val.rfind("rgba(", 0) == 0) {
        const size_t lParen = val.find('(');
        const size_t rParen = val.rfind(')');
        if (lParen != std::string::npos && rParen != std::string::npos && rParen > lParen) {
            std::vector<float> nums;
            size_t pos = lParen + 1;
            while (pos < rParen) {
                while (pos < rParen && (val[pos] == ',' || val[pos] == ' ')) {
                    pos += 1;
                }
                char* endPtr = nullptr;
                const float n = std::strtof(val.c_str() + pos, &endPtr);
                if (endPtr == val.c_str() + pos) {
                    break;
                }
                nums.push_back(n);
                pos = static_cast<size_t>(endPtr - val.c_str());
            }
            if (nums.size() >= 3u) {
                const float alpha = nums.size() >= 4u ? std::clamp(nums[3], 0.0f, 1.0f) : 1.0f;
                outPresent = true;
                outColor = Color(
                    std::clamp(nums[0] / 255.0f, 0.0f, 1.0f),
                    std::clamp(nums[1] / 255.0f, 0.0f, 1.0f),
                    std::clamp(nums[2] / 255.0f, 0.0f, 1.0f),
                    alpha);
                return true;
            }
        }
    }
    outPresent = true;
    outColor = Color::fromHex(val);
    return true;
}

Transform2D parseTransformAttr(std::string_view attrVal) {
    Transform2D combined = Transform2D::identity();
    size_t pos = 0;
    while (pos < attrVal.size()) {
        while (pos < attrVal.size() && std::isspace(static_cast<unsigned char>(attrVal[pos]))) {
            pos += 1;
        }
        const size_t paren = attrVal.find('(', pos);
        if (paren == std::string_view::npos) {
            break;
        }
        const size_t close = attrVal.find(')', paren);
        if (close == std::string_view::npos) {
            break;
        }
        const std::string fnName = trimView(attrVal.substr(pos, paren - pos));
        const std::string_view argStr = attrVal.substr(paren + 1, close - paren - 1);
        std::vector<float> args;
        size_t ap = 0;
        while (ap < argStr.size()) {
            while (ap < argStr.size() &&
                (argStr[ap] == ',' || std::isspace(static_cast<unsigned char>(argStr[ap])))) {
                ap += 1;
            }
            if (ap >= argStr.size()) {
                break;
            }
            const std::string slice(argStr.substr(ap));
            char* endPtr = nullptr;
            const float v = std::strtof(slice.c_str(), &endPtr);
            if (endPtr == slice.c_str()) {
                break;
            }
            args.push_back(v);
            ap += static_cast<size_t>(endPtr - slice.c_str());
        }

        Transform2D step = Transform2D::identity();
        if (fnName == "translate" && !args.empty()) {
            step.tx = args[0];
            step.ty = args.size() > 1 ? args[1] : 0.0f;
        } else if (fnName == "scale" && !args.empty()) {
            step.m00 = args[0];
            step.m11 = args.size() > 1 ? args[1] : args[0];
        } else if (fnName == "rotate" && !args.empty()) {
            const Vec2 pivot = args.size() >= 3u ? Vec2(args[1], args[2]) : Vec2(0.0f, 0.0f);
            step = Transform2D::fromTRS(pivot, Vec2(0.0f, 0.0f), Vec2(1.0f, 1.0f), args[0]);
        } else if (fnName == "matrix" && args.size() >= 6u) {
            step.m00 = args[0];
            step.m10 = args[1];
            step.m01 = args[2];
            step.m11 = args[3];
            step.tx = args[4];
            step.ty = args[5];
        }
        combined = combined.then(step);
        pos = close + 1;
    }
    return combined;
}

std::vector<Vec2> parsePointList(std::string_view ptsStr) {
    std::vector<Vec2> pts;
    std::vector<float> nums;
    size_t pos = 0;
    while (pos < ptsStr.size()) {
        while (pos < ptsStr.size() &&
            (ptsStr[pos] == ',' || std::isspace(static_cast<unsigned char>(ptsStr[pos])))) {
            pos += 1;
        }
        if (pos >= ptsStr.size()) {
            break;
        }
        const std::string slice(ptsStr.substr(pos));
        char* endPtr = nullptr;
        const float v = std::strtof(slice.c_str(), &endPtr);
        if (endPtr == slice.c_str()) {
            break;
        }
        nums.push_back(v);
        pos += static_cast<size_t>(endPtr - slice.c_str());
    }
    for (size_t i = 0; i + 1 < nums.size(); i += 2) {
        pts.emplace_back(nums[i], nums[i + 1]);
    }
    return pts;
}

struct XmlAttr {
    std::string name;
    std::string value;
};

std::string findAttr(const std::vector<XmlAttr>& attrs, std::string_view key) {
    for (const XmlAttr& attr : attrs) {
        if (attr.name == key) {
            return attr.value;
        }
    }
    return std::string();
}

void applyPaintAttrs(const std::vector<XmlAttr>& attrs, SvgPaintState& state) {
    const auto applyPair = [&](std::string_view k, std::string_view v) {
        if (k == "fill") {
            parseSvgColor(v, state.fill, state.hasFill);
        } else if (k == "stroke") {
            parseSvgColor(v, state.stroke, state.hasStroke);
        } else if (k == "stroke-width") {
            state.strokeWidth = std::max(0.1f, parseSvgNumber(v, state.strokeWidth));
        } else if (k == "opacity") {
            state.opacity *= std::clamp(parseSvgNumber(v, 1.0f), 0.0f, 1.0f);
        } else if (k == "fill-opacity") {
            state.fillOpacity *= std::clamp(parseSvgNumber(v, 1.0f), 0.0f, 1.0f);
        } else if (k == "stroke-opacity") {
            state.strokeOpacity *= std::clamp(parseSvgNumber(v, 1.0f), 0.0f, 1.0f);
        } else if (k == "transform") {
            state.transform = state.transform.then(parseTransformAttr(v));
        }
    };

    for (const XmlAttr& attr : attrs) {
        if (attr.name == "style") {
            size_t pos = 0;
            while (pos < attr.value.size()) {
                size_t semi = attr.value.find(';', pos);
                if (semi == std::string::npos) {
                    semi = attr.value.size();
                }
                const std::string_view decl(attr.value.data() + pos, semi - pos);
                const size_t colon = decl.find(':');
                if (colon != std::string_view::npos) {
                    applyPair(trimView(decl.substr(0, colon)), trimView(decl.substr(colon + 1)));
                }
                pos = semi + 1;
            }
        } else {
            applyPair(attr.name, attr.value);
        }
    }
}

void addShapeFromSubpaths(
    std::vector<SvgSubpath> subpaths,
    const SvgPaintState& st,
    SvgDocumentData& outDoc) {
    if (subpaths.empty() || (!st.hasFill && !st.hasStroke)) {
        return;
    }
    SvgShape shape;
    shape.subpaths = std::move(subpaths);
    shape.fillColor = st.fill.withOpacity(st.fillOpacity * st.opacity);
    shape.hasFill = st.hasFill && shape.fillColor.a > 0.0f;
    shape.strokeColor = st.stroke.withOpacity(st.strokeOpacity * st.opacity);
    shape.hasStroke = st.hasStroke && shape.strokeColor.a > 0.0f;
    shape.strokeWidth = st.strokeWidth;
    shape.opacity = st.opacity;
    shape.transform = st.transform;
    if (shape.hasFill || shape.hasStroke) {
        outDoc.shapes.push_back(std::move(shape));
    }
}
}

SvgDocumentData SvgDocument::parse(std::string_view svgXml) {
    SvgDocumentData doc;
    if (svgXml.empty()) {
        return doc;
    }

    std::vector<SvgPaintState> stateStack;
    stateStack.push_back(SvgPaintState{});

    size_t pos = 0;
    while (pos < svgXml.size()) {
        const size_t lt = svgXml.find('<', pos);
        if (lt == std::string_view::npos) {
            break;
        }
        pos = lt + 1;
        if (pos >= svgXml.size()) {
            break;
        }
        if (svgXml[pos] == '?' || svgXml[pos] == '!') {
            const size_t gt = svgXml.find('>', pos);
            pos = (gt == std::string_view::npos) ? svgXml.size() : (gt + 1);
            continue;
        }
        if (svgXml[pos] == '/') {
            const size_t gt = svgXml.find('>', pos);
            pos = (gt == std::string_view::npos) ? svgXml.size() : (gt + 1);
            if (stateStack.size() > 1u) {
                stateStack.pop_back();
            }
            continue;
        }

        size_t nameEnd = pos;
        while (nameEnd < svgXml.size() &&
            !std::isspace(static_cast<unsigned char>(svgXml[nameEnd])) &&
            svgXml[nameEnd] != '>' &&
            svgXml[nameEnd] != '/') {
            nameEnd += 1;
        }
        const std::string tagName(svgXml.substr(pos, nameEnd - pos));
        pos = nameEnd;

        std::vector<XmlAttr> attrs;
        bool selfClosing = false;
        while (pos < svgXml.size()) {
            while (pos < svgXml.size() && std::isspace(static_cast<unsigned char>(svgXml[pos]))) {
                pos += 1;
            }
            if (pos >= svgXml.size()) {
                break;
            }
            if (svgXml[pos] == '/') {
                selfClosing = true;
                pos += 1;
                continue;
            }
            if (svgXml[pos] == '>') {
                pos += 1;
                break;
            }
            size_t attrEnd = pos;
            while (attrEnd < svgXml.size() &&
                svgXml[attrEnd] != '=' &&
                svgXml[attrEnd] != '>' &&
                !std::isspace(static_cast<unsigned char>(svgXml[attrEnd]))) {
                attrEnd += 1;
            }
            std::string attrName(svgXml.substr(pos, attrEnd - pos));
            pos = attrEnd;
            while (pos < svgXml.size() && std::isspace(static_cast<unsigned char>(svgXml[pos]))) {
                pos += 1;
            }
            std::string attrValue;
            if (pos < svgXml.size() && svgXml[pos] == '=') {
                pos += 1;
                while (pos < svgXml.size() && std::isspace(static_cast<unsigned char>(svgXml[pos]))) {
                    pos += 1;
                }
                if (pos < svgXml.size() && (svgXml[pos] == '"' || svgXml[pos] == '\'')) {
                    const char quote = svgXml[pos++];
                    const size_t valEnd = svgXml.find(quote, pos);
                    if (valEnd != std::string_view::npos) {
                        attrValue.assign(svgXml.substr(pos, valEnd - pos));
                        pos = valEnd + 1;
                    } else {
                        pos = svgXml.size();
                    }
                }
            }
            if (!attrName.empty()) {
                attrs.push_back(XmlAttr{std::move(attrName), std::move(attrValue)});
            }
        }

        SvgPaintState curState = stateStack.back();
        applyPaintAttrs(attrs, curState);

        if (tagName == "svg") {
            const std::string vb = findAttr(attrs, "viewBox");
            if (!vb.empty()) {
                std::vector<float> nums;
                size_t vp = 0;
                while (vp < vb.size()) {
                    while (vp < vb.size() && (vb[vp] == ',' || std::isspace(static_cast<unsigned char>(vb[vp])))) {
                        vp += 1;
                    }
                    if (vp >= vb.size()) {
                        break;
                    }
                    char* endPtr = nullptr;
                    const float n = std::strtof(vb.c_str() + vp, &endPtr);
                    if (endPtr == vb.c_str() + vp) {
                        break;
                    }
                    nums.push_back(n);
                    vp = static_cast<size_t>(endPtr - vb.c_str());
                }
                if (nums.size() >= 4u) {
                    doc.viewBoxX = nums[0];
                    doc.viewBoxY = nums[1];
                    doc.viewBoxWidth = std::max(1.0f, nums[2]);
                    doc.viewBoxHeight = std::max(1.0f, nums[3]);
                }
            } else {
                const float w = parseSvgNumber(findAttr(attrs, "width"), 0.0f);
                const float h = parseSvgNumber(findAttr(attrs, "height"), 0.0f);
                if (w > 0.0f && h > 0.0f) {
                    doc.viewBoxWidth = w;
                    doc.viewBoxHeight = h;
                }
            }
        } else if (tagName == "path") {
            const std::string d = findAttr(attrs, "d");
            if (!d.empty()) {
                addShapeFromSubpaths(SvgPath::parse(d), curState, doc);
            }
        } else if (tagName == "rect") {
            const float rx = parseSvgNumber(findAttr(attrs, "x"), 0.0f);
            const float ry = parseSvgNumber(findAttr(attrs, "y"), 0.0f);
            const float rw = parseSvgNumber(findAttr(attrs, "width"), 0.0f);
            const float rh = parseSvgNumber(findAttr(attrs, "height"), 0.0f);
            if (rw > 0.0f && rh > 0.0f) {
                SvgSubpath sub;
                sub.points = {
                    Vec2(rx, ry),
                    Vec2(rx + rw, ry),
                    Vec2(rx + rw, ry + rh),
                    Vec2(rx, ry + rh)
                };
                sub.closed = true;
                addShapeFromSubpaths({std::move(sub)}, curState, doc);
            }
        } else if (tagName == "circle" || tagName == "ellipse") {
            const float cx = parseSvgNumber(findAttr(attrs, "cx"), 0.0f);
            const float cy = parseSvgNumber(findAttr(attrs, "cy"), 0.0f);
            const float rx = tagName == "circle"
                ? parseSvgNumber(findAttr(attrs, "r"), 0.0f)
                : parseSvgNumber(findAttr(attrs, "rx"), 0.0f);
            const float ry = tagName == "circle"
                ? rx
                : parseSvgNumber(findAttr(attrs, "ry"), 0.0f);
            if (rx > 0.0f && ry > 0.0f) {
                SvgSubpath sub;
                sub.closed = true;
                sub.points.reserve(static_cast<size_t>(kEllipseSteps));
                for (int i = 0; i < kEllipseSteps; i++) {
                    const float theta = (2.0f * kSvgDocPi * static_cast<float>(i)) /
                        static_cast<float>(kEllipseSteps);
                    sub.points.emplace_back(cx + rx * std::cos(theta), cy + ry * std::sin(theta));
                }
                addShapeFromSubpaths({std::move(sub)}, curState, doc);
            }
        } else if (tagName == "line") {
            const float x1 = parseSvgNumber(findAttr(attrs, "x1"), 0.0f);
            const float y1 = parseSvgNumber(findAttr(attrs, "y1"), 0.0f);
            const float x2 = parseSvgNumber(findAttr(attrs, "x2"), 0.0f);
            const float y2 = parseSvgNumber(findAttr(attrs, "y2"), 0.0f);
            SvgSubpath sub;
            sub.points = {Vec2(x1, y1), Vec2(x2, y2)};
            sub.closed = false;
            SvgPaintState lineState = curState;
            lineState.hasFill = false;
            addShapeFromSubpaths({std::move(sub)}, lineState, doc);
        } else if (tagName == "polyline" || tagName == "polygon") {
            std::vector<Vec2> pts = parsePointList(findAttr(attrs, "points"));
            if (pts.size() >= 2u) {
                SvgSubpath sub;
                sub.points = std::move(pts);
                sub.closed = (tagName == "polygon");
                if (tagName == "polyline") {
                    SvgPaintState lineState = curState;
                    lineState.hasFill = false;
                    addShapeFromSubpaths({std::move(sub)}, lineState, doc);
                } else {
                    addShapeFromSubpaths({std::move(sub)}, curState, doc);
                }
            }
        }

        if (!selfClosing) {
            stateStack.push_back(std::move(curState));
        }
    }

    return doc;
}

SvgDocumentData SvgDocument::parseFile(std::string_view filePath) {
    if (filePath.empty()) {
        return {};
    }
    const std::string pathCopy(filePath);
    std::ifstream in(pathCopy, std::ios::binary | std::ios::ate);
    if (!in.is_open()) {
        return {};
    }
    const std::streamsize size = in.tellg();
    if (size <= 0) {
        return {};
    }
    in.seekg(0, std::ios::beg);
    std::string xml(static_cast<size_t>(size), '\0');
    if (!in.read(xml.data(), size)) {
        return {};
    }
    return parse(xml);
}

void SvgDocument::draw(
    DrawList& drawList,
    const SvgDocumentData& doc,
    const Rect& targetBounds,
    const Color& tint,
    float globalOpacity) {
    if (!doc.isValid() || targetBounds.isEmpty() || globalOpacity <= 0.0f) {
        return;
    }

    const float scaleX = targetBounds.width / doc.viewBoxWidth;
    const float scaleY = targetBounds.height / doc.viewBoxHeight;
    const float uniformScale = std::min(scaleX, scaleY);
    std::vector<Vec2> mapped;

    for (const SvgShape& shape : doc.shapes) {
        const Color fillCol = Color(
            shape.fillColor.r * tint.r,
            shape.fillColor.g * tint.g,
            shape.fillColor.b * tint.b,
            shape.fillColor.a * tint.a * globalOpacity);
        const Color strokeCol = Color(
            shape.strokeColor.r * tint.r,
            shape.strokeColor.g * tint.g,
            shape.strokeColor.b * tint.b,
            shape.strokeColor.a * tint.a * globalOpacity);
        const float strokePx = std::max(1.0f, shape.strokeWidth * uniformScale);

        for (const SvgSubpath& sub : shape.subpaths) {
            if (sub.points.empty()) {
                continue;
            }
            mapped.clear();
            mapped.reserve(sub.points.size());
            for (const Vec2& p : sub.points) {
                const Vec2 tp = shape.transform.apply(p);
                mapped.emplace_back(
                    targetBounds.x + (tp.x - doc.viewBoxX) * scaleX,
                    targetBounds.y + (tp.y - doc.viewBoxY) * scaleY);
            }
            if (shape.hasFill && fillCol.a > 0.0f && mapped.size() >= 3u) {
                drawList.addPolygonFill(mapped, fillCol);
            }
            if (shape.hasStroke && strokeCol.a > 0.0f && mapped.size() >= 2u) {
                drawList.addPolyline(mapped, strokePx, strokeCol, sub.closed);
            }
        }
    }
}
}
