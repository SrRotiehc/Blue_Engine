#pragma once
#include "Assets.h"

namespace blue {

enum class Primitive {
    File, Plane, Triangle, Circle, Cube, Pyramid, Cylinder, Cone, Sphere, Capsule, Torus
};

// Nonzero values select the analytic masks in the HUD fragment shader.
enum class HudShape {
    Image = 0, Square = 1, Circle = 2, Polygon = 3,
    Ring = 4, Line = 5, Capsule = 6
};
struct HudPreset {
    HudShape shape;
    int width = 64, height = 64;
};

using Pixel = std::array<double, 2>;
using HudPoints = std::vector<Pixel>;

// Shared by the vertex shader and the screen coordinates returned by points().
struct HudTransform {
    Pixel center;
    double cosine, sine;
};

struct HudGeometry {
    HudShape shape = HudShape::Image;
    Pixel pos{}, size{}; // top left and dimensions of the unrotated quad
    Pixel pivot{0.5, 0.5}; // fractions of the width and height
    double rot = 0;      // degrees counterclockwise around the pivot
    double direction = 0; // initial direction of a line in radians
    std::array<Pixel, 3> corners{}; // polygon points in local 0..1 coordinates

    void setPivot(Pixel value);
    HudTransform transform() const;
    void setPoints(const HudPoints& points);
    HudPoints points() const;
    double thickness() const;
    void setThickness(double value);
};

Primitive modelPrimitive(const std::string& name);
HudPreset hudPrimitive(const std::string& name);
MeshData makePrimitive(Primitive kind);

} // namespace blue
