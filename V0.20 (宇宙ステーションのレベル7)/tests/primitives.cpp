// Validate the generated triangles and texture seams independently of OpenGL.
#include "../src/Primitives.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <map>

using namespace blue;

void check(const std::string& name, unsigned triangles, bool flat = false) {
    auto mesh = makePrimitive(modelPrimitive(name));
    const auto& v = mesh.vertices;
    assert(mesh.indices.size() == 3*triangles);
    assert(mesh.hasUV && mesh.surfaces.size() == 1 && mesh.ranges.size() == 1);
    assert(mesh.ranges[0].hasUV && mesh.ranges[0].count == mesh.indices.size());
    assert(v.size() % MeshData::stride == 0);
    using Point = std::array<float,3>;
    std::map<std::pair<Point,Point>, int> edges;
    auto vertex = [&](std::size_t i) {
        auto start = mesh.indices.at(i)*MeshData::stride;
        assert(start + 4 < v.size());
        for (int j=0; j<3; ++j) assert(std::abs(v[start+j]) <= 0.500001f);
        for (int j=3; j<5; ++j) assert(v[start+j] >= 0 && v[start+j] <= 1);
        return v.data()+start;
    };
    for (std::size_t i=0; i<mesh.indices.size(); i+=3) {
        auto a=vertex(i), b=vertex(i+1), c=vertex(i+2);
        float uv = (b[3]-a[3])*(c[4]-a[4]) - (b[4]-a[4])*(c[3]-a[3]);
        assert(uv > 0);
        float x = (b[1]-a[1])*(c[2]-a[2]) - (b[2]-a[2])*(c[1]-a[1]);
        float y = (b[2]-a[2])*(c[0]-a[0]) - (b[0]-a[0])*(c[2]-a[2]);
        float z = (b[0]-a[0])*(c[1]-a[1]) - (b[1]-a[1])*(c[0]-a[0]);
        if (flat) {
            assert(z > 0 && a[2]==0 && b[2]==0 && c[2]==0);
            continue;
        }
        float cx=0, cz=0;
        if (name == "torus") {
            float factor=0.375f/std::hypot(a[0],a[2]);
            cx=a[0]*factor;
            cz=a[2]*factor;
        }
        assert(x*(a[0]-cx)+y*a[1]+z*(a[2]-cz) > 0);
        // Weld duplicate UV seam vertices by position. Each directed edge
        // must have exactly one opposite in a closed solid.
        for (int j=0; j<3; ++j) {
            auto u=vertex(i+j), w=vertex(i+(j+1)%3);
            auto edge=std::make_pair(Point{u[0],u[1],u[2]}, Point{w[0],w[1],w[2]});
            ++edges[edge];
        }
    }
    for (const auto& [edge,count] : edges) {
        assert(count == 1);
        assert(edges.count({edge.second,edge.first}) == 1);
    }
    std::cout << name << " " << triangles << " triangles OK\n";
}

int main() {
    assert(modelPrimitive("CuBe") == Primitive::Cube);
    assert(modelPrimitive("cube.obj") == Primitive::File);
    assert(modelPrimitive("./cube") == Primitive::File);
    assert(hudPrimitive("circle.png").shape == HudShape::Image);
    assert(hudPrimitive("circle").shape == HudShape::Ellipse);
    assert(hudPrimitive("rectangle").width == 128);
    check("cube",12);
    check("sphere",48*46);
    check("capsule",48*48);
    check("cone",48*2);
    check("cylinder",48*4);
    check("pyramid",6);
    check("torus",48*16*2);
    check("plane",2,true);
    check("circle",48,true);
    check("triangle",1,true);
    std::cout << "NATIVE_PRIMITIVES_OK\n";
}
