// Validate the generated triangles and texture seams independently of OpenGL.
#include "../src/Primitives.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <map>
#include <limits>
#include <stdexcept>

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

void checkHudGeometry() {
    auto close = [](const HudPoints& a, const HudPoints& b) {
        assert(a.size() == b.size());
        for (std::size_t i=0; i<a.size(); ++i)
            for (unsigned j=0; j<2; ++j) assert(std::abs(a[i][j]-b[i][j]) < 1e-9);
    };
    auto rejects = [](auto fn) {
        try { fn(); } catch (const std::invalid_argument&) { return; }
        assert(false);
    };
    HudGeometry polygon;
    polygon.shape = HudShape::Polygon;
    const HudPoints original{{50,20},{10,30},{40,60}};
    polygon.setPoints(original);
    close(polygon.points(), original);
    assert((polygon.size == Pixel{40,40} && polygon.pos == Pixel{10,20}));
    polygon.rot = 90;
    close(polygon.points(), {{10,20},{20,60},{50,30}});
    polygon.setPivot({1,0});
    close(polygon.points(), {{50,20},{60,60},{90,30}});
    rejects([&]{ polygon.setPivot({-1,0}); });
    rejects([&]{ polygon.setPivot({0,1.01}); });
    rejects([&]{ polygon.setPivot({0,std::numeric_limits<double>::quiet_NaN()}); });
    assert((polygon.pivot == Pixel{1,0}));
    polygon.setPoints(original);
    rejects([&]{ polygon.setPoints({{1,2},{2,3},{3,4}}); });
    rejects([&]{ polygon.setPoints({{0,0},{1,1},{1,1}}); });
    rejects([&]{ polygon.setPoints({{0,0},{2,2}}); });
    rejects([&]{ polygon.setThickness(4); });
    close(polygon.points(), original);

    HudGeometry line;
    line.shape = HudShape::Line;
    line.size = {128,2};
    for (auto end : HudPoints{{-3,5},{4,9},{4,-10},{30,5},{34.25,45.5}}) {
        HudPoints endpoints{{4,5},end};
        line.setPoints(endpoints);
        close(line.points(), endpoints);
        line.setThickness(7.25);
        close(line.points(), endpoints);
        assert(line.thickness() == 7.25);
    }
    rejects([&]{ line.setPoints({{1,2},{1,2}}); });
    rejects([&]{ line.setPoints({{1,2},{1,std::numeric_limits<double>::infinity()}}); });
    rejects([&]{ line.setThickness(0); });
    assert(line.thickness() == 7.25);
    // A line's extra rotation acts around a point in its original direction.
    line.setPoints({{16,24},{46,64}});
    line.setPivot({0,0.5});
    line.rot = 90;
    close(line.points(), {{16,24},{56,-6}});
    line.setPivot({1,0.5});
    close(line.points(), {{6,94},{46,64}});
    line.setPivot({0,0});
    auto before = line.points();
    line.setThickness(17);
    close(line.points(), before);
    std::cout << "HUD_GEOMETRY_OK\n";
}

int main() {
    checkHudGeometry();
    assert(modelPrimitive("CuBe") == Primitive::Cube);
    assert(modelPrimitive("cube.obj") == Primitive::File);
    assert(modelPrimitive("./cube") == Primitive::File);
    assert(hudPrimitive("circle.png").shape == HudShape::Image);
    assert(hudPrimitive("circle").shape == HudShape::Circle);
    assert(hudPrimitive("ellipse").shape == HudShape::Image);
    assert(hudPrimitive("triangle").shape == HudShape::Image);
    assert(hudPrimitive("POLYGON").shape == HudShape::Polygon);
    assert(hudPrimitive("line").shape == HudShape::Line);
    assert(hudPrimitive("capsule").shape == HudShape::Capsule);
    assert(hudPrimitive("square").shape == HudShape::Square);
    for (auto name : {"rectangle", "rect", "diamond", "RECT", "Diamond"})
        assert(hudPrimitive(name).shape == HudShape::Image);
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
