#pragma once

#include "Drawing/Color.h"
#include "Geometry/Vec2.h"

namespace holo {

struct DrawVertex {
    Vec2 position;
    Vec2 uv;
    Color color;
};

}
