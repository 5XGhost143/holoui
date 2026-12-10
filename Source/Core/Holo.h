#pragma once

#include "Core/Context.h"
#include "Core/PlatformCapabilities.h"
#include "Drawing/Brush.h"
#include "Drawing/Color.h"
#include "Drawing/DrawCommand.h"
#include "Drawing/DrawList.h"
#include "Drawing/DrawVertex.h"
#include "Drawing/Shadow.h"
#include "Drawing/ShapeStyle.h"
#include "Geometry/CornerRadii.h"
#include "Geometry/Rect.h"
#include "Geometry/Transform2D.h"
#include "Geometry/Vec2.h"
#include "Input/InputState.h"
#include "Input/Key.h"
#include "Layout/LayoutEngine.h"
#include "Layout/LayoutNode.h"
#include "Motion/Easing.h"
#include "Motion/MotionEngine.h"
#include "Style/ComputedStyle.h"
#include "Style/LayoutTypes.h"
#include "Style/Length.h"
#include "Style/Style.h"
#include "Style/StyleStore.h"
#include "Style/StyleToken.h"
#include "Style/Theme.h"
#include "Text/FontAtlas.h"
#include "Text/TextLayout.h"
#include "Text/TextStyle.h"
#include "Text/TrueTypeFont.h"
#include "Text/Utf8.h"
#include "Widgets/Widgets.h"

#if defined(HOLO_HAS_OPENGL)
#include "OpenGL/OpenGLBackend.h"
#endif

#if defined(HOLO_HAS_VULKAN)
#include "Vulkan/VulkanBackend.h"
#endif

#if defined(HOLO_HAS_D3D11)
#include "D3D11/D3D11Backend.h"
#endif

#if defined(HOLO_HAS_D3D12)
#include "D3D12/D3D12Backend.h"
#endif
