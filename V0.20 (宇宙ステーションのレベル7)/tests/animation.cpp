#include "../src/Skin.h"
#include <cassert>
#include <cmath>
#include <stdexcept>

using namespace blue::anim;
void close(double a,double b) { assert(std::abs(a-b)<1e-5); }
int main() {
    blue::MeshData data;
    data.vertices={0,0,0,0,0, 1,0,0,1,0, 2,0,0,1,1};
    data.normals.assign(3,{0,1,0});
    data.indices={0,1,2};
    Rig rig;
    Matrix m;
    m.m[0][3]=1;
    rig.nodes.push_back({"Arm",0,{{1,0,0}},m,true});
    rig.names["Arm"]=1;
    rig.nodes.push_back({"Socket",0,{{1,0,0}},m,false});
    rig.names["Socket"]=2;
    m.m[0][3]=-1;
    rig.joints={{1,m},{0,{}}};
    rig.weights={{2,0,.3f},{2,1,.1f},{1,0,1}};
    rig.parts.push_back({0,3,0,{}});
    SkinBinding skin;
    std::vector<SkinVertex> stream;
    {
        auto many=rig;
        many.joints.resize(5);
        for (unsigned i=2;i<5;++i) many.weights.push_back({2,i,.1f});
        Player full(blue::MeshData(data),std::move(many));
        assert(!skin.build(full,128,stream)); // More than four weights.
        full.setNode("Arm",{7,0,0},{},{1,1,1});
        close(full.vertices(true)[2][0],5); // All weights still contribute on CPU.
    }
    Player a(std::move(data),std::move(rig));
    assert(!skin.build(a,2,stream));  // Too few texture buffer slots.
    assert(skin.build(a,3,stream));
    close(stream[2].weights[0],.75);
    close(stream[2].weights[1],.25);
    close(stream[0].slots[0],2); // Rigid vertex.
    close(stream[0].weights[0],1);
    a.setParent("Arm","Socket");
    close(a.nodePosition("Arm")[0],2);
    close(a.vertices(true)[2][0],2.75);
    try { a.setParent("Socket","Arm"); assert(false); } catch (const std::invalid_argument&) {}
    a.resetHierarchy();
    close(a.nodePosition("Arm")[0],1);
    a.add("Turn",{{0,{ },Vec{} ,{}},{1,{},Vec{0,0,90},{}}},"Arm");
    a.add("Up",{{0,Vec{0,2,0},{},{}},{1,Vec{0,2,0},{},{}}},"@model");
    a.play("Turn",false,1,0,false);
    a.step(1);
    auto v=a.vertices(true);
    auto box=skin.update(a);
    for (std::size_t i=0;i<v.size();++i) {
        Vec p{};
        for (int j=0;j<4;++j) {
            auto& slot=skin.palette.at(unsigned(stream[i].slots[j]));
            auto q=slot.point.transform({float(i),0,0});
            for (int k=0;k<3;++k) p[k]+=q[k]*stream[i].weights[j];
        }
        for (int k=0;k<3;++k) {
            close(p[k],v[i][k]);
            assert(std::abs(p[k]-box.center[k])<=box.size[k]/2);
        }
    }
    close(v[2][0],1.25);
    close(v[2][1],.75);
    close(v[1][0],1);
    close(a.result().normals[1][0],-1);
    a.play("Up",true,1,.5,false);
    a.step(.25);
    close(a.vertices(true)[2][1],1+.75*std::sqrt(.5));
    a.play("Turn",true,1,.3,false);
    close(a.vertices(true)[2][1],1+.75*std::sqrt(.5));
    a.stop();
    a.setVertex(1,{2,0,0});
    a.setNode("Arm",{},{0,0,90},{1,1,1});
    close(a.vertices(true)[1][1],1);
    a.resetNode("");
    a.resetMesh();
    close(a.vertices(true)[1][0],1);
    try { a.setMesh({},{},{}); assert(false); } catch (const std::invalid_argument&) {}
    Player b({},{});
    b.setMesh({{0,0,0},{1,0,0},{0,1,0}},{{0,1,2}},std::nullopt);
    b.add("Move",{{0,Vec{0,0,0},{},{}},{1,Vec{1,2,3},{},{}}},"@model");
    b.play("Move",true,2,0,false);
    b.step(.625);
    close(b.vertices(true)[1][0],1.25);
    close(b.vertices(true)[1][1],.5);
    b.pause();
    b.step(1);
    close(b.position(),.25);
    b.resume();
    b.step(.125);
    close(b.position(),.5);
    b.stop();
    assert(!b.isPlaying());
}
