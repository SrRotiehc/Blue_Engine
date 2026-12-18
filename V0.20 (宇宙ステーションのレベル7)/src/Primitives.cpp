#include "Primitives.h"
#include <cmath>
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

    Index vertex(Point p, float u, float v) {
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
    void row(float radius, float y, float v) {
        const bool pole = radius == 0;
        auto first = static_cast<Index>(mesh.vertices.size() / MeshData::stride);
        for (unsigned i = 0; i < (pole ? steps : steps+1); ++i)
            vertex(around(i, radius, y), (i + (pole ? 0.5f : 0.0f))/steps, v);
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
        row(0, -0.5f, 0);
        for (int j = 1-half; j < half; ++j) {
            double angle = pi*j/(2*half);
            float radius = r*float(std::cos(angle));
            float y = r*float(std::sin(angle)) + (j <= 0 ? -offset : offset);
            float v = capsule ? y+0.5f : float(j+half)/(2*half);
            row(radius, y, v);
            if (capsule && j == 0) row(r, offset, offset+0.5f);
        }
        row(0, 0.5f, 1);
    }
    void torus() {
        constexpr unsigned sides = 16;
        for (unsigned j = 0; j <= sides; ++j) {
            double angle = 2*pi*(j % sides)/sides;
            row(0.375f + 0.125f*float(std::cos(angle)), 0.125f*float(std::sin(angle)), float(j)/sides);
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
    if (s == "square") return {HudShape::Rectangle};
    if (s == "rectangle" || s == "rect") return {HudShape::Rectangle,128,64};
    if (s == "circle") return {HudShape::Ellipse};
    if (s == "ellipse") return {HudShape::Ellipse,128,64};
    if (s == "ring") return {HudShape::Ring};
    if (s == "triangle") return {HudShape::Triangle};
    if (s == "diamond") return {HudShape::Diamond};
    return {HudShape::Image,0,0};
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
        b.row(0.5f,-0.5f,0);
        b.row(kind == Primitive::Cone ? 0 : 0.5f,0.5f,1);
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
