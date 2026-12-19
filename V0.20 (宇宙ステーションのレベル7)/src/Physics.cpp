#include "Physics.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace blue::physics {
namespace {
constexpr double eps=1e-7;
constexpr double timestep=1./120;
Vec operator+(Vec a,Vec b) { return {a[0]+b[0],a[1]+b[1],a[2]+b[2]}; }
Vec operator-(Vec a,Vec b) { return {a[0]-b[0],a[1]-b[1],a[2]-b[2]}; }
Vec operator*(Vec a,double k) { return {a[0]*k,a[1]*k,a[2]*k}; }
double dot(Vec a,Vec b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
double length(Vec a) { return std::sqrt(dot(a,a)); }
Vec cross(Vec a,Vec b) {
    return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};
}
Vec checked(Vec v) {
    for (double x:v) if (!std::isfinite(x))
        throw std::invalid_argument("Physics vectors must be finite");
    return v;
}
Vec accelerationOf(const Body& b,const Vec& gravity) {
    return b.type==Type::Dynamic
        ? checked(b.force*b.inverseMass+(b.gravity ? gravity : Vec{})) : Vec{};
}
struct Contact {
    Vec normal{}; // from a to b
    double depth=0;
};
bool overlaps(const Shape& a,const Shape& b) {
    for (int i=0;i<3;++i)
        if (std::abs(b.center[i]-a.center[i])>a.extent[i]+b.extent[i]+eps) return false;
    return true;
}
double projection(const Shape& shape, Vec n) {
    double radius=0;
    for(int i=0;i<3;++i) radius+=shape.half[i]*std::abs(dot(shape.axis[i],n));
    return radius;
}
// Separating axes are the six face normals and the nine edge cross products.
bool boxes(const Shape& a,const Shape& b,Contact& c) {
    Vec delta=b.center-a.center;
    c.depth=INFINITY;
    if (a.body->transform.rot==std::array<float,3>{} && b.body->transform.rot==std::array<float,3>{}) {
        // With no rotations the 15 separating axes reduce to X, Y and Z.
        for (int i=0;i<3;++i) {
            double depth=a.half[i]+b.half[i]-std::abs(delta[i]);
            if (depth < -eps) return false;
            if (depth<c.depth) {
                c={Vec{},depth};
                c.normal[i]=delta[i]<0 ? -1 : 1;
            }
        }
        return true;
    }
    auto axis=[&](Vec n) {
        double len=length(n);
        if (len<1e-10) return true;
        n=n*(1/len);
        double d=dot(delta,n);
        double depth=projection(a,n)+projection(b,n)-std::abs(d);
        if (depth < -eps) return false;
        if (depth<c.depth) c={d<0 ? n*(-1) : n,depth};
        return true;
    };
    for(int i=0;i<3;++i) if(!axis(a.axis[i]) || !axis(b.axis[i])) return false;
    for(auto x:a.axis) for(auto y:b.axis) if(!axis(cross(x,y))) return false;
    return true;
}
bool sphereBox(const Shape& a,const Shape& b,Contact& c) {
    Vec rel=a.center-b.center, nearest{};
    double gap=INFINITY;
    Vec inward{};
    for (int i=0;i<3;++i) {
        double d=dot(rel,b.axis[i]), half=b.half[i];
        nearest=nearest+b.axis[i]*std::clamp(d,-half,half);
        if (half-std::abs(d)<gap) {
            gap=half-std::abs(d);
            inward=b.axis[i]*(d<0 ? 1 : -1);
        }
    }
    Vec delta=nearest-rel;
    double dist=length(delta), radius=a.extent[0];
    if (dist>radius+eps) return false;
    // Inside a box, push toward the nearest face instead of normalizing zero.
    c=dist>1e-12 ? Contact{delta*(1/dist),radius-dist} : Contact{inward,radius+gap};
    return true;
}
bool contact(const Shape& a,const Shape& b,Contact& c) {
    if (!overlaps(a,b)) return false;
    if (!a.body->sphere && !b.body->sphere) return boxes(a,b,c);
    if (!b.body->sphere) return sphereBox(a,b,c);
    if (!a.body->sphere) {
        bool hit=sphereBox(b,a,c);
        c.normal=c.normal*(-1);
        return hit;
    }
    Vec d=b.center-a.center;
    double dist=length(d), depth=a.extent[0]+b.extent[0]-dist;
    if (depth < -eps) return false;
    c={dist>1e-12 ? d*(1/dist) : Vec{1,0,0},depth};
    return true;
}
void resolve(Shape& a,Shape& b,const Contact& c) {
    auto& x=*a.body;
    auto& y=*b.body;
    double sum=x.inverseMass+y.inverseMass;
    auto move=[](Shape& s,Vec shift) {
        s.center=s.center+shift;
        s.body->transform.pos=s.body->transform.pos+shift;
    };
    if (c.depth>0) {
        auto offset=c.normal*(c.depth/sum);
        move(a,offset*(-x.inverseMass));
        move(b,offset*y.inverseMass);
    }
    Vec relative=y.velocity-x.velocity;
    double speed=dot(relative,c.normal);
    if (speed>=0) return;
    double bounce=speed<-.3 ? std::max(x.restitution,y.restitution) : 0;
    double impulse=-(1+bounce)*speed/sum;
    Vec tangent=relative-c.normal*speed;
    double slip=length(tangent);
    Vec change=c.normal*impulse;
    if (slip>1e-12) {
        double friction=std::sqrt(x.friction*y.friction);
        change=change-tangent*std::min(1/sum,friction*impulse/slip);
    }
    x.velocity=x.velocity-change*x.inverseMass;
    y.velocity=y.velocity+change*y.inverseMass;
}
} // namespace

Bounds Bounds::fromVertices(const float* p,std::size_t count,std::size_t stride) {
    if (!count || stride<3) throw std::invalid_argument("Empty collision geometry");
    Vec lo{p[0],p[1],p[2]},hi=lo;
    for(std::size_t i=1;i<count;++i) for(int j=0;j<3;++j) {
        double v=p[i*stride+j];
        lo[j]=std::min(lo[j],v);
        hi[j]=std::max(hi[j],v);
    }
    return {(lo+hi)*.5,hi-lo};
}

Body::Body(Transform& t,Bounds b,Type kind,bool round,double mass,bool gravityOn,
           double mu,double bounce,bool trigger)
    : transform(t),local(b),type(kind),sphere(round),gravity(gravityOn),sensor(trigger),
      inverseMass(0),friction(mu),restitution(bounce) {
    if (!(mass>0 && std::isfinite(mass) && std::isfinite(1/mass)))
        throw std::invalid_argument("Mass must be positive and finite");
    if (!(mu>=0 && mu<=1 && bounce>=0 && bounce<=1))
        throw std::invalid_argument("Friction and restitution must be between 0 and 1");
    if (kind==Type::Dynamic) inverseMass=1/mass;
    checked(local.center);
    for(double x:checked(local.size)) if (x<0) throw std::invalid_argument("Invalid collider size");
}
void Body::setVelocity(Vec v) {
    if (type==Type::Static) throw std::invalid_argument("Static bodies cannot move by velocity");
    velocity=checked(v);
}
void Body::setForce(Vec v) {
    if (type!=Type::Dynamic) throw std::invalid_argument("Forces require a dynamic body");
    force=checked(v);
}
void Body::impulse(Vec v) {
    if (type!=Type::Dynamic) throw std::invalid_argument("Impulses require a dynamic body");
    velocity=checked(velocity+checked(v)*inverseMass);
}

Shape::Shape(Body& b):body(&b),center(checked(b.transform.pos)),extent{} {
    auto& t=b.transform;
    if (t.rot==std::array<float,3>{}) {
        for (int i=0;i<3;++i) {
            if (!(std::isfinite(t.scale[i]) && t.scale[i]>0))
                throw std::invalid_argument("Invalid physics transform");
            axis[i][i]=1;
            center[i]+=b.local.center[i]*t.scale[i];
            double size=b.local.size[i]*t.scale[i];
            extent[i]=half[i]=size>0 ? size*.5 : .01;
        }
        if (b.sphere) extent.fill(*std::max_element(half.begin(),half.end()));
        checked(center);
        checked(extent);
        return;
    }
    constexpr double radians=3.14159265358979323846/180;
    double x=t.rot[0]*radians,y=t.rot[1]*radians,z=t.rot[2]*radians;
    double cx=std::cos(x),cy=std::cos(y),cz=std::cos(z);
    double sx=std::sin(x),sy=std::sin(y),sz=std::sin(z);
    // Same Rz * Ry * Rx as the rendering pipeline.
    axis[0]={cz*cy,sz*cy,-sy};
    axis[1]={cz*sy*sx-sz*cx,sz*sy*sx+cz*cx,cy*sx};
    axis[2]={cz*sy*cx+sz*sx,sz*sy*cx-cz*sx,cy*cx};
    for (int i=0;i<3;++i) {
        if (!(std::isfinite(t.scale[i]) && t.scale[i]>0 && std::isfinite(t.rot[i])))
            throw std::invalid_argument("Invalid physics transform");
        center=center+axis[i]*(b.local.center[i]*t.scale[i]);
        double size=b.local.size[i]*t.scale[i];
        half[i]=size>0 ? size*.5 : .01; // Give zero-thickness planes a finite collision surface.
        for(int j=0;j<3;++j) extent[j]+=half[i]*std::abs(axis[i][j]);
    }
    if (b.sphere) extent.fill(*std::max_element(half.begin(),half.end()));
    checked(center);
    checked(extent);
}
bool Body::touches(Body& other) {
    if (&other==this || !collision || !other.collision) return false;
    Contact c;
    return contact(Shape(*this),Shape(other),c);
}
void World::attach(Body& b) {
    b.slot=bodies.size();
    bodies.push_back(&b);
}
void World::detach(Body& b) {
    if (b.slot>=bodies.size() || bodies[b.slot]!=&b) return;
    bodies[b.slot]=bodies.back();
    bodies[b.slot]->slot=b.slot;
    bodies.pop_back();
    shapes.clear();
    pairs.clear();
    if (bodies.empty()) time=0;
}
void World::setGravity(Vec v) { acceleration=checked(v); }
bool World::grounded(Body& b) const {
    if (!b.collision || b.sensor) return false;
    Shape a(b);
    auto gravityLength=length(acceleration);
    Vec down=gravityLength>eps ? acceleration*(1/gravityLength) : Vec{0,-1,0};
    for (Body* p:bodies) {
        if (p==&b || !p->collision || p->sensor) continue;
        Contact c;
        if (contact(a,Shape(*p),c) && dot(c.normal,down)>.5 && dot(b.velocity-p->velocity,c.normal)>=-eps)
            return true;
    }
    return false;
}
void World::step(double seconds) {
    if (!(seconds>=0 && seconds<=1)) throw std::invalid_argument("Physics step must be in [0, 1] seconds");
    if (bodies.empty()) return;
    time+=seconds;
    while (time+timestep*1e-9>=timestep) {
        tick(timestep);
        time=std::max(0.,time-timestep);
    }
}
void World::tick(double dt) {
    shapes.clear();
    shapes.reserve(bodies.size());
    double speed=0, width=INFINITY;
    for (auto* b:bodies) {
        shapes.emplace_back(*b);
        const auto& s=shapes.back();
        if (b->type==Type::Static || b->sensor || !b->collision) continue;
        // A body can start at rest and cross a thin surface within one
        // tick. Bound each substep by both endpoint speeds of free motion.
        Vec end=checked(b->velocity+accelerationOf(*b,acceleration)*dt);
        speed=std::max({speed,length(b->velocity),length(end)});
        width=std::min(width,b->sphere ? s.extent[0] : *std::min_element(s.half.begin(),s.half.end()));
    }
    // Bound the extra cost of fast objects. Extremely fast shots can still tunnel.
    int parts=static_cast<int>(std::clamp(std::ceil(speed*dt/std::max(width,eps)),1.,16.));
    for (int i=0;i<parts;++i) solve(dt/parts);
}
void World::solve(double dt) {
    bool hasDynamic=false;
    for(auto& shape:shapes) {
        auto& b=*shape.body;
        if (b.type==Type::Static) continue;
        hasDynamic|=b.inverseMass>0 && b.collision && !b.sensor;
        Vec delta=accelerationOf(b,acceleration)*dt;
        Vec motion=(b.velocity+delta*.5)*dt;
        b.velocity=checked(b.velocity+delta);
        b.transform.pos=checked(b.transform.pos+motion);
        shape.center=shape.center+motion;
    }
    if (!hasDynamic || shapes.size()<2) return;
    auto left=[](const Shape& s){return s.center[0]-s.extent[0];};
    std::sort(shapes.begin(),shapes.end(),[&](const Shape& a,const Shape& b){return left(a)<left(b);});
    // Skip static-static runs without changing the order of contact resolution.
    nextDynamic.resize(shapes.size()+1);
    nextDynamic.back()=shapes.size();
    for (std::size_t i=shapes.size();i--;) {
        const auto& b=*shapes[i].body;
        nextDynamic[i]=b.inverseMass && b.collision && !b.sensor ? i : nextDynamic[i+1];
    }
    pairs.clear();
    for (std::size_t i=0;i<shapes.size();++i) {
        auto& a=shapes[i];
        if (!a.body->collision || a.body->sensor) continue;
        auto next=[&](std::size_t j) { return a.body->inverseMass ? j : nextDynamic[j]; };
        for (std::size_t j=next(i+1);j<shapes.size();j=next(j+1)) {
            auto& b=shapes[j];
            if (left(b)>a.center[0]+a.extent[0]+eps) break;
            if (!b.body->collision || b.body->sensor) continue;
            if (overlaps(a,b)) pairs.emplace_back(i,j);
        }
    }
    for (int iteration=0;iteration<8 && !pairs.empty();++iteration) {
        bool changed=false;
        for (auto [i,j]:pairs) {
            Contact c;
            if (!contact(shapes[i],shapes[j],c)) continue;
            if (c.depth<=1e-10 && dot(shapes[j].body->velocity-shapes[i].body->velocity,c.normal)>=-1e-10)
                continue;
            resolve(shapes[i],shapes[j],c);
            changed=true;
        }
        if (!changed) break;
    }
}
} // namespace blue::physics
