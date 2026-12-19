// No window or Python interpreter needed.
#include "../src/Physics.h"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace blue::physics;
static bool close(double a,double b) { return std::abs(a-b)<1e-5; }
int main() {
    const float points[]={1,2,-3,0,0, 3,4,5,1,1};
    auto bounds=Bounds::fromVertices(points,2,5);
    assert((bounds.center==Vec{2,3,1}) && (bounds.size==Vec{2,2,8}));
    for (int fps:{30,60,120,144,200}) {
        World world;
        Transform t;
        Body ball(t,{},Type::Dynamic,true,2,true,.5,0,false);
        world.attach(ball);
        for(int i=0;i<fps;++i) world.step(1./fps);
        assert(close(t.pos[1],-4.905) && close(ball.velocity[1],-9.81));
        world.detach(ball);
        assert(world.empty());
    }
    World world;
    Transform floorT,boxT,ballT;
    floorT.pos={0,-.5,0};
    floorT.scale={20,1,20};
    boxT.pos={0,2,0};
    ballT.pos={0,4,0};
    Body floor(floorT,{},Type::Static,false,1,false,.7,0,false);
    Body box(boxT,{},Type::Dynamic,false,1,true,.7,0,false);
    Body ball(ballT,{},Type::Dynamic,true,1,true,.7,0,false);
    world.attach(floor); world.attach(box); world.attach(ball);
    for(int i=0;i<10;++i) world.step(1);
    assert(std::abs(boxT.pos[1]-.5)<.0001 && close(ballT.pos[1],1.5));
    assert(world.grounded(box) && world.grounded(ball));
    ball.impulse({0,4,0});
    assert(!world.grounded(ball));
    world.step(.1);
    assert(ballT.pos[1]>1.8);
    world.detach(box);
    ballT.pos={0,2,0};
    ballT.scale={.2f,.2f,.2f};
    ball.setVelocity({0,-100,0});
    floorT.scale={20,.02f,20};
    floorT.pos[1]=-.01;
    world.step(.3);
    assert(close(ballT.pos[1],.1));
    Transform t;
    t.scale={4,.1f,.1f};
    t.rot[2]=45;
    Body bar(t,{},Type::Static,false,1,false,.5,0,false);
    ballT.pos={1,0,0};
    assert(!bar.touches(ball));
    ballT.pos={1,1,0};
    assert(ball.touches(bar) && bar.touches(ball));
    boxT.scale={4,.1f,.1f};
    boxT.rot[2]=45;
    boxT.pos={0,.4,0};
    assert(!box.touches(bar));
    boxT.rot[2]=315;
    assert(box.touches(bar));
    world.detach(floor);
    ballT.scale={1,1,1};
    ballT.pos={0,0,0};
    ball.gravity=false;
    ball.setVelocity({2,0,0});
    ball.restitution=1;
    Transform otherT;
    otherT.pos={2,0,0};
    Body other(otherT,{},Type::Dynamic,true,3,false,.5,0,false);
    world.attach(other);
    world.step(1);
    assert(close(ball.velocity[0],-1) && close(other.velocity[0],1));
    std::cout<<"NATIVE_PHYSICS_OK\n";
}
