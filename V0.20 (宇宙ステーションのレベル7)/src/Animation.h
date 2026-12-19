#pragma once
#include "Assets.h"
#include <optional>
#include <unordered_map>

namespace blue::anim {
using Vec = std::array<float,3>;
using Quat = std::array<float,4>; // x y z w
using Triangle = std::array<std::uint32_t,3>;
using UV = std::array<float,2>;
struct Pose {
    Vec pos{};
    Quat rotation{0,0,0,1};
    Vec scale{1,1,1};
};
struct Matrix {
    // Row-major affine transform, last row implicitly (0,0,0,1).
    float m[3][4]={{1,0,0,0},{0,1,0,0},{0,0,1,0}};
    Matrix operator*(const Matrix&) const;
    Matrix normalMatrix() const;
    Vec transform(Vec v) const;
};
template<class T> struct Key { double time; T value; };
struct Track {
    unsigned node;
    std::vector<Key<Vec>> positions, scales;
    std::vector<Key<Quat>> rotations;
    bool relative=false;
};
struct Clip {
    std::string name;
    double seconds=0;
    std::vector<Track> tracks;
};
struct Node {
    std::string name;
    unsigned parent=0;
    Pose rest;
    Matrix local;
    bool joint=false;
};
struct Joint { unsigned node; Matrix inverseBind; };
struct Weight { unsigned vertex, joint; float weight; };
struct Part {
    unsigned first, count, node;
    Matrix inverseWorld;
};
struct Rig {
    // Synthetic root transforms the picture without changing the physics transform.
    std::vector<Node> nodes{{"@model",0,{},{},false}};
    std::unordered_map<std::string,unsigned> names{{"@model",0}};
    std::vector<Part> parts;
    std::vector<Joint> joints;
    std::vector<Weight> weights;
    std::vector<Clip> clips;
    unsigned find(const std::string& name) const;
};
struct Frame {
    double time;
    std::optional<Vec> pos,rotation,scale;
};
class Player {
    Rig rig;
    MeshData base, output;
    std::optional<MeshData> backup;
    std::vector<Pose> pose,from,offset;
    std::vector<Matrix> world;
    std::vector<unsigned> order,originalParents;
    struct Palette { Matrix point, normal; };
    std::vector<Palette> palette;
    std::vector<float> weights;
    int active=-1;
    bool looping=true,playing=false,dirty=true,geometryDirty=true;
    double time=0,speed=1,fade=0,elapsed=0;
    int lookup(const std::string&) const;
    void evaluate();
    void deform();
    void edit();
    void invalidate() { dirty=geometryDirty=upload=true; }
public:
    bool automatic=true, manualStep=false, upload=true, topology=true;
    Player(MeshData&& mesh,Rig&& skeleton);
    const Rig& skeleton() const { return rig; }
    const std::vector<Matrix>& transforms() { evaluate(); return world; }
    void add(const std::string&,const std::vector<Frame>&,const std::string& node);
    void play(const std::string&,bool loop,double rate,double blend,bool restart);
    void pause() { playing=false; }
    void resume();
    void stop();
    void step(double dt);
    void seek(double seconds);
    void setSpeed(double rate);
    bool isPlaying() const { return playing; }
    double position() const { return time; }
    double rate() const { return speed; }
    double duration(const std::string&) const;
    std::string current() const { return active<0 ? "" : rig.clips[active].name; }
    void setNode(const std::string&,Vec pos,Vec rotation,Vec scale);
    void resetNode(const std::string&);
    void setParent(const std::string&,const std::string&);
    void resetHierarchy();
    Vec nodePosition(const std::string&);
    const MeshData& source() const { return base; }
    const MeshData& result();
    std::vector<Vec> vertices(bool posed);
    std::vector<Triangle> triangles() const;
    void setVertex(std::size_t index,Vec v);
    void setVertices(const std::vector<Vec>& positions);
    void setMesh(const std::vector<Vec>& positions,const std::vector<Triangle>& triangles,
                 const std::optional<std::vector<UV>>& uv);
    void resetMesh();
};
} // namespace blue::anim
