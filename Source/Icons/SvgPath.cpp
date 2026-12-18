#include "Icons/SvgPath.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdlib>

namespace holo {
namespace {
constexpr float kSvgPi = 3.14159265358979323846f;
constexpr int kCurveSteps = 10;

class PathReader {
public:
    explicit PathReader(std::string_view src)
        : _src(src) {
    }

    void skipSeparators() {
        while (_pos < _src.size()) {
            const char ch = _src[_pos];
            if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == ',') {
                _pos += 1;
            } else {
                break;
            }
        }
    }

    bool atEnd() {
        skipSeparators();
        return _pos >= _src.size();
    }

    bool hasNumber() {
        skipSeparators();
        if (_pos >= _src.size()) {
            return false;
        }
        const char ch = _src[_pos];
        return std::isdigit(static_cast<unsigned char>(ch)) || ch == '-' || ch == '+' || ch == '.';
    }

    char nextCommand() {
        skipSeparators();
        if (_pos < _src.size() && std::isalpha(static_cast<unsigned char>(_src[_pos]))) {
            return _src[_pos++];
        }
        return '\0';
    }

    bool readFloat(float& outVal) {
        skipSeparators();
        if (_pos >= _src.size()) {
            return false;
        }
        const char* start = _src.data() + _pos;
        const char* end = _src.data() + _src.size();
        const char* parseStart = start;
        if (*parseStart == '+' && parseStart + 1 < end &&
            (std::isdigit(static_cast<unsigned char>(parseStart[1])) || parseStart[1] == '.')) {
            parseStart += 1;
        }
        const std::from_chars_result res = std::from_chars(parseStart, end, outVal);
        if (res.ec != std::errc{} || res.ptr == parseStart) {
            return false;
        }
        _pos = static_cast<size_t>(res.ptr - _src.data());
        return true;
    }

    bool readFlag(bool& outFlag) {
        skipSeparators();
        if (_pos >= _src.size()) {
            return false;
        }
        const char ch = _src[_pos];
        if (ch == '0' || ch == '1') {
            outFlag = (ch == '1');
            _pos += 1;
            return true;
        }
        return false;
    }

private:
    std::string_view _src;
    size_t _pos = 0;
};

void appendCubicBezier(
    std::vector<Vec2>& pts,
    const Vec2& p0,
    const Vec2& p1,
    const Vec2& p2,
    const Vec2& p3) {
    for (int i = 1; i <= kCurveSteps; i++) {
        const float t = static_cast<float>(i) / static_cast<float>(kCurveSteps);
        const float u = 1.0f - t;
        const float u2 = u * u;
        const float t2 = t * t;
        const Vec2 pt = p0 * (u2 * u) + p1 * (3.0f * u2 * t) + p2 * (3.0f * u * t2) + p3 * (t2 * t);
        pts.push_back(pt);
    }
}

void appendQuadBezier(
    std::vector<Vec2>& pts,
    const Vec2& p0,
    const Vec2& p1,
    const Vec2& p2) {
    for (int i = 1; i <= kCurveSteps; i++) {
        const float t = static_cast<float>(i) / static_cast<float>(kCurveSteps);
        const float u = 1.0f - t;
        const Vec2 pt = p0 * (u * u) + p1 * (2.0f * u * t) + p2 * (t * t);
        pts.push_back(pt);
    }
}

void appendSvgArc(
    std::vector<Vec2>& pts,
    const Vec2& p0,
    float rxIn,
    float ryIn,
    float xAxisRotDeg,
    bool largeArc,
    bool sweep,
    const Vec2& p1) {
    if (std::fabs(p0.x - p1.x) < 0.001f && std::fabs(p0.y - p1.y) < 0.001f) {
        return;
    }
    float rx = std::fabs(rxIn);
    float ry = std::fabs(ryIn);
    if (rx < 0.001f || ry < 0.001f) {
        pts.push_back(p1);
        return;
    }

    const float phi = xAxisRotDeg * (kSvgPi / 180.0f);
    const float cosPhi = std::cos(phi);
    const float sinPhi = std::sin(phi);
    const float dx2 = (p0.x - p1.x) * 0.5f;
    const float dy2 = (p0.y - p1.y) * 0.5f;
    const float x1p = cosPhi * dx2 + sinPhi * dy2;
    const float y1p = -sinPhi * dx2 + cosPhi * dy2;

    float rx2 = rx * rx;
    float ry2 = ry * ry;
    const float x1p2 = x1p * x1p;
    const float y1p2 = y1p * y1p;
    const float lambda = x1p2 / rx2 + y1p2 / ry2;
    if (lambda > 1.0f) {
        const float scale = std::sqrt(lambda);
        rx *= scale;
        ry *= scale;
        rx2 = rx * rx;
        ry2 = ry * ry;
    }

    const float num = std::max(0.0f, rx2 * ry2 - rx2 * y1p2 - ry2 * x1p2);
    const float den = rx2 * y1p2 + ry2 * x1p2;
    const float factor = den > 0.00001f ? std::sqrt(num / den) : 0.0f;
    const float sign = (largeArc == sweep) ? -1.0f : 1.0f;
    const float cxp = sign * factor * ((rx * y1p) / ry);
    const float cyp = sign * factor * (-(ry * x1p) / rx);

    const float cx = cosPhi * cxp - sinPhi * cyp + (p0.x + p1.x) * 0.5f;
    const float cy = sinPhi * cxp + cosPhi * cyp + (p0.y + p1.y) * 0.5f;

    auto vecAngle = [](float ux, float uy, float vx, float vy) -> float {
        const float dot = ux * vx + uy * vy;
        const float len = std::sqrt((ux * ux + uy * uy) * (vx * vx + vy * vy));
        if (len < 0.00001f) {
            return 0.0f;
        }
        float ang = std::acos(std::clamp(dot / len, -1.0f, 1.0f));
        if (ux * vy - uy * vx < 0.0f) {
            ang = -ang;
        }
        return ang;
    };

    const float vx0 = (x1p - cxp) / rx;
    const float vy0 = (y1p - cyp) / ry;
    const float vx1 = (-x1p - cxp) / rx;
    const float vy1 = (-y1p - cyp) / ry;

    const float theta1 = vecAngle(1.0f, 0.0f, vx0, vy0);
    float dTheta = vecAngle(vx0, vy0, vx1, vy1);
    if (!sweep && dTheta > 0.0f) {
        dTheta -= kSvgPi * 2.0f;
    } else if (sweep && dTheta < 0.0f) {
        dTheta += kSvgPi * 2.0f;
    }

    const int steps = std::max(6, static_cast<int>(std::ceil(std::fabs(dTheta) / (kSvgPi / 10.0f))));
    for (int i = 1; i <= steps; i++) {
        const float t = theta1 + dTheta * (static_cast<float>(i) / static_cast<float>(steps));
        const float x = rx * std::cos(t);
        const float y = ry * std::sin(t);
        pts.emplace_back(cx + cosPhi * x - sinPhi * y, cy + sinPhi * x + cosPhi * y);
    }
}
}

std::vector<SvgSubpath> SvgPath::parse(std::string_view pathData) {
    std::vector<SvgSubpath> result;
    PathReader reader(pathData);

    Vec2 curr(0.0f, 0.0f);
    Vec2 startPt(0.0f, 0.0f);
    Vec2 lastCtrl(0.0f, 0.0f);
    char prevCmd = '\0';
    char cmd = '\0';

    while (!reader.atEnd()) {
        if (char next = reader.nextCommand(); next != '\0') {
            cmd = next;
        } else if (cmd == '\0') {
            break;
        }

        const bool isRel = std::islower(static_cast<unsigned char>(cmd)) != 0;
        const char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(cmd)));

        if (upper == 'Z') {
            if (!result.empty()) {
                result.back().closed = true;
            }
            curr = startPt;
            prevCmd = upper;
            cmd = '\0';
            continue;
        }

        if (upper == 'M') {
            float x = 0.0f;
            float y = 0.0f;
            if (!reader.readFloat(x) || !reader.readFloat(y)) {
                break;
            }
            curr = isRel ? (curr + Vec2(x, y)) : Vec2(x, y);
            startPt = curr;
            result.push_back(SvgSubpath{{curr}, false});
            prevCmd = 'M';
            cmd = isRel ? 'l' : 'L';
            continue;
        }

        if (result.empty()) {
            result.push_back(SvgSubpath{{curr}, false});
        }
        SvgSubpath& sub = result.back();

        if (upper == 'L') {
            float x = 0.0f;
            float y = 0.0f;
            if (!reader.readFloat(x) || !reader.readFloat(y)) {
                break;
            }
            curr = isRel ? (curr + Vec2(x, y)) : Vec2(x, y);
            sub.points.push_back(curr);
            prevCmd = 'L';
        } else if (upper == 'H') {
            float x = 0.0f;
            if (!reader.readFloat(x)) {
                break;
            }
            curr.x = isRel ? (curr.x + x) : x;
            sub.points.push_back(curr);
            prevCmd = 'H';
        } else if (upper == 'V') {
            float y = 0.0f;
            if (!reader.readFloat(y)) {
                break;
            }
            curr.y = isRel ? (curr.y + y) : y;
            sub.points.push_back(curr);
            prevCmd = 'V';
        } else if (upper == 'C') {
            float x1 = 0.0f, y1 = 0.0f, x2 = 0.0f, y2 = 0.0f, x = 0.0f, y = 0.0f;
            if (!reader.readFloat(x1) || !reader.readFloat(y1) ||
                !reader.readFloat(x2) || !reader.readFloat(y2) ||
                !reader.readFloat(x) || !reader.readFloat(y)) {
                break;
            }
            const Vec2 p1 = isRel ? (curr + Vec2(x1, y1)) : Vec2(x1, y1);
            const Vec2 p2 = isRel ? (curr + Vec2(x2, y2)) : Vec2(x2, y2);
            const Vec2 p3 = isRel ? (curr + Vec2(x, y)) : Vec2(x, y);
            appendCubicBezier(sub.points, curr, p1, p2, p3);
            lastCtrl = p2;
            curr = p3;
            prevCmd = 'C';
        } else if (upper == 'S') {
            float x2 = 0.0f, y2 = 0.0f, x = 0.0f, y = 0.0f;
            if (!reader.readFloat(x2) || !reader.readFloat(y2) ||
                !reader.readFloat(x) || !reader.readFloat(y)) {
                break;
            }
            const Vec2 p1 = (prevCmd == 'C' || prevCmd == 'S') ? (curr * 2.0f - lastCtrl) : curr;
            const Vec2 p2 = isRel ? (curr + Vec2(x2, y2)) : Vec2(x2, y2);
            const Vec2 p3 = isRel ? (curr + Vec2(x, y)) : Vec2(x, y);
            appendCubicBezier(sub.points, curr, p1, p2, p3);
            lastCtrl = p2;
            curr = p3;
            prevCmd = 'S';
        } else if (upper == 'Q') {
            float x1 = 0.0f, y1 = 0.0f, x = 0.0f, y = 0.0f;
            if (!reader.readFloat(x1) || !reader.readFloat(y1) ||
                !reader.readFloat(x) || !reader.readFloat(y)) {
                break;
            }
            const Vec2 p1 = isRel ? (curr + Vec2(x1, y1)) : Vec2(x1, y1);
            const Vec2 p2 = isRel ? (curr + Vec2(x, y)) : Vec2(x, y);
            appendQuadBezier(sub.points, curr, p1, p2);
            lastCtrl = p1;
            curr = p2;
            prevCmd = 'Q';
        } else if (upper == 'T') {
            float x = 0.0f, y = 0.0f;
            if (!reader.readFloat(x) || !reader.readFloat(y)) {
                break;
            }
            const Vec2 p1 = (prevCmd == 'Q' || prevCmd == 'T') ? (curr * 2.0f - lastCtrl) : curr;
            const Vec2 p2 = isRel ? (curr + Vec2(x, y)) : Vec2(x, y);
            appendQuadBezier(sub.points, curr, p1, p2);
            lastCtrl = p1;
            curr = p2;
            prevCmd = 'T';
        } else if (upper == 'A') {
            float rx = 0.0f, ry = 0.0f, rot = 0.0f, x = 0.0f, y = 0.0f;
            bool largeArc = false;
            bool sweep = false;
            if (!reader.readFloat(rx) || !reader.readFloat(ry) || !reader.readFloat(rot) ||
                !reader.readFlag(largeArc) || !reader.readFlag(sweep) ||
                !reader.readFloat(x) || !reader.readFloat(y)) {
                break;
            }
            const Vec2 p1 = isRel ? (curr + Vec2(x, y)) : Vec2(x, y);
            appendSvgArc(sub.points, curr, rx, ry, rot, largeArc, sweep, p1);
            curr = p1;
            prevCmd = 'A';
        } else {
            break;
        }
    }

    return result;
}

void SvgPath::draw(
    DrawList& drawList,
    std::string_view pathData,
    const Rect& targetBounds,
    const Color& color,
    float strokeWidth,
    bool filled,
    float viewBoxSize) {
    if (pathData.empty() || targetBounds.isEmpty() || color.a <= 0.0f || viewBoxSize <= 0.0f) {
        return;
    }

    const std::vector<SvgSubpath> subpaths = parse(pathData);
    if (subpaths.empty()) {
        return;
    }

    const float scaleX = targetBounds.width / viewBoxSize;
    const float scaleY = targetBounds.height / viewBoxSize;
    const float strokePx = strokeWidth * std::min(scaleX, scaleY);

    std::vector<Vec2> mapped;
    for (const SvgSubpath& sub : subpaths) {
        if (sub.points.empty()) {
            continue;
        }
        mapped.clear();
        mapped.reserve(sub.points.size());
        for (const Vec2& p : sub.points) {
            mapped.emplace_back(targetBounds.x + p.x * scaleX, targetBounds.y + p.y * scaleY);
        }
        if (filled) {
            drawList.addPolygonFill(mapped, color);
        } else if (mapped.size() >= 2) {
            drawList.addPolyline(mapped, std::max(1.0f, strokePx), color, sub.closed);
        }
    }
}
}
