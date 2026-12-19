#pragma once
#include "Animation.h"
#include "Physics.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <cstring>

namespace blue::anim {
// GPU-independent binding and pose preparation. One palette slot can be a
// weighted joint or a rigid node. Models that need more than four influences
// stay on the original CPU path, retaining every weight.
struct SkinVertex {
    std::array<float,4> slots{},weights{};
};
struct SkinMatrix { Matrix point,normal; };
static_assert(sizeof(SkinMatrix)==6*4*sizeof(float));

class SkinBinding {
    struct Group {
        unsigned node;
        Matrix inverse;
        Vec lo{},hi{};
        bool used=false;

        void include(const float* p) {
            if (!used) {
                std::copy_n(p,3,lo.begin());
                hi=lo;
                used=true;
            } else for (int i=0;i<3;++i) {
                lo[i]=std::min(lo[i],p[i]);
                hi[i]=std::max(hi[i],p[i]);
            }
        }
    };
    std::vector<Group> groups;
    bool initialized=false;
public:
    std::vector<SkinMatrix> palette;
    bool build(const Player& player,std::size_t limit,std::vector<SkinVertex>& stream) {
        const auto& rig=player.skeleton();
        const auto& points=player.source().vertices;
        std::size_t count=points.size()/MeshData::stride;
        std::size_t slots=rig.joints.size()+std::max<std::size_t>(1,rig.parts.size());
        if (slots>limit || slots>(1u<<23) || !count) return false;
        initialized=false;
        groups.clear();
        groups.reserve(slots);
        stream.assign(count,{});
        for (const auto& j:rig.joints) groups.push_back({j.node,j.inverseBind});
        for (const auto& w:rig.weights) {
            auto& entry=stream.at(w.vertex);
            auto i=std::find(entry.weights.begin(),entry.weights.end(),0.f)-entry.weights.begin();
            if (i==4 || !(w.weight>0)) return false;
            entry.slots[i]=float(w.joint);
            entry.weights[i]=w.weight;
            groups.at(w.joint).include(points.data()+w.vertex*MeshData::stride);
        }
        auto rigid=[&](unsigned node,const Matrix& inverse,std::size_t first,std::size_t length) {
            float index=float(groups.size());
            groups.push_back({node,inverse});
            for (auto i=first;i<first+length;++i) {
                auto& entry=stream.at(i);
                if (entry.weights[0]>0) continue;
                entry.slots[0]=index;
                entry.weights[0]=1;
                groups.back().include(points.data()+i*MeshData::stride);
            }
        };
        if (rig.parts.empty()) rigid(0,{},0,count);
        else for (const auto& part:rig.parts)
            rigid(part.node,part.inverseWorld,part.first,part.count);
        palette.resize(groups.size());
        return true;
    }

    physics::Bounds update(Player& player,bool* changed=nullptr) {
        bool different=!initialized;
        const auto& world=player.transforms();
        physics::Vec minimum,maximum;
        minimum.fill(std::numeric_limits<double>::infinity());
        maximum.fill(-std::numeric_limits<double>::infinity());
        for (std::size_t j=0;j<groups.size();++j) {
            const auto& g=groups[j];
            if (!g.used) continue;
            auto& p=palette[j];
            const auto next=world[g.node]*g.inverse;
            if (!initialized || std::memcmp(p.point.m,next.m,sizeof(next.m))!=0) {
                p.point=next;
                p.normal=p.point.normalMatrix();
                different=true;
            }
            // A normalized weighted vertex lies inside the union's bounding
            // box. Transform each joint's local box instead of all its points.
            for (int i=0;i<3;++i) {
                auto row=p.point.m[i];
                double lo=row[3],hi=row[3],mag=std::abs(lo);
                for (int k=0;k<3;++k) {
                    double a=double(row[k])*g.lo[k],b=double(row[k])*g.hi[k];
                    lo+=std::min(a,b);
                    hi+=std::max(a,b);
                    mag+=std::max(std::abs(a),std::abs(b));
                }
                double pad=2e-6*(1+mag);
                minimum[i]=std::min(minimum[i],lo-pad);
                maximum[i]=std::max(maximum[i],hi+pad);
            }
        }
        physics::Bounds box;
        for (int i=0;i<3;++i) {
            box.center[i]=(minimum[i]+maximum[i])*.5;
            box.size[i]=maximum[i]-minimum[i];
        }
        initialized=true;
        if (changed) *changed=different;
        return box;
    }
};
} // namespace blue::anim
