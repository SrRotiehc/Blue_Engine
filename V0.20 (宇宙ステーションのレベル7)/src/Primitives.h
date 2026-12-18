#pragma once
#include "Assets.h"

namespace blue {

enum class Primitive {
    File, Plane, Triangle, Circle, Cube, Pyramid, Cylinder, Cone, Sphere, Capsule, Torus
};

// Nonzero values select the analytic masks in the HUD fragment shader.
enum class HudShape { Image = 0, Rectangle = 1, Ellipse = 2, Triangle = 3, Diamond = 4, Ring = 5 };
struct HudPreset {
    HudShape shape;
    int width = 64, height = 64;
};

Primitive modelPrimitive(const std::string& name);
HudPreset hudPrimitive(const std::string& name);
MeshData makePrimitive(Primitive kind);

} // namespace blue
