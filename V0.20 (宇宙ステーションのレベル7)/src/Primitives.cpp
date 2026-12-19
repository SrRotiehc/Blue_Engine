#include "Primitives.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

namespace blue {
namespace {
// Only exact, bare names are reserved. Paths and extensions pass through unchanged.
std::string key(const std::string& name) {
    if (name.size() > 9) return {};
    std::string value = name;
    for (char& c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return value;
}

constexpr double pi = 3.14159265358979323846;
constexpr unsigned steps = 48;
using Point = std::array<float, 3>;
using Index = std::uint32_t;

struct Builder {
    MeshData mesh;

    Index vertex(Point p, float u, float v, Point normal={}) {
        mesh.normals.push_back(normal);
        auto i = static_cast<Index>(mesh.vertices.size() / MeshData::stride);
        mesh.vertices.insert(mesh.vertices.end(), {p[0], p[1], p[2], u, v});
        return i;
    }
    void tri(Index a, Index b, Index c) {
        mesh.indices.insert(mesh.indices.end(), {a,b,c});
    }
    void face(Point a, Point b, Point c, Point d) {
        auto i = vertex(a, 0, 0);
        vertex(b, 1, 0);
        vertex(c, 1, 1);
        vertex(d, 0, 1);
        tri(i,i+1,i+2);
        tri(i,i+2,i+3);
    }
    void triangle(Point a, Point b, Point top) {
        auto i = vertex(a, 0, 0);
        vertex(b, 1, 0);
        vertex(top, 0.5f, 1);
        tri(i,i+1,i+2);
    }
    void solid(bool pyramid) {
        constexpr float h = 0.5f;
        const Point a{-h,-h,h}, b{h,-h,h}, c{h,-h,-h}, d{-h,-h,-h};
        const Point e{-h,h,h}, f{h,h,h}, g{h,h,-h}, k{-h,h,-h};
        face(d,c,b,a);
        if (pyramid) {
            const Point tip{0,h,0};
            triangle(a,b,tip);
            triangle(b,c,tip);
            triangle(c,d,tip);
            triangle(d,a,tip);
        } else {
            // Each face gets a full independent copy of the UV square.
            face(a,b,f,e);
            face(b,c,g,f);
            face(c,d,k,g);
            face(d,a,e,k);
            face(e,f,g,k);
        }
    }

    // Start at the back. The two UV seam vertices must agree exactly in XYZ.
    static Point around(unsigned i, float radius, float y) {
        double angle = 2*pi*(double(i % steps)/steps - 0.5);
        return {radius*float(std::sin(angle)), y, radius*float(std::cos(angle))};
    }
    void disk(float y, bool top, bool upright = false) {
        auto center = vertex({0,y,0}, 0.5f, 0.5f);
        for (unsigned i = 0; i < steps; ++i) {
            auto p = around(i, 0.5f, y);
            float v = top ? -p[2] : p[2];
            if (upright) p = {p[0], v, 0};
            vertex(p, 0.5f+p[0], 0.5f+v);
        }
        for (unsigned i = 0; i < steps; ++i) {
            Index a = center+1+i, b = center+1+(i+1)%steps;
            if (top) tri(center,a,b);
            else tri(center,b,a);
        }
    }

    // Revolve a profile around Y. Each row is stitched to the previous row.
    // Poles use one triangle per segment, with U centered over that segment.
    Index last = 0;
    bool lastPole = false;
    void row(float radius, float y, float v, float nx=1, float ny=0) {
        const bool pole = radius == 0;
        auto first = static_cast<Index>(mesh.vertices.size() / MeshData::stride);
        for (unsigned i = 0; i < (pole ? steps : steps+1); ++i)
            vertex(around(i, radius, y), (i + (pole ? 0.5f : 0.0f))/steps, v, around(i,nx,ny));
        if (first != 0) {
            for (unsigned i = 0; i < steps; ++i) {
                if (!lastPole) tri(last+i, last+i+1, first+i);
                if (!pole) tri(first+i, last+i+(lastPole ? 0 : 1), first+i+1);
            }
        }
        last = first;
        lastPole = pole;
    }
    void roundBody(bool capsule) {
        const float r = capsule ? 0.25f : 0.5f;
        const float offset = 0.5f-r;
        constexpr int half = 12;
        row(0, -0.5f, 0, 0, -1);
        for (int j = 1-half; j < half; ++j) {
            double angle = pi*j/(2*half);
            float radius = r*float(std::cos(angle));
            float y = r*float(std::sin(angle)) + (j <= 0 ? -offset : offset);
            float v = capsule ? y+0.5f : float(j+half)/(2*half);
            row(radius, y, v, radius/r, float(std::sin(angle)));
            if (capsule && j == 0) row(r, offset, offset+0.5f);
        }
        row(0, 0.5f, 1, 0, 1);
    }
    void torus() {
        constexpr unsigned sides = 16;
        for (unsigned j = 0; j <= sides; ++j) {
            double angle = 2*pi*(j % sides)/sides;
            row(0.375f + 0.125f*float(std::cos(angle)), 0.125f*float(std::sin(angle)), float(j)/sides,
                float(std::cos(angle)),float(std::sin(angle)));
        }
    }
};
} // namespace

Primitive modelPrimitive(const std::string& name) {
    auto s = key(name);
    if (s == "cube" || s == "box") return Primitive::Cube;
    if (s == "plane" || s == "quad" || s == "square") return Primitive::Plane;
    if (s == "triangle") return Primitive::Triangle;
    if (s == "circle") return Primitive::Circle;
    if (s == "sphere") return Primitive::Sphere;
    if (s == "cylinder") return Primitive::Cylinder;
    if (s == "cone") return Primitive::Cone;
    if (s == "pyramid") return Primitive::Pyramid;
    if (s == "capsule") return Primitive::Capsule;
    if (s == "torus") return Primitive::Torus;
    return Primitive::File;
}

HudPreset hudPrimitive(const std::string& name) {
    auto s = key(name);
    if (s == "square") return {HudShape::Square};
    if (s == "circle") return {HudShape::Circle};
    if (s == "ring") return {HudShape::Ring};
    if (s == "polygon") return {HudShape::Polygon,0,0};
    if (s == "line") return {HudShape::Line,128,2};
    if (s == "capsule") return {HudShape::Capsule,128,64};
    return {HudShape::Image,0,0};
}

void HudGeometry::setPivot(Pixel value) {
    for (double component : value)
        if (!(component >= 0 && component <= 1))
            throw std::invalid_argument("HUD pivot components must be between 0 and 1");
    pivot = value;
}

HudTransform HudGeometry::transform() const {
    double angle = direction + rot * pi / 180.0;
    HudTransform t{{pos[0] + 0.5*size[0], pos[1] + 0.5*size[1]},
                   std::cos(angle), std::sin(angle)};
    if (rot == 0 || (pivot[0] == 0.5 && pivot[1] == 0.5)) return t;

    // Keep the selected point fixed. For a line, its original direction
    // already places the pivot on the segment before the extra turn.
    double x = (pivot[0]-0.5)*size[0], y = (pivot[1]-0.5)*size[1];
    double dc = std::cos(direction) - t.cosine;
    double ds = std::sin(direction) - t.sine;
    t.center[0] += dc*x + ds*y;
    t.center[1] += dc*y - ds*x;
    return t;
}

void HudGeometry::setPoints(const HudPoints& p) {
    if (shape == HudShape::Polygon) {
        if (p.size() != 3) throw std::invalid_argument("A HUD polygon needs exactly three (x, y) points");
    } else if (shape == HudShape::Line) {
        if (p.size() != 2) throw std::invalid_argument("A HUD line needs exactly two (x, y) points");
    } else {
        throw std::invalid_argument("Only a HUD polygon or line accepts points");
    }
    for (auto point : p)
        for (double x : point)
            if (!std::isfinite(x) || std::abs(x) > std::numeric_limits<float>::max())
                throw std::invalid_argument("HUD points must have finite pixel coordinates");

    double dx = p[1][0] - p[0][0], dy = p[1][1] - p[0][1];
    if (shape == HudShape::Line) {
        // Use a thin oriented quad even for a long diagonal segment.
        double length = std::hypot(dx,dy);
        if (!(length > 0 && length <= std::numeric_limits<int>::max()))
            throw std::invalid_argument("A HUD line needs two distinct points within drawing range");
        direction = std::atan2(-dy,dx);
        size[0] = length;
        pos = {p[0][0] + 0.5*(dx-length), p[0][1] + 0.5*(dy-size[1])};
    } else {
        double cross = dx*(p[2][1]-p[0][1]) - dy*(p[2][0]-p[0][0]);
        if (cross == 0)
            throw std::invalid_argument("The three polygon points must be distinct and not collinear");
        Pixel origin{}, extent{};
        for (int axis=0; axis<2; ++axis) {
            auto bounds = std::minmax({p[0][axis],p[1][axis],p[2][axis]});
            origin[axis] = bounds.first;
            extent[axis] = bounds.second-bounds.first;
            if (extent[axis] > std::numeric_limits<int>::max())
                throw std::invalid_argument("Polygon exceeds the drawing range");
        }
        pos = origin;
        size = extent;
        for (int i=0; i<3; ++i)
            for (int axis=0; axis<2; ++axis)
                corners[i][axis] = (p[i][axis]-pos[axis])/size[axis];
    }
    rot = 0;
}

HudPoints HudGeometry::points() const {
    if (shape != HudShape::Polygon && shape != HudShape::Line)
        throw std::invalid_argument("Only a HUD polygon or line has points");
    const auto t = transform();
    auto pixel = [&](double u, double v) -> Pixel {
        double x = (u-0.5)*size[0], y = (v-0.5)*size[1];
        return {t.center[0]+t.cosine*x+t.sine*y, t.center[1]+t.cosine*y-t.sine*x};
    };
    if (shape == HudShape::Line) return {pixel(0,0.5), pixel(1,0.5)};
    HudPoints result;
    for (auto p : corners) result.push_back(pixel(p[0],p[1]));
    return result;
}

double HudGeometry::thickness() const {
    if (shape != HudShape::Line) throw std::invalid_argument("Only a HUD line has thickness");
    return size[1];
}

void HudGeometry::setThickness(double value) {
    if (!(value > 0 && value <= std::numeric_limits<int>::max()))
        throw std::invalid_argument("Line thickness must be a positive finite number of pixels");
    double old = thickness();
    if (old == value) return;
    if (rot == 0 || pivot[1] == 0.5) {
        pos[1] += (old-value)*0.5;
        size[1] = value;
        return;
    }
    // Off-center pivots also move when the thickness changes.
    auto before = transform().center;
    size[1] = value;
    auto after = transform().center;
    for (int axis=0; axis<2; ++axis) pos[axis] += before[axis]-after[axis];
}

MeshData makePrimitive(Primitive kind) {
    Builder b;
    switch (kind) {
    case Primitive::Plane:
        b.face({-0.5f,-0.5f,0}, {0.5f,-0.5f,0}, {0.5f,0.5f,0}, {-0.5f,0.5f,0});
        break;
    case Primitive::Triangle:
        b.triangle({-0.5f,-0.5f,0}, {0.5f,-0.5f,0}, {0,0.5f,0});
        break;
    case Primitive::Circle: b.disk(0, true, true); break;
    case Primitive::Cube: case Primitive::Pyramid: b.solid(kind == Primitive::Pyramid); break;
    case Primitive::Cylinder: case Primitive::Cone:
        b.row(0.5f,-0.5f,0,1,kind==Primitive::Cone ? 0.5f : 0);
        b.row(kind == Primitive::Cone ? 0 : 0.5f,0.5f,1,1,kind==Primitive::Cone ? 0.5f : 0);
        b.disk(-0.5f, false);
        if (kind == Primitive::Cylinder) b.disk(0.5f, true);
        break;
    case Primitive::Sphere: case Primitive::Capsule: b.roundBody(kind == Primitive::Capsule); break;
    case Primitive::Torus: b.torus(); break;
    case Primitive::File: throw std::invalid_argument("A model file needs an importer");
    }
    b.mesh.hasUV = true;
    b.mesh.surfaces.emplace_back();
    b.mesh.ranges.push_back({0, static_cast<Index>(b.mesh.indices.size()), 0, true});
    return std::move(b.mesh);
}
} // namespace blue
