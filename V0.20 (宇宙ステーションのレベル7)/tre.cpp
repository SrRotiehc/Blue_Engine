#include <nanobind/nanobind.h>
#include "src/Primitives.h"
#include "src/Physics.h"
#include "src/Animation.h"
#include "src/Skin.h"
#include "src/ShadowRegion.h"
#include <unordered_set>
#include "src/Audio.h"
#include "src/Window.h"
#include "src/Lighting.h"
#include "src/Gpu.h"
#include "TreIcon.h"
#include <bitset>
#include <limits>
#include <cctype>
#include <unordered_map>
#include <cstdint>
#include <nanobind/stl/array.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/tuple.h>
#include <nanobind/stl/vector.h>
namespace py = nanobind;

#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>
#include <iostream>
#include <string>
#include <tuple>
#include <array>
#include <memory>
#include <stdexcept>
#include <cmath>
#include <cstddef>
#include <vector>
#include <algorithm>
#include <chrono>
#include <optional>
#include <sstream>
#include <thread>

// See src/Shaders.h for the camera and reflective shadow passes.
//OpenGL functions that SDL_opengl.h only declares as types (buffers, VAOs and shaders are OpenGL 2.0/3.0).
//They are asked to the driver with SDL_GL_GetProcAddress once the context exists and are called like gl.GenBuffers(...)
using ActiveTextureFn=void (APIENTRY *)(GLenum);
#define GL_FUNCTION_LIST(X) \
    X(ActiveTextureFn,ActiveTexture) \
    X(PFNGLDRAWELEMENTSINSTANCEDPROC,DrawElementsInstanced) \
    X(PFNGLVERTEXATTRIBDIVISORPROC,VertexAttribDivisor) \
    X(PFNGLTEXBUFFERPROC,TexBuffer) \
    X(PFNGLGENFRAMEBUFFERSPROC,GenFramebuffers) \
    X(PFNGLDELETEFRAMEBUFFERSPROC,DeleteFramebuffers) \
    X(PFNGLBINDFRAMEBUFFERPROC,BindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC,FramebufferTexture2D) \
    X(PFNGLDRAWBUFFERSPROC,DrawBuffers) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC,CheckFramebufferStatus) \
    X(PFNGLBLITFRAMEBUFFERPROC,BlitFramebuffer) \
    X(PFNGLGETBUFFERSUBDATAPROC,GetBufferSubData) \
    X(PFNGLGENBUFFERSPROC,GenBuffers) \
    X(PFNGLBINDBUFFERPROC,BindBuffer) \
    X(PFNGLBUFFERDATAPROC,BufferData) \
    X(PFNGLDELETEBUFFERSPROC,DeleteBuffers) \
    X(PFNGLGENVERTEXARRAYSPROC,GenVertexArrays) \
    X(PFNGLBINDVERTEXARRAYPROC,BindVertexArray) \
    X(PFNGLDELETEVERTEXARRAYSPROC,DeleteVertexArrays) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC,EnableVertexAttribArray) \
    X(PFNGLVERTEXATTRIBPOINTERPROC,VertexAttribPointer) \
    X(PFNGLCREATESHADERPROC,CreateShader) \
    X(PFNGLSHADERSOURCEPROC,ShaderSource) \
    X(PFNGLCOMPILESHADERPROC,CompileShader) \
    X(PFNGLGETSHADERIVPROC,GetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC,GetShaderInfoLog) \
    X(PFNGLDELETESHADERPROC,DeleteShader) \
    X(PFNGLCREATEPROGRAMPROC,CreateProgram) \
    X(PFNGLATTACHSHADERPROC,AttachShader) \
    X(PFNGLLINKPROGRAMPROC,LinkProgram) \
    X(PFNGLGETPROGRAMIVPROC,GetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC,GetProgramInfoLog) \
    X(PFNGLDELETEPROGRAMPROC,DeleteProgram) \
    X(PFNGLUSEPROGRAMPROC,UseProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC,GetUniformLocation) \
    X(PFNGLUNIFORM1IPROC,Uniform1i) \
    X(PFNGLUNIFORM1FPROC,Uniform1f) \
    X(PFNGLUNIFORM2FPROC,Uniform2f) \
    X(PFNGLUNIFORM3FPROC,Uniform3f) \
    X(PFNGLUNIFORMMATRIX4FVPROC,UniformMatrix4fv)

struct GLFunctions{
#define X(type,name) type name=nullptr;
    GL_FUNCTION_LIST(X)
#undef X
};
GLFunctions gl;

void loadGLFunctions(){
    std::string missing;
#define X(type,name) gl.name=reinterpret_cast<type>(SDL_GL_GetProcAddress("gl" #name)); if (!gl.name) missing+=" gl" #name;
    GL_FUNCTION_LIST(X)
#undef X
    if (!missing.empty()) throw std::runtime_error("The OpenGL driver does not provide:"+missing+" (OpenGL 3.3 is required)");
}

//A mesh that lives in the GPU memory
//  VBO (vertex buffer):  the vertices, VERTEX_FLOATS floats each: x, y, z, u, v
//  EBO (element buffer): the vertex indices of every triangle (3 per triangle), so shared vertices are stored once
//  VAO (vertex array):   remembers how the VBO is read (which floats are the position and which are the uv) and which EBO goes with it
constexpr int VERTEX_FLOATS = blue::MeshData::stride;
namespace phys = blue::physics;
namespace anim = blue::anim;
// GL names may be recycled. Revisions identify immutable snapshots without
// retaining textures or buffers in the shadow cache.
std::uint64_t nextRevision=0;
struct Mesh{
    std::uint64_t revision=0;
    phys::Bounds bounds;
    GLuint vao=0, vbo=0, ebo=0, normals=0, skinStream=0;
    bool instanced=false;
    GLsizei indexCount=0;
    std::size_t vertexCount=0;
};

//Model submission data. Animation state belongs to the live instance.
struct Batch {
    std::uint32_t first, count;
    GLuint texture;
    std::array<float, 4> color;
    GLuint normalMap=0;
};

using Color = std::array<double,3>;

auto vectorTuple(const Color& rgb) {
    return std::make_tuple(rgb[0], rgb[1], rgb[2]);
}

Color checkColor(const Color& rgb) {
    for (double component : rgb)
        if (!(component >= 0 && component <= 255))
            throw py::value_error("Color components must be between 0 and 255");
    return rgb;
}

template<std::size_t N>
std::array<double,N> finiteValues(std::array<double,N> v) {
    for (double value:v) if (!std::isfinite(value))
        throw py::value_error("Expected finite coordinates");
    return v;
}
blue::Pixel hudPixels(blue::Pixel p,bool size=false) {
    for (double v:p)
        if (!std::isfinite(v) || std::abs(v)>std::numeric_limits<float>::max() || (size && v<0))
            throw py::value_error(size ? "Invalid HUD size" : "Invalid HUD position");
    return p;
}
float hudOpacity(double value) {
    if (!std::isfinite(value)) throw py::value_error("HUD opacity must be finite");
    return float(std::clamp(value,0.,1.));
}

struct MaterialSet {
    std::uint64_t revision=++nextRevision;
    std::vector<Batch> batches;
    std::vector<GLuint> textures;
    ~MaterialSet();
};
struct GpuPose {
    GLuint texture=0,buffer=0;
    phys::Bounds bounds;
    std::uint64_t revision=0;
    bool pending=false;
    void upload(const anim::SkinBinding& layout);
    ~GpuPose();
};
struct RenderStats {
    std::uint64_t draws3D=0,instancedDraws=0,instances=0,hudDraws=0,hudItems=0;
    std::uint64_t shadowPixels=0,shadowDraws=0;
    std::uint64_t gpuPoses=0,cpuPoses=0,poseBytes=0;
} stats,lastStats;
bool gpuSkinning=true,instancing=true,hudBatching=false;
std::size_t maxSkinSlots=0;
GLuint modelStream=0,hudStream=0;
struct Model_set : phys::Transform {
    std::shared_ptr<GpuPose> skin;
    std::shared_ptr<Mesh> mesh;
    Color color{255,255,255};
    std::shared_ptr<MaterialSet> material=std::make_shared<MaterialSet>();
    bool lit=true, castShadow=true, receiveShadow=true;
    bool transparent=false; //true = the alpha channel of the texture is used (transparent pixels), false = alpha is ignored
    bool blank=false;       //plane created with neither .obj nor texture: with transparent=true it is not drawn at all

};

//In case these ever changes
const double pi_val=3.141592653589793;
const double mul_color=0.003921569;

//Engine state (everything the python script controls through the "tre" module)
int w_x=1600;
int w_y=800;
SDL_Window* g_window=nullptr;
SDL_GLContext g_context=nullptr;
bool g_glAlive=false;                  //true while the OpenGL context exists
float g_shade[3]={1.0f,1.0f,1.0f};     //global shade color
bool g_wireframe=false;
std::array<double,3> g_windowColor={0.0,0.0,0.0}; //background color (0-255), changed with windowColor
enum class FrameStage { Pending, Cleared, Drawing };
FrameStage g_frameStage=FrameStage::Pending;
blue::Window win;
#include "src/RenderTargets.h"
void GpuPose::upload(const anim::SkinBinding& layout) {
    bool first=!buffer;
    if (first) gl.GenBuffers(1,&buffer);
    gl.BindBuffer(GL_TEXTURE_BUFFER,buffer);
    auto bytes=layout.palette.size()*sizeof(anim::SkinMatrix);
    gl.BufferData(GL_TEXTURE_BUFFER,GLsizeiptr(bytes),layout.palette.data(),GL_STREAM_DRAW);
    gl.BindBuffer(GL_TEXTURE_BUFFER,0);
    if (first) {
        glGenTextures(1,&texture);
        gl.ActiveTexture(GL_TEXTURE5);
        glBindTexture(GL_TEXTURE_BUFFER,texture);
        gl.TexBuffer(GL_TEXTURE_BUFFER,GL_RGBA32F,buffer);
        glBindTexture(GL_TEXTURE_BUFFER,0);
        gl.ActiveTexture(GL_TEXTURE0);
    }
    if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("Could not upload skin palette");
    ++stats.gpuPoses;
    stats.poseBytes+=bytes;
    pending=false;
}
GpuPose::~GpuPose() {
    if (g_glAlive && texture) glDeleteTextures(1,&texture);
    if (g_glAlive && buffer) gl.DeleteBuffers(1,&buffer);
}
MaterialSet::~MaterialSet() {
    if (g_glAlive && !textures.empty()) glDeleteTextures(GLsizei(textures.size()),textures.data());
}

//Clears the screen with the window color. The python script never has to do it: it happens by itself once per frame,
//at the first render() of the frame (or at flip() if nothing was drawn, so the window still shows its color).
//A frame ends with flip(). The polygon mode of setWireframe is also applied here, so it changes at the start of a frame
void clearFrame(){
    if (g_frameStage!=FrameStage::Pending) return;
    bindScene();
    glClearColor((float)(g_windowColor[0]*mul_color),(float)(g_windowColor[1]*mul_color),(float)(g_windowColor[2]*mul_color),1.0f);
    glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glPolygonMode(GL_FRONT_AND_BACK,g_wireframe?GL_LINE:GL_FILL);
    g_frameStage=FrameStage::Cleared;
}
void beginFrame(){
    if (g_frameStage==FrameStage::Drawing) return;
    clearFrame();
    g_frameStage=FrameStage::Drawing;
}

//---------------- Angles ----------------
//Every angle of the engine goes from 0 to 360 degrees. An angle that is given must be inside that range (360 is the same as 0),
//otherwise it is an error, and an angle that is read is always inside it too (so -30 is read as 330).
//For a negative angle use 360 - x, or x % 360 in python.
//The values of rotate() are NOT angles: they are how much to turn (a speed). They can be negative (turn to the other side)
//and bigger than 360 (more than a full turn), and it is the result that stays from 0 to 360
double wrapAngle(double degrees){
    //(floor instead of fmod: the fmod of glibc 2.38 would make the .so need that glibc version or newer)
    double r=degrees-360.0*std::floor(degrees/360.0);
    return r>=360.0?0.0:r; //a tiny negative angle can round up to exactly 360
}
double checkAngle(double degrees,const std::string& what){
    if (!std::isfinite(degrees) || degrees<0.0 || degrees>360.0){
        std::ostringstream msg;
        msg<<what<<" must be a number from 0 to 360 degrees (got "<<degrees<<"). For a negative angle use 360 - x, or x % 360";
        throw py::value_error(msg.str().c_str());
    }
    return degrees>=360.0?0.0:degrees; //360 is the same as 0
}

//How much to turn in rotate(): any finite number. nan and inf are errors because they would ruin the angle
double checkTurn(double degrees,const std::string& what){
    if (!std::isfinite(degrees)){
        std::ostringstream msg;
        msg<<what<<" must be a finite number (got "<<degrees<<")";
        throw py::value_error(msg.str().c_str());
    }
    return degrees;
}

//Rotation of a model: the three angles are checked before any of them is changed
void setModelRotation(Model_set& d,double x,double y,double z){
    const double v[3]={checkAngle(x,"rotation x"),checkAngle(y,"rotation y"),checkAngle(z,"rotation z")};
    for (int i=0; i<3; i++) d.rot[i]=(float)v[i];
}
void addModelRotation(Model_set& d,double x,double y,double z){
    const double v[3]={checkTurn(x,"rotate x"),checkTurn(y,"rotate y"),checkTurn(z,"rotate z")};
    for (int i=0; i<3; i++) d.rot[i]=(float)wrapAngle(d.rot[i]+wrapAngle(v[i])); //the turn is reduced first, so a huge value is still exact
}

//Camera that the python script moves
struct Camera{
    std::array<double,3> pos={0.0,0.0,5.0}; //x, y, z (starts away from the origin)
    float yaw=0.0f;    //horizontal rotation (degrees)
    float pitch=0.0f;  //vertical rotation (degrees)
    float fov=60.0f;
    bool dirty=true;   //the projection must be rebuilt (fov changed)

    void setPitch(float p){ pitch=p>89.0f?89.0f:(p<-89.0f?-89.0f:p); }
    void rotate(float dyaw,float dpitch){ yaw=(float)wrapAngle(yaw+dyaw); setPitch(pitch+dpitch); }
};
Camera g_camera;

//4x4 matrix in doubles, in the column order OpenGL uses: m[column*4+row]. It starts as the identity.
//The matrices are built in doubles on the CPU (once per model) and converted to float only to be sent to the GPU
struct Mat4{
    double m[16];
    Mat4(){ for (int i=0; i<16; i++) m[i]=(i%5==0)?1.0:0.0; }
    Mat4 operator*(const Mat4& b) const{
        Mat4 r;
        for (int c=0; c<4; c++) for (int row=0; row<4; row++){
            double sum=0.0;
            for (int k=0; k<4; k++) sum+=m[k*4+row]*b.m[c*4+k];
            r.m[c*4+row]=sum;
        }
        return r;
    }
};
Mat4 matScale(double x,double y,double z){ Mat4 r; r.m[0]=x; r.m[5]=y; r.m[10]=z; return r; }
Mat4 matTranslate(double x,double y,double z){ Mat4 r; r.m[12]=x; r.m[13]=y; r.m[14]=z; return r; }
Mat4 matRotX(double deg){ double a=deg*pi_val/180.0, c=cos(a), s=sin(a); Mat4 r; r.m[5]=c; r.m[9]=-s; r.m[6]=s; r.m[10]=c; return r; }
Mat4 matRotY(double deg){ double a=deg*pi_val/180.0, c=cos(a), s=sin(a); Mat4 r; r.m[0]=c; r.m[8]=s; r.m[2]=-s; r.m[10]=c; return r; }
Mat4 matRotZ(double deg){ double a=deg*pi_val/180.0, c=cos(a), s=sin(a); Mat4 r; r.m[0]=c; r.m[4]=-s; r.m[1]=s; r.m[5]=c; return r; }
Mat4 g_proj; //perspective projection (rebuilt by applyProjection when the fov changes)

//Copies a mesh to the GPU: VBO + EBO, and a VAO that describes how to read them. Needs the OpenGL context
//vertexFloats = number of floats in vertexData (VERTEX_FLOATS per vertex), indexCount = number of indices (3 per triangle)
void destroyMesh(Mesh& mesh){
    if (mesh.skinStream) gl.DeleteBuffers(1,&mesh.skinStream);
    if (mesh.normals) gl.DeleteBuffers(1,&mesh.normals);
    if (mesh.ebo!=0) gl.DeleteBuffers(1,&mesh.ebo);
    if (mesh.vbo!=0) gl.DeleteBuffers(1,&mesh.vbo);
    if (mesh.vao!=0) gl.DeleteVertexArrays(1,&mesh.vao);
    mesh=Mesh();
}

bool uploadMesh(Mesh& mesh,const float* vertexData,size_t vertexFloats,const uint32_t* indices,size_t indexCount){
    while (glGetError()!=GL_NO_ERROR){} //forget old errors, so only the ones from this upload are checked
    destroyMesh(mesh);
    gl.GenVertexArrays(1,&mesh.vao);
    gl.GenBuffers(1,&mesh.vbo);
    gl.GenBuffers(1,&mesh.ebo);

    gl.BindVertexArray(mesh.vao); //everything below is recorded in this VAO

    gl.BindBuffer(GL_ARRAY_BUFFER,mesh.vbo);
    gl.BufferData(GL_ARRAY_BUFFER,(GLsizeiptr)(vertexFloats*sizeof(float)),vertexData,GL_STATIC_DRAW);

    gl.BindBuffer(GL_ELEMENT_ARRAY_BUFFER,mesh.ebo); //the VAO remembers which EBO is bound
    gl.BufferData(GL_ELEMENT_ARRAY_BUFFER,(GLsizeiptr)(indexCount*sizeof(uint32_t)),indices,GL_STATIC_DRAW);

    const GLsizei stride=(GLsizei)(VERTEX_FLOATS*sizeof(float));
    gl.EnableVertexAttribArray(0); //location 0 of the vertex shader: position (x,y,z)
    gl.VertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,stride,(const void*)0);
    gl.EnableVertexAttribArray(1); //location 1: texture coordinate (u,v)
    gl.VertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,stride,(const void*)(3*sizeof(float)));

    gl.BindVertexArray(0);
    gl.BindBuffer(GL_ARRAY_BUFFER,0);

    mesh.indexCount=(GLsizei)indexCount;
    mesh.vertexCount=vertexFloats/VERTEX_FLOATS;
    if (glGetError()!=GL_NO_ERROR){ destroyMesh(mesh); return false; }
    return true;
}

#include "src/Shaders.h"

struct Pipeline{
    GLuint program=0;
    GLint uMVP=-1, uTex=-1, uUseTex=-1, uShade=-1, uSurfaceAlpha=-1, uAlphaRange=-1;

    GLint uInstanced=-1,uSkinned=-1;
    GLint uPass,uLightView,uModel,uNormal,uUseNormal,uFilter,uSun,uSky,uGround,uSpecular,uGloss,uNormalStrength,uExposure,uBias,uRadius,uStrength,uIndirect,uBounce;

    static GLuint compile(GLenum type,const char* source){
        GLuint shader=gl.CreateShader(type);
        gl.ShaderSource(shader,1,&source,nullptr);
        gl.CompileShader(shader);
        GLint ok=0;
        gl.GetShaderiv(shader,GL_COMPILE_STATUS,&ok);
        if (!ok){
            char log[2048]; GLsizei len=0;
            gl.GetShaderInfoLog(shader,sizeof(log),&len,log);
            gl.DeleteShader(shader);
            throw std::runtime_error(std::string(type==GL_VERTEX_SHADER?"Vertex":"Fragment")+" shader error: "+std::string(log,len));
        }
        return shader;
    }

    //Compiles and links a vertex shader and a fragment shader into a program (used by the 3D pipeline and by the HUD pipeline)
    static GLuint makeProgram(const char* vertexSource,const char* fragmentSource){
        GLuint vs=compile(GL_VERTEX_SHADER,vertexSource);
        GLuint fs=0;
        try{ fs=compile(GL_FRAGMENT_SHADER,fragmentSource); }
        catch(...){ gl.DeleteShader(vs); throw; }

        GLuint prog=gl.CreateProgram();
        gl.AttachShader(prog,vs);
        gl.AttachShader(prog,fs);
        gl.LinkProgram(prog);
        gl.DeleteShader(vs); //the program keeps them until it is deleted
        gl.DeleteShader(fs);
        GLint ok=0;
        gl.GetProgramiv(prog,GL_LINK_STATUS,&ok);
        if (!ok){
            char log[2048]; GLsizei len=0;
            gl.GetProgramInfoLog(prog,sizeof(log),&len,log);
            gl.DeleteProgram(prog);
            throw std::runtime_error("Shader link error: "+std::string(log,len));
        }
        return prog;
    }

    void build(bool opaque=false){
        std::string source=FRAGMENT_SHADER_SRC;
        if (opaque) source.insert(source.find('\n')+1,"#define OPAQUE\n");
        program=makeProgram(VERTEX_SHADER_SRC,source.c_str());

        uMVP=gl.GetUniformLocation(program,"uMVP");
        uTex=gl.GetUniformLocation(program,"uTex");
        uUseTex=gl.GetUniformLocation(program,"uUseTex");
        uShade=gl.GetUniformLocation(program,"uShade");
        uSurfaceAlpha=gl.GetUniformLocation(program,"uSurfaceAlpha");
        uAlphaRange=gl.GetUniformLocation(program,"uAlphaRange");

        gl.UseProgram(program);
        gl.Uniform1i(uTex,0);
        gl.Uniform1i(gl.GetUniformLocation(program,"uNormals"),1);
        gl.Uniform1i(gl.GetUniformLocation(program,"uDepth"),2);
        gl.Uniform1i(gl.GetUniformLocation(program,"uFlux"),3);
        gl.Uniform1i(gl.GetUniformLocation(program,"uFacing"),4);
        gl.Uniform1i(gl.GetUniformLocation(program,"uPalette"),5);
        uInstanced=gl.GetUniformLocation(program,"uInstanced");
        uSkinned=gl.GetUniformLocation(program,"uSkinned");
        uPass=gl.GetUniformLocation(program,"uPass");
        uLightView=gl.GetUniformLocation(program,"uLightView");
        uModel=gl.GetUniformLocation(program,"uModel");
        uNormal=gl.GetUniformLocation(program,"uNormal");
        uUseNormal=gl.GetUniformLocation(program,"uUseNormal");
        uFilter=gl.GetUniformLocation(program,"uFilter");
        uSun=gl.GetUniformLocation(program,"uSun");
        uSky=gl.GetUniformLocation(program,"uSky");
        uGround=gl.GetUniformLocation(program,"uGround");
        uSpecular=gl.GetUniformLocation(program,"uSpecular");
        uGloss=gl.GetUniformLocation(program,"uGloss");
        uNormalStrength=gl.GetUniformLocation(program,"uNormalStrength");
        uExposure=gl.GetUniformLocation(program,"uExposure");
        uBias=gl.GetUniformLocation(program,"uBias");
        uRadius=gl.GetUniformLocation(program,"uRadius");
        uStrength=gl.GetUniformLocation(program,"uStrength");
        uIndirect=gl.GetUniformLocation(program,"uIndirect");
        uBounce=gl.GetUniformLocation(program,"uBounce");
    }

    void use(){ gl.UseProgram(program); }
    void destroy(){ if (program!=0 && g_context) gl.DeleteProgram(program); program=0; }
};
Pipeline g_pipeline,g_opaque;

//The HUD pipeline: draws 2D images over the screen. It is separate from the 3D pipeline because a HUD is not a 3D model:
//The CPU supplies the center after pivot rotation. The vertex shader transforms
//the four shared corners in pixels before converting them to OpenGL coordinates.
const char* HUD_VERTEX_SHADER_SRC=R"GLSL(#version 330 core
layout(location=1) in vec2 aCorner; //corner of the image: (0,0) = top-left, (1,1) = bottom-right
#ifdef BATCHED
layout(location=2) in vec4 aRect;
layout(location=3) in vec4 aRotationFlags;
layout(location=4) in vec4 aColor;
layout(location=5) in vec4 aCorners;
layout(location=6) in vec2 aLast;
flat out vec2 uSize;
flat out int uShape, uUseAlpha;
flat out vec3 uTint;
flat out float uOpacity;
flat out vec2 uCorners[3];
#else
uniform vec2 uCenter; //transformed center in window pixels, Y down
uniform vec2 uSize;   //size in pixels
uniform int uShape;
uniform vec2 uRot;    //cosine and sine of the rotation (counterclockwise) around the center of the image
#endif
uniform vec2 uScreen; //size of the window in pixels
out vec2 vUV;
void main(){
#ifdef BATCHED
    vec2 uCenter=aRect.xy, uRot=aRotationFlags.xy;
    uSize=aRect.zw;
    uShape=int(aRotationFlags.z);
    uUseAlpha=int(aRotationFlags.w);
    uTint=aColor.xyz;
    uOpacity=aColor.w;
    uCorners[0]=aCorners.xy;
    uCorners[1]=aCorners.zw;
    uCorners[2]=aLast;
#endif
    // Include a one-pixel fringe for antialiasing polygon and stroke boundaries.
    float pad=(uShape==1 || uShape==3 || uShape>=5) ? 1.0 : 0.0;
    vec2 local=(aCorner-0.5)*(uSize+2.0*pad);
    vec2 turned=vec2(local.x*uRot.x+local.y*uRot.y, local.y*uRot.x-local.x*uRot.y); //counterclockwise on a screen where y goes down
    vec2 pixel=uCenter+turned;
    gl_Position=vec4(pixel.x/uScreen.x*2.0-1.0, 1.0-pixel.y/uScreen.y*2.0, 0.0, 1.0);
    vUV=aCorner+(2.0*aCorner-1.0)*pad/uSize;
}
)GLSL";

const char* HUD_FRAGMENT_SHADER_SRC=R"GLSL(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
#ifdef BATCHED
flat in float uOpacity;
flat in int uUseAlpha, uShape;
flat in vec3 uTint;
flat in vec2 uSize;
flat in vec2 uCorners[3];
#else
uniform float uOpacity; //0..1, multiplies the alpha
uniform int uUseAlpha;
uniform int uShape; // blue::HudShape, 0 selects an image
uniform vec3 uTint;
uniform vec2 uSize;
uniform vec2 uCorners[3]; // normalized within the polygon bounds
#endif
out vec4 FragColor;

float cross2(vec2 a, vec2 b) {
    return a.x*b.y-a.y*b.x;
}
float edgeDistance(vec2 a, vec2 b, vec2 p) {
    return cross2(b-a,p-a)/max(length(b-a),0.00001);
}

// Work in local pixels to preserve line width and circular caps after rotation.
float coverage(){
    float d;
    float minimumWidth=1.0;
    if (uShape==3) {
        vec2 a=uCorners[0]*uSize, b=uCorners[1]*uSize, c=uCorners[2]*uSize;
        vec2 p=vUV*uSize;
        float side=-sign(cross2(b-a,c-a));
        if (side==0.0) return 0.0;
        d=max(side*edgeDistance(a,b,p),max(side*edgeDistance(b,c,p),side*edgeDistance(c,a,p)));
    } else if (uShape==1 || uShape==5 || uShape==6) {
        // Squares and lines have straight edges. Capsules use round ends.
        float radius=uShape==6 ? 0.5*min(uSize.x,uSize.y) : 0.0;
        vec2 q=abs((vUV-0.5)*uSize)-0.5*uSize+radius;
        d=length(max(q,vec2(0)))+min(max(q.x,q.y),0.0)-radius;
    } else {
        minimumWidth=0.00001;
        float r=length(vUV*2.0-1.0);
        d=uShape==4 ? max(r-1.0,0.68-r) : r-1.0;
    }
    return clamp(0.5-d/max(fwidth(d),minimumWidth),0.0,1.0);
}
void main(){
    if (uShape==0) {
        vec4 color=texture(uTex,vUV);
        FragColor=vec4(color.rgb*uTint,(uUseAlpha!=0?color.a:1.0)*uOpacity);
    } else {
        FragColor=vec4(uTint,coverage()*uOpacity);
    }
}
)GLSL";

struct HudPipeline{
    GLuint program=0;
    GLint uCenter=-1, uSize=-1, uRot=-1, uScreen=-1, uTex=-1, uOpacity=-1, uUseAlpha=-1, uShape=-1, uTint=-1;
    GLint uCorners[3]={-1,-1,-1};

    void build(bool batch=false){
        std::string vs=HUD_VERTEX_SHADER_SRC,fs=HUD_FRAGMENT_SHADER_SRC;
        if (batch) {
            vs.insert(vs.find('\n')+1,"#define BATCHED\n");
            fs.insert(fs.find('\n')+1,"#define BATCHED\n");
        }
        program=Pipeline::makeProgram(vs.c_str(),fs.c_str());
        uCenter=gl.GetUniformLocation(program,"uCenter");
        uSize=gl.GetUniformLocation(program,"uSize");
        uRot=gl.GetUniformLocation(program,"uRot");
        uScreen=gl.GetUniformLocation(program,"uScreen");
        uTex=gl.GetUniformLocation(program,"uTex");
        uOpacity=gl.GetUniformLocation(program,"uOpacity");
        uUseAlpha=gl.GetUniformLocation(program,"uUseAlpha");
        uShape=gl.GetUniformLocation(program,"uShape");
        uTint=gl.GetUniformLocation(program,"uTint");
        for (int i=0; i<3; ++i) {
            const std::string name = "uCorners[" + std::to_string(i) + "]";
            uCorners[i] = gl.GetUniformLocation(program, name.c_str());
        }
        gl.UseProgram(program);
        gl.Uniform1i(uTex,0); //the image is always on texture unit 0
    }
    void use(){ gl.UseProgram(program); }
    void destroy(){ if (program!=0 && g_context) gl.DeleteProgram(program); program=0; }
};
HudPipeline g_hudPipeline,g_hudBatch;
Mesh g_hudQuad; //the square that every HUD is drawn with: 4 vertices and 2 triangles, created once in start()

// External images and embedded textures both arrive in top-down RGBA8.
unsigned textureLimit() {
    GLint limit = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &limit);
    if (limit <= 0) throw std::runtime_error("No texture storage available");
    return static_cast<unsigned>(limit);
}

GLuint uploadImage(const blue::Image& image, GLint wrap, const std::string& path) {
    while (glGetError() != GL_NO_ERROR) {}
    GLuint id = 0;
    glGenTextures(1, &id);
    if (!id) throw std::runtime_error("Could not allocate a texture: " + path);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.width, image.height, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, image.rgba.data());
    if (glGetError() != GL_NO_ERROR) {
        glDeleteTextures(1, &id);
        throw std::runtime_error("Could not upload the texture: " + path);
    }
    return id;
}

void loadTextureInto(const std::string& path, GLuint& texture, int& width, int& height, GLint wrap) {
    const auto image = blue::loadImage(path, textureLimit());
    texture = uploadImage(image, wrap, path);
    width = image.width;
    height = image.height;
}

// A model owns its textures. Geometry can be shared by many instances.
std::shared_ptr<Mesh> uploadModelMesh(const blue::MeshData& data, const std::string& name,
                                      const std::vector<uint32_t>* elements=nullptr) {
    const auto& indices=elements ? *elements : data.indices;
    std::shared_ptr<Mesh> mesh(new Mesh, [](Mesh* m) {
        if (g_glAlive) destroyMesh(*m);
        delete m;
    });
    if (!uploadMesh(*mesh, data.vertices.data(), data.vertices.size(),
                    indices.data(), indices.size()))
        throw std::runtime_error("Could not upload the model: " + name);
    mesh->revision=++nextRevision;
    mesh->bounds=phys::Bounds::fromVertices(data.vertices.data(),data.vertices.size()/VERTEX_FLOATS,VERTEX_FLOATS);
    if (!data.normals.empty()) {
        if (data.normals.size()!=data.vertices.size()/VERTEX_FLOATS)
            throw std::runtime_error("Inconsistent vertex normals");
        gl.BindVertexArray(mesh->vao);
        gl.GenBuffers(1,&mesh->normals);
        gl.BindBuffer(GL_ARRAY_BUFFER,mesh->normals);
        gl.BufferData(GL_ARRAY_BUFFER,GLsizeiptr(data.normals.size()*sizeof(data.normals[0])),
                      data.normals.data(),GL_STATIC_DRAW);
        gl.EnableVertexAttribArray(2);
        gl.VertexAttribPointer(2,3,GL_FLOAT,GL_FALSE,sizeof(data.normals[0]),nullptr);
        gl.BindVertexArray(0);
        gl.BindBuffer(GL_ARRAY_BUFFER,0);
        if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("Could not upload vertex normals");
    }
    return mesh;
}

void loadModel(const std::string& path, Model_set& model, const std::string& overridePath,
               std::shared_ptr<anim::Rig>& rig,std::unique_ptr<anim::Player>& player) {
    auto mesh = blue::loadMesh(path, overridePath.empty());
    model.mesh = uploadModelMesh(mesh, path);
    rig=std::move(mesh.rig);
    if (rig && (!rig->clips.empty() || !rig->joints.empty())) {
        blue::MeshData geometry;
        geometry.vertices=std::move(mesh.vertices);
        geometry.normals=std::move(mesh.normals);
        geometry.indices=std::move(mesh.indices);
        player=std::make_unique<anim::Player>(std::move(geometry),std::move(*rig));
        rig.reset();
    }
    const auto limit = textureLimit();
    const GLint wrap = mesh.tiles ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    std::unordered_map<std::string, GLuint> cache;
    model.material->textures.reserve(2*mesh.surfaces.size()+2);
    auto resolve = [&](const blue::TextureRef& source) -> GLuint {
        auto [it, fresh] = cache.try_emplace(source.key, 0);
        if (!fresh) return it->second;
        try {
            if (source.raw.width) {
                if (unsigned(source.raw.width)>limit || unsigned(source.raw.height)>limit)
                    throw std::runtime_error("Embedded texture exceeds the GPU size limit");
                it->second = uploadImage(source.raw, wrap, source.key);
            } else {
                auto img = source.encoded.empty() ? blue::loadImage(source.key, limit)
                                                  : blue::decodeImage(source.encoded, limit);
                it->second = uploadImage(img, wrap, source.key);
            }
            model.material->textures.push_back(it->second);
        } catch (const std::runtime_error& e) {
            // A missing optional texture should not discard valid geometry.
            std::cerr << "Drawing without a texture (" << source.key << "): " << e.what() << '\n';
        }
        return it->second;
    };
    blue::TextureRef replacement;
    replacement.key = overridePath;
    for (auto& range : mesh.ranges) {
        const auto& surface = mesh.surfaces.at(range.surface);
        const auto* ref = overridePath.empty() ? surface.texture.get() : &replacement;
        GLuint id = ref && range.hasUV ? resolve(*ref) : 0;
        GLuint normal=range.hasUV && surface.normalMap ? resolve(*surface.normalMap) : 0;
        if (!model.material->batches.empty()) {
            auto& last = model.material->batches.back();
            if (last.texture == id && last.normalMap == normal && last.color == surface.color && last.first+last.count == range.first) {
                last.count += range.count;
                continue;
            }
        }
        model.material->batches.push_back({range.first, range.count, id, surface.color, normal});
    }
}

// Reuse the immutable VAO and buffers until the last instance is unloaded.
// A weak cache cannot keep geometry alive across quit() and a new GL context.
std::shared_ptr<Mesh> primitiveMesh(blue::Primitive kind, float aspect) {
    static std::unordered_map<blue::Primitive, std::weak_ptr<Mesh>> cache;
    if (aspect != 1) {
        // Only the original loadModel(texture=...) plane follows the image aspect.
        auto plane = blue::makePrimitive(blue::Primitive::Plane);
        for (size_t i=0; i<plane.vertices.size(); i+=VERTEX_FLOATS) plane.vertices[i] *= aspect;
        return uploadModelMesh(plane, "image plane");
    }
    auto& entry = cache[kind];
    if (auto mesh = entry.lock()) return mesh;
    auto mesh = uploadModelMesh(blue::makePrimitive(kind), "primitive");
    entry = mesh;
    return mesh;
}

void applyProjection();
blue::Lighting lighting;

// State captured at render() time. GPU geometry and materials are shared
// across submissions, including temporary models released before flip().
using ClipMatrix=std::array<float,16>;
struct Submission {
    Model_set model;
    std::array<float,3> shade;
    Mat4 transform,normal;
    ClipMatrix cameraClip,lightClip;
    bool visible,caster;
};
std::vector<Submission> scene;
struct View {
    Camera camera;
    Mat4 projection,vp,light,lightVP;
    bool active=false,opaque=true,lit=false;
} view;

// Check equality of the actual inputs in submission order. No pointer or
// hash comparison can accidentally match a released or overwritten buffer.
struct Caster {
    std::uint64_t geometry,material;
    phys::Transform pose;
    Color color;
    std::array<float,3> shade;
    bool transparent;
    blue::ShadowRegion region;
    bool operator==(const Caster& b) const {
        return geometry==b.geometry && material==b.material && transparent==b.transparent &&
               pose.pos==b.pose.pos && pose.rot==b.pose.rot && pose.scale==b.pose.scale &&
               color==b.color && shade==b.shade;
    }
};
struct ShadowCache {
    std::vector<Caster> last,current;
    Color origin{};
    bool valid=false;
} shadows;

// Separate conservative tests for the camera and the light. Project the
// local bounds in homogeneous coordinates, without dividing by w. This also
// works for rotated, nonuniform and near-plane crossing geometry.
bool inVolume(const Mat4& clip,const phys::Bounds& box,ClipMatrix& out,
              blue::ShadowRegion* region=nullptr) {
    for (int i=0;i<16;++i) out[i]=float(clip.m[i]);
    double center[4],radius[4];
    for (int i=0;i<4;++i) {
        center[i]=out[i+12];
        radius[i]=1e-6*(1+std::abs(out[i+12]));
        for (int j=0;j<3;++j) {
            double a=out[4*j+i];
            center[i]+=a*box.center[j];
            radius[i]+=std::abs(a)*(.500001*box.size[j]+1e-6*std::abs(box.center[j]));
        }
    }
    double w=center[3]+radius[3];
    for (int i=0;i<3;++i) if (std::abs(center[i])>w+radius[i]) return false;
    if (region) *region=blue::ShadowRegion::project(center,radius,lighting.size);
    return true;
}

void sendMatrix(GLint uniform,const Mat4& m) {
    float f[16];
    for (int i=0;i<16;++i) f[i]=float(m.m[i]);
    gl.UniformMatrix4fv(uniform,1,GL_FALSE,f);
}
void bindTexture(int unit,GLuint id) {
    gl.ActiveTexture(GL_TEXTURE0+unit);
    glBindTexture(GL_TEXTURE_2D,id);
}

// World coordinates projected into an orthonormal light basis. Snap the
// lateral translation to shadow texels to keep stationary silhouettes stable.
Mat4 lightBasis(const Camera& camera) {
    auto d=lighting.direction;
    double norm=std::sqrt(double(d[0])*d[0]+double(d[1])*d[1]+double(d[2])*d[2]);
    double x=d[0]/norm,y=d[1]/norm,z=d[2]/norm;
    double length=std::hypot(x,z);
    double u=length>1e-8 ? z/length : 1, v=length>1e-8 ? -x/length : 0;
    Mat4 r;
    r.m[0]=u; r.m[4]=0; r.m[8]=v;
    r.m[1]=y*v; r.m[5]=z*u-x*v; r.m[9]=-y*u;
    r.m[2]=x; r.m[6]=y; r.m[10]=z;
    double step=2.*lighting.distance/lighting.size;
    for (int i=0;i<2;++i) {
        double p=r.m[i]*camera.pos[0]+r.m[i+4]*camera.pos[1]+r.m[i+8]*camera.pos[2];
        r.m[i+12]=p-std::round(p/step)*step;
    }
    return r;
}

void setupLighting(Pipeline& p) {
    auto& s=lighting;
    auto rgb=[](GLint location,blue::Lighting::Vector c,float gain) {
        gl.Uniform3f(location,c[0]*gain/255,c[1]*gain/255,c[2]*gain/255);
    };
    rgb(p.uSun,s.sun,s.intensity);
    rgb(p.uSky,s.sky,s.ambient);
    rgb(p.uGround,s.ground,s.ambient);
    gl.Uniform1f(p.uSpecular,s.specular);
    gl.Uniform1f(p.uGloss,s.shininess);
    gl.Uniform1f(p.uNormalStrength,s.normalStrength);
    gl.Uniform1f(p.uExposure,s.exposure);
    gl.Uniform1f(p.uBias,s.bias);
    gl.Uniform1f(p.uRadius,s.distance);
    gl.Uniform1f(p.uIndirect,s.indirect);
    gl.Uniform1f(p.uBounce,s.bounceRadius);
    gl.Uniform1i(p.uFilter,s.filter);
}

#include "src/Instances.h"

// 0 unlit, 1 reflective shadow map, 2 forward lighting, 3 depth only.
void drawSubmission(const Submission& item,int pass,Pipeline& p,GLsizei countInstances) {
    auto& m=item.model;
    bool lightPass=pass==1 || pass==3;
    gl.Uniform1i(p.uPass,pass);
    gl.Uniform1i(p.uSkinned,m.skin?1:0);
    if (m.skin) {
        gl.ActiveTexture(GL_TEXTURE5);
        glBindTexture(GL_TEXTURE_BUFFER,m.skin->texture);
    }
    gl.Uniform1i(p.uInstanced,countInstances?1:0);
    if (!countInstances) gl.UniformMatrix4fv(p.uMVP,1,GL_FALSE,(lightPass?item.lightClip:item.cameraClip).data());
    if (pass==1 || pass==2) {
        if (!countInstances) {
            sendMatrix(p.uModel,item.transform);
            sendMatrix(p.uNormal,item.normal);
        }
        gl.Uniform1f(p.uStrength,m.receiveShadow && lighting.shadows ? lighting.strength : 0.f);
    }
    gl.BindVertexArray(m.mesh->vao);
    auto ranges=[&](float low,float high) {
        gl.Uniform2f(p.uAlphaRange,low,high);
        for (auto& b:m.material->batches) {
            float rgb[3];
            for (int i=0;i<3;++i) rgb[i]=float(item.shade[i]*b.color[i]*m.color[i]/255);
            gl.Uniform3f(p.uShade,rgb[0],rgb[1],rgb[2]);
            gl.Uniform1f(p.uSurfaceAlpha,b.color[3]);
            gl.Uniform1i(p.uUseTex,b.texture!=0);
            bool mapped=(pass==1 || pass==2) && lighting.normalMaps && b.normalMap;
            gl.Uniform1i(p.uUseNormal,mapped);
            if (mapped) bindTexture(1,b.normalMap);
            bindTexture(0,b.texture);
            // A single material can cover a replacement topology. The mesh is
            // snapshotted with each submission, including its index count.
            GLsizei count=m.material->batches.size()==1 ? m.mesh->indexCount : GLsizei(b.count);
            const auto* start=reinterpret_cast<const void*>(std::uintptr_t(b.first)*sizeof(std::uint32_t));
            ++stats.draws3D;
            if (countInstances) {
                ++stats.instancedDraws;
                stats.instances+=countInstances;
                gl.DrawElementsInstanced(GL_TRIANGLES,count,GL_UNSIGNED_INT,start,countInstances);
            } else glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_INT,start);
        }
    };
    if (!m.transparent) ranges(-1.f,2.f);
    else if (lightPass) ranges(0.5f,2.f);
    else {
        ranges(0.99f,2.f);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        ranges(0.01f,0.99f);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
}

void drawPass(Pipeline& p,int lightPass) {
    const bool light=lightPass!=0;
    auto selected=[&](const Submission& sub){ return light ? sub.caster : sub.visible; };
    for (std::size_t i=0;i<scene.size();) {
        const auto& first=scene[i++];
        if (!selected(first)) continue;
        const auto& m=first.model;
        bool canBatch=instancing && !m.transparent && m.material->batches.size()==1;
        instanceData.clear();
        if (canBatch) {
            while (i<scene.size() && instanceData.size()<batchLimit) {
                const auto& next=scene[i];
                if (selected(next)) {
                    if (!compatible(m,next.model,light)) break;
                    if (instanceData.empty()) queueInstance(first,light);
                    queueInstance(next,light);
                }
                ++i;
            }
        }
        if (!instanceData.empty()) uploadInstances(*m.mesh);
        drawSubmission(first,light?lightPass:(lighting.enabled && m.lit?2:0),p,
                       GLsizei(instanceData.size()));
    }
}

void flushScene() {
    view.active=false;
    if (scene.empty()) return;
    auto& p=view.opaque?g_opaque:g_pipeline;
    p.use();
    if (view.lit) {
        setupLighting(p);
        sendMatrix(p.uLightView,view.light);
    }
    if (view.lit && lighting.needsMap()) {
        const int size=lighting.size;
        const blue::ShadowRegion full{0,0,size,size};
        auto region=(!shadows.valid || shadows.origin!=view.camera.pos)
                  ? full : blue::shadowDamage(shadows.last,shadows.current);
        if (region.area()) {
            shadows.valid=false;
            bool depthOnly=lighting.indirect==0;
            lightTarget.resize(lighting.size,lighting.size,true,depthOnly);
            for (int unit=2;unit<=4;++unit) bindTexture(unit,0);
            gl.ActiveTexture(GL_TEXTURE0);
            lightTarget.bind();
            glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
            // A small change needs only the covered part of the map. Replay
            // every intersecting caster in original order, including the floor.
            const bool partial=region.area()<full.area()*3/4;
            if (partial) {
                std::size_t index=0;
                for (auto& item:scene) if (item.caster)
                    item.caster=region.overlaps(shadows.current[index++].region);
                glEnable(GL_SCISSOR_TEST);
                glScissor(region.left,region.bottom,region.width(),region.height());
            }
            glClear(GL_DEPTH_BUFFER_BIT);
            stats.shadowPixels+=partial?region.area():full.area();
            auto before=stats.draws3D;
            drawPass(p,depthOnly?3:1);
            stats.shadowDraws+=stats.draws3D-before;
            if (partial) glDisable(GL_SCISSOR_TEST);
            bindScene();
            glPolygonMode(GL_FRONT_AND_BACK,g_wireframe?GL_LINE:GL_FILL);
            shadows.last.swap(shadows.current);
            shadows.origin=view.camera.pos;
            shadows.valid=true;
        }
        bindTexture(2,lightTarget.depth);
        bindTexture(3,lightTarget.color);
        bindTexture(4,lightTarget.facing);
    }
    drawPass(p,0);
    gl.BindVertexArray(0);
    gl.ActiveTexture(GL_TEXTURE0);
    scene.clear();
    shadows.current.clear();
}

void flushHud();
void drawModel(Model_set& m,const anim::SkinBinding* layout,bool defer=false) {
    if (!g_glAlive) return;
    // Keep background readback valid without locking the resolution on an empty draw.
    if (!m.mesh) { clearFrame(); return; }
    flushHud();
    beginFrame();
    if (m.blank && m.transparent) return;
    if (g_camera.dirty) applyProjection();
    const auto& c=view.camera;
    if (view.active && (c.pos!=g_camera.pos || c.yaw!=g_camera.yaw || c.pitch!=g_camera.pitch ||
        c.fov!=g_camera.fov || view.projection.m[0]!=g_proj.m[0])) flushScene();
    if (!view.active) {
        view.camera=g_camera;
        view.projection=g_proj;
        view.vp=g_proj*matRotX(c.pitch)*matRotY(c.yaw);
        if (lighting.enabled) view.light=lightBasis(c);
        if (lighting.needsMap()) {
            double s=1./lighting.distance;
            view.lightVP=matScale(s,s,-0.5*s)*view.light;
        }
        view.active=view.opaque=true;
        view.lit=false;
    }
    Mat4 rotation=matRotZ(m.rot[2])*matRotY(m.rot[1])*matRotX(m.rot[0]);
    Mat4 model=matTranslate(m.pos[0]-c.pos[0],m.pos[1]-c.pos[1],m.pos[2]-c.pos[2])
              *rotation*matScale(m.scale[0],m.scale[1],m.scale[2]);
    ClipMatrix cameraClip{},lightClip{};
    const auto& bounds=m.skin?m.skin->bounds:m.mesh->bounds;
    bool visible=inVolume(view.vp*model,bounds,cameraClip);
    blue::ShadowRegion region;
    bool caster=lighting.needsMap() && m.castShadow && inVolume(view.lightVP*model,bounds,lightClip,&region);
    if (!visible && !caster) return;
    // Evaluate bounds before streaming. Keep offscreen poses pending until
    // one copy needs them in the camera or light volume.
    if (m.skin && m.skin->pending) m.skin->upload(*layout);
    std::array<float,3> shade={g_shade[0],g_shade[1],g_shade[2]};
    Mat4 normal;
    if (lighting.enabled) normal=rotation*matScale(1./m.scale[0],1./m.scale[1],1./m.scale[2]);
    scene.push_back({m,shade,model,normal,cameraClip,lightClip,visible,caster});
    if (caster) shadows.current.push_back({m.skin?m.skin->revision:m.mesh->revision,m.material->revision,m,m.color,shade,m.transparent,region});
    view.lit|=visible && lighting.enabled && m.lit;
    view.opaque&=!m.transparent;
    if (!lighting.enabled && !defer) flushScene();
}

//---------------- HUD: 2D images over the screen ----------------
//A HUD is not a 3D model: it has no vertices of its own, ignores the camera and the depth buffer, and goes through its own
//pipeline (g_hudPipeline). Coordinates are window pixels with (0,0) at the top-left and y going down, the same as mousePosXY()
struct Hud_set : blue::HudGeometry {
    GLuint texture=0;             // image only, shapes use the shared quad directly
    Color color{255,255,255};
    int imgW=0, imgH=0;           //size of the image in pixels
    float opacity=1.0f;           //0 = invisible, 1 = as the image is
    bool transparent=true;        //the alpha channel of the image counts (false = the image is drawn opaque)
};

//Draws the HUD over what is already on the screen, with one draw call. It is drawn in the order of the render() calls:
//what is rendered later is on top, so render the HUD after the 3D models of the frame
struct HudInstance {
    float rect[4],rotationFlags[4],color[4],corners[6];
};
std::vector<HudInstance> hudItems;
GLuint hudTexture=0;

void beginHudDraw(GLuint texture) {
    glDisable(GL_DEPTH_TEST);
    glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    gl.ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,texture);
    gl.BindVertexArray(g_hudQuad.vao);
}
void endHudDraw() {
    gl.BindVertexArray(0);
    glDisable(GL_BLEND);
    glPolygonMode(GL_FRONT_AND_BACK,g_wireframe?GL_LINE:GL_FILL);
    glEnable(GL_DEPTH_TEST);
    ++stats.hudDraws;
}
void flushHud() {
    if (hudItems.empty()) return;
    g_hudBatch.use();
    gl.Uniform2f(g_hudBatch.uScreen,float(w_x),float(w_y));
    beginHudDraw(hudTexture);
    gl.BindBuffer(GL_ARRAY_BUFFER,hudStream);
    gl.BufferData(GL_ARRAY_BUFFER,GLsizeiptr(hudItems.size()*sizeof(HudInstance)),
                  hudItems.data(),GL_STREAM_DRAW);
    if (!g_hudQuad.instanced) {
        attribute(2,4,sizeof(HudInstance),offsetof(HudInstance,rect));
        attribute(3,4,sizeof(HudInstance),offsetof(HudInstance,rotationFlags));
        attribute(4,4,sizeof(HudInstance),offsetof(HudInstance,color));
        attribute(5,4,sizeof(HudInstance),offsetof(HudInstance,corners));
        attribute(6,2,sizeof(HudInstance),offsetof(HudInstance,corners)+4*sizeof(float));
        g_hudQuad.instanced=true;
    }
    gl.BindBuffer(GL_ARRAY_BUFFER,0);
    gl.DrawElementsInstanced(GL_TRIANGLES,g_hudQuad.indexCount,GL_UNSIGNED_INT,nullptr,
                             GLsizei(hudItems.size()));
    stats.hudItems+=hudItems.size();
    hudItems.clear();
    endHudDraw();
}
void drawHud(const Hud_set& h,bool forceBatch=false){
    if (!g_glAlive) return;
    if ((h.texture==0 && h.shape==blue::HudShape::Image) || g_hudQuad.vao==0) {
        clearFrame();
        return;
    }
    beginFrame();
    double w=h.size[0], hgt=h.size[1];
    if (w<=0.0 || hgt<=0.0 || h.opacity<=0.0f) return; //nothing to see

    const auto t=h.transform();
    // The quad includes a one-pixel antialiasing fringe. Rotate the padded
    // extents around the actual pivot before rejecting an offscreen HUD.
    double dx=std::abs(t.cosine)*(.5*w+1)+std::abs(t.sine)*(.5*hgt+1);
    double dy=std::abs(t.sine)*(.5*w+1)+std::abs(t.cosine)*(.5*hgt+1);
    if (t.center[0]+dx<0 || t.center[0]-dx>w_x ||
        t.center[1]+dy<0 || t.center[1]-dy>w_y) return;
    if (hudItems.empty()) flushScene();
    if (hudBatching || forceBatch) {
        if (hudTexture!=h.texture || hudItems.size()>=batchLimit) flushHud();
        hudTexture=h.texture;
        HudInstance item{{float(t.center[0]),float(t.center[1]),float(w),float(hgt)},
                         {float(t.cosine),float(t.sine),float(static_cast<int>(h.shape)),float(h.transparent)},
                         {float(h.color[0]/255),float(h.color[1]/255),float(h.color[2]/255),h.opacity},{}};
        if (h.shape==blue::HudShape::Polygon) for (int i=0;i<3;++i)
            for (int j=0;j<2;++j) item.corners[2*i+j]=float(h.corners[i][j]);
        hudItems.push_back(item);
        return;
    }
    g_hudPipeline.use();
    gl.Uniform2f(g_hudPipeline.uCenter,(float)t.center[0],(float)t.center[1]);
    gl.Uniform2f(g_hudPipeline.uSize,(float)w,(float)hgt);
    gl.Uniform2f(g_hudPipeline.uRot,(float)t.cosine,(float)t.sine);
    gl.Uniform2f(g_hudPipeline.uScreen,(float)w_x,(float)w_y);
    gl.Uniform1f(g_hudPipeline.uOpacity,h.opacity);
    gl.Uniform1i(g_hudPipeline.uUseAlpha,h.transparent?1:0);
    gl.Uniform1i(g_hudPipeline.uShape, static_cast<int>(h.shape));
    if (h.shape == blue::HudShape::Polygon) {
        for (int i=0; i<3; ++i)
            gl.Uniform2f(g_hudPipeline.uCorners[i], float(h.corners[i][0]), float(h.corners[i][1]));
    }
    gl.Uniform3f(g_hudPipeline.uTint, float(h.color[0]/255), float(h.color[1]/255), float(h.color[2]/255));

    beginHudDraw(h.texture);
    glDrawElements(GL_TRIANGLES,g_hudQuad.indexCount,GL_UNSIGNED_INT,nullptr);
    ++stats.hudItems;
    endHudDraw();
}

//Positive = multiplies, negative = divides (-2 means half the size), 0 = keeps the original size
bool validScale(float s) {
    return s>0 && std::isfinite(s) && std::isfinite(1.f/s);
}
float scaleFactor(float s){
    if (s==0.0f) return 1.0f;
    const float result=s>0 ? s : 1.f/(-s);
    if (!validScale(result)) throw py::value_error("Invalid model scale");
    return result;
}

//A model that python holds. Its texture is freed when python releases it or when the engine quits
phys::World physicsWorld;
bool physicsAuto=true, physicsStepped=false;

// Only static geometry needs a one-time readback, on its first edit or clip.
// It stays GPU-only when used as before. GL_COPY_READ_BUFFER leaves the VAO intact.
blue::MeshData readGeometry(const Mesh& mesh) {
    while (glGetError()!=GL_NO_ERROR) {}
    blue::MeshData data;
    auto read=[&](GLuint id,auto& target,std::size_t count) {
        target.resize(count);
        gl.BindBuffer(GL_COPY_READ_BUFFER,id);
        gl.GetBufferSubData(GL_COPY_READ_BUFFER,0,GLsizeiptr(count*sizeof(target[0])),target.data());
        gl.BindBuffer(GL_COPY_READ_BUFFER,0);
        if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("Could not read geometry");
    };
    read(mesh.vbo,data.vertices,mesh.vertexCount*VERTEX_FLOATS);
    read(mesh.ebo,data.indices,mesh.indexCount);
    if (mesh.normals) read(mesh.normals,data.normals,mesh.vertexCount);
    return data;
}
std::unordered_set<anim::Player*> playingClips;

class Model{
public:
    Model_set data;
    bool sphereMesh=false;
    std::unique_ptr<phys::Body> body;
    std::shared_ptr<anim::Rig> rig;
    std::unique_ptr<anim::Player> player;
    bool autoSize=true,autoCenter=true;
    const anim::Rig& skeleton() const {
        if (!data.mesh) throw std::runtime_error("Model was unloaded");
        static const anim::Rig empty;
        return player ? player->skeleton() : (rig ? *rig : empty);
    }
    anim::Player& animation() {
        if (!data.mesh || !g_glAlive) throw std::runtime_error("Model was unloaded");
        if (!player) {
            auto source=readGeometry(*data.mesh);
            player=std::make_unique<anim::Player>(std::move(source),rig?std::move(*rig):anim::Rig{});
            player->upload=false;
            rig.reset();
        }
        return *player;
    }
    phys::Bounds bounds() const {
        if (!player) return data.mesh->bounds;
        const auto& v=player->source().vertices;
        return phys::Bounds::fromVertices(v.data(),v.size()/VERTEX_FLOATS,VERTEX_FLOATS);
    }
    void meshEdited() {
        // resetMesh() can also be a no-op while a culled pose is pending.
        if (data.skin && data.skin->pending) player->upload=true;
        binding.reset();
        cpuOnly=false;
        if (!body || (!autoSize && !autoCenter)) return;
        auto box=bounds();
        if (autoSize) body->local.size=box.size;
        if (autoCenter) body->local.center=box.center;
    }
    std::unique_ptr<anim::SkinBinding> binding;
    bool cpuOnly=false;

    bool prepareSkin() {
        if (!gpuSkinning || cpuOnly) return false;
        if (!binding) {
            auto layout=std::make_unique<anim::SkinBinding>();
            std::vector<anim::SkinVertex> vertices;
            if (!layout->build(*player,maxSkinSlots,vertices)) {
                cpuOnly=true;
                return false;
            }
            // Never attach per-instance joint weights to a shared primitive.
            auto base=uploadModelMesh(player->source(),"bind mesh");
            gl.BindVertexArray(base->vao);
            gl.GenBuffers(1,&base->skinStream);
            gl.BindBuffer(GL_ARRAY_BUFFER,base->skinStream);
            gl.BufferData(GL_ARRAY_BUFFER,GLsizeiptr(vertices.size()*sizeof(vertices[0])),
                          vertices.data(),GL_STATIC_DRAW);
            for (GLuint j=0;j<2;++j) {
                gl.EnableVertexAttribArray(3+j);
                gl.VertexAttribPointer(3+j,4,GL_FLOAT,GL_FALSE,sizeof(anim::SkinVertex),
                    reinterpret_cast<const void*>(j*offsetof(anim::SkinVertex,weights)));
            }
            gl.BindVertexArray(0);
            gl.BindBuffer(GL_ARRAY_BUFFER,0);
            if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("Could not bind skin attributes");
            data.mesh=std::move(base);
            binding=std::move(layout);
        }
        bool changed=false;
        const auto bounds=binding->update(*player,&changed);
        if (!changed && data.skin) {
            player->topology=player->upload=false;
            return true;
        }
        // Snapshot a different palette if render() already queued an earlier
        // pose of this model. The immutable bind mesh is shared by both.
        if (!data.skin || !data.skin.unique()) data.skin=std::make_shared<GpuPose>();
        auto& pose=*data.skin;
        pose.bounds=bounds;
        pose.revision=++nextRevision;
        pose.pending=true;
        player->topology=player->upload=false;
        return true;
    }
    void syncPose() {
        if (!player || !player->upload) return;
        if (prepareSkin()) return;
        if (data.skin) {
            data.skin.reset();
            binding.reset();
            player->topology=true;
        }
        const auto& pose=player->result();
        ++stats.cpuPoses;
        stats.poseBytes+=pose.vertices.size()*sizeof(float)+pose.normals.size()*sizeof(anim::Vec);
        auto& mesh=data.mesh;
        if (player->topology || !mesh.unique()) {
            // Never change the primitive cache or a pose already queued for drawing.
            mesh=uploadModelMesh(pose,"animated mesh",&player->source().indices);
        } else {
            auto stream=[](GLuint id,const auto& buffer) {
                gl.BindBuffer(GL_ARRAY_BUFFER,id);
                gl.BufferData(GL_ARRAY_BUFFER,GLsizeiptr(buffer.size()*sizeof(buffer[0])),
                              buffer.data(),GL_STREAM_DRAW);
            };
            mesh->bounds=phys::Bounds::fromVertices(pose.vertices.data(),mesh->vertexCount,VERTEX_FLOATS);
            mesh->revision=++nextRevision;
            stream(mesh->vbo,pose.vertices);
            stream(mesh->normals,pose.normals);
            gl.BindBuffer(GL_ARRAY_BUFFER,0);
            if (glGetError()!=GL_NO_ERROR) throw std::runtime_error("Could not update pose");
        }
        player->topology=player->upload=false;
    }

    phys::Body& physics() {
        if (!body) throw std::runtime_error("Call model.addPhysics() on a loaded model first");
        return *body;
    }
    void removePhysics() {
        if (body) physicsWorld.detach(*body);
        body.reset();
    }
    void addPhysics(const std::string& kind,const std::string& collider,double mass,bool gravity,
                    double friction,double restitution,bool sensor,
                    const std::optional<phys::Vec>& size,const std::optional<phys::Vec>& offset) {
        if (!data.mesh || !g_glAlive) throw std::runtime_error("Cannot attach physics to an unloaded model");
        if (body) throw std::runtime_error("Remove the current physics body before replacing it");
        phys::Type type;
        if (kind=="dynamic") type=phys::Type::Dynamic;
        else if (kind=="static") type=phys::Type::Static;
        else if (kind=="kinematic") type=phys::Type::Kinematic;
        else throw py::value_error("Expected dynamic, static or kinematic");
        if (collider!="auto" && collider!="box" && collider!="sphere")
            throw py::value_error("Expected auto, box or sphere");
        auto bounds=this->bounds();
        if (size) {
            for (double x:*size) if (!(x>0)) throw py::value_error("Collider dimensions must be positive");
            bounds.size=*size;
        }
        if (offset) bounds.center=*offset;
        bool sphere=collider=="sphere" || (collider=="auto" && sphereMesh);
        auto next=std::make_unique<phys::Body>(data,bounds,type,sphere,mass,gravity,friction,restitution,sensor);
        (void)phys::Shape(*next);
        physicsWorld.attach(*next);
        autoSize=!size;
        autoCenter=!offset;
        body=std::move(next);
    }

    Model()=default;
    Model(const Model&)=delete;
    Model& operator=(const Model&)=delete;
    ~Model(){ unload(); }

    void render(){ syncPose(); drawModel(data,binding.get()); }

    //Textures belong to the model. The final owner releases the shared buffers.
    //After this the model is not drawn anymore
    void unload(){
        removePhysics();
        if (player) playingClips.erase(player.get());
        player.reset();
        binding.reset();
        data.skin.reset();
        rig.reset();
        data.material.reset();
        data.mesh.reset();
    }
};
std::vector<std::weak_ptr<Model>> g_models; //every model that was loaded, so quit() can free them
size_t g_modelsPruneAt=64;                  //when g_models reaches this size the entries of released models are removed

//A HUD that python holds (a 2D image over the screen). Its texture is freed when python releases it or when the engine quits
class Hud{
public:
    Hud_set data;

    Hud()=default;
    Hud(const Hud&)=delete;
    Hud& operator=(const Hud&)=delete;
    ~Hud(){ unload(); }

    void render(){ drawHud(data); }

    //Frees the image from the GPU (only possible while the OpenGL context exists). After this the HUD is not drawn anymore
    void unload(){
        if (g_glAlive && data.texture!=0) {
            if (data.texture==hudTexture) flushHud();
            glDeleteTextures(1,&data.texture);
        }
        data.texture=0;
        data.shape=blue::HudShape::Image;
    }
};
std::vector<std::weak_ptr<Hud>> g_huds;     //every HUD that was loaded, so quit() can free them
size_t g_hudsPruneAt=64;

//Python frees a model (or a HUD) when nothing refers to it anymore, but its entry in the list stays until it is removed here.
//Without this the list (and the memory of everything that was ever created) would grow forever.
//It only runs when the list doubles, so the cost per loaded object stays tiny
template<class T>
void forgetReleased(std::vector<std::weak_ptr<T>>& list,size_t& pruneAt){
    if (list.size()<pruneAt) return;
    list.erase(std::remove_if(list.begin(),list.end(),[](const std::weak_ptr<T>& w){ return w.expired(); }),list.end());
    pruneAt=std::max<size_t>(64,list.size()*2);
}
void forgetReleasedModels(){ forgetReleased(g_models,g_modelsPruneAt); }
void forgetReleasedHuds(){ forgetReleased(g_huds,g_hudsPruneAt); }

//Scale from python: one number (all directions) or three numbers (x,y,z)
void setScaleFrom(Model_set& d,const py::object& o){
    if (py::isinstance<py::sequence>(o)){
        auto v=py::cast<std::array<float,3>>(o);
        d.scale={scaleFactor(v[0]),scaleFactor(v[1]),scaleFactor(v[2])};
    }else{
        float s=scaleFactor(py::cast<float>(o));
        d.scale[0]=s; d.scale[1]=s; d.scale[2]=s;
    }
}

void requireGL(){
    if (!g_glAlive) throw std::runtime_error("The engine is not running: call tre.start() first");
}

//Rebuilds the perspective projection matrix (60 degrees fov by default)
void applyProjection(){
    double aspect=(double)w_x/w_y, nearP=0.1, farP=5000.0;
    double top=nearP*tan(g_camera.fov*pi_val/360.0);
    double right=top*aspect;
    Mat4 p;
    p.m[0]=nearP/right;
    p.m[5]=nearP/top;
    p.m[10]=-(farP+nearP)/(farP-nearP);
    p.m[14]=-2.0*farP*nearP/(farP-nearP);
    p.m[11]=-1.0;
    p.m[15]=0.0;
    g_proj=p;
    g_camera.dirty=false;
}

//Functions exposed to Python

//Frame rate: -1 = the default (vsync: the monitor refresh rate), 0 = no limit, above 0 = limit in frames per second
double g_targetFps=-1.0;
std::chrono::steady_clock::time_point g_nextFrame=std::chrono::steady_clock::now();

//Vsync only in the default mode: with a limit (or no limit) it is off, so the limit can be above the monitor refresh rate
void applyFrameSettings(){
    if (g_context) SDL_GL_SetSwapInterval(g_targetFps<0?1:0);
    g_nextFrame=std::chrono::steady_clock::now();
}

//Waits so that frames do not start faster than g_targetFps (called after each flip)
void limitFrameRate(){
    if (g_targetFps<=0) return;
    using clock=std::chrono::steady_clock;
    g_nextFrame+=std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(1.0/g_targetFps));
    if (g_nextFrame<=clock::now()){ g_nextFrame=clock::now(); return; } //already late: do not try to catch up
    // setFPS can change the next deadline from another Python thread.
    const auto deadline=g_nextFrame;
    py::gil_scoped_release release;
    std::this_thread::sleep_until(deadline-std::chrono::microseconds(500));
    while (clock::now()<deadline){} //the last half millisecond is waited in a loop, because sleeping is not that precise
}

//Closes the OpenGL context and the window
void destroyWindow(){
    if (g_context){ SDL_GL_DeleteContext(g_context); g_context=nullptr; }
    if (g_window){ SDL_DestroyWindow(g_window); g_window=nullptr; }
}

//Reads the real size of the window (it changes when the player resizes it or goes fullscreen) and adapts the drawing to it
void updateWindowSize(){
    flushHud();
    int w=0,h=0;
    SDL_GL_GetDrawableSize(g_window,&w,&h);
    if (sceneTarget.fbo) { w=sceneTarget.width; h=sceneTarget.height; }
    if (w>0 && h>0){ w_x=w; w_y=h; }   //a minimized window can report 0
    glViewport(0,0,w_x,w_y);
    g_camera.dirty=true;               //the projection depends on the proportion of the window
}

void setResolution(int width,int height) {
    requireGL();
    if (g_frameStage==FrameStage::Drawing) throw std::runtime_error("Set resolution before drawing the frame");
    if (!width && !height) sceneTarget.destroy();
    else sceneTarget.resize(width,height,false);
    updateWindowSize();
    bindScene();
    g_frameStage=FrameStage::Pending;
}
void configureLighting(const blue::Lighting& config) {
    requireGL();
    flushScene();
    shadows.valid=false;
    if (!config.needsMap() || config.size!=lighting.size ||
        (config.indirect==0)!=(lighting.indirect==0)) lightTarget.destroy();
    lighting=config;
}

//The square that every HUD is drawn with. Its "uv" are the corners (0,0) top-left .. (1,1) bottom-right of the image
void makeHudQuad(){
    const float vertices[4*VERTEX_FLOATS]={
        //x    y    z     u     v
        0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
        1.0f, 0.0f, 0.0f, 1.0f, 0.0f,
        1.0f, 1.0f, 0.0f, 1.0f, 1.0f,
        0.0f, 1.0f, 0.0f, 0.0f, 1.0f
    };
    const uint32_t indices[6]={0,1,2, 0,2,3};
    if (!uploadMesh(g_hudQuad,vertices,4*VERTEX_FLOATS,indices,6)) throw std::runtime_error("The GPU could not store the HUD quad");
}

void setWindowIcon(blue::Image image) {
    auto surface=SDL_CreateRGBSurfaceWithFormatFrom(image.rgba.data(),image.width,image.height,32,
                                                   image.width*4,SDL_PIXELFORMAT_RGBA32);
    if (!surface) throw std::runtime_error(SDL_GetError());
    SDL_SetWindowIcon(g_window,surface);
    SDL_FreeSurface(surface);
}

//Creates the window and the OpenGL context (3.3 core: there is no fixed pipeline, everything goes through the shaders)
void engineInit(int width,int height,const std::string& title,bool resizable,
                const std::string& mode="windowed",int monitor=0,bool maximized=false,
                bool bordered=true,int refresh=0){
    if (g_glAlive) throw std::runtime_error("tre.start was already called");
    lighting=blue::Lighting::read("lighting.txt",true);
    w_x=width; w_y=height;
    if (mode!="exclusive" || width || height) blue::Window::validate({width,height});
    if (maximized && mode!="windowed") throw py::value_error("Maximize requires windowed mode");
    win={};
    win.resizable=resizable;
    win.bordered=bordered;
    g_frameStage=FrameStage::Pending;

    if (SDL_Init(SDL_INIT_VIDEO)!=0) throw std::runtime_error(std::string("SDL error: ")+SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24); //Depth buffer for 3D

    try{
        blue::Window::bounds(monitor);
        if (mode=="exclusive" && !width && !height) {
            auto desktop=blue::Window::select(monitor,{});
            w_x=desktop.w;
            w_y=desktop.h;
        }
        auto center=SDL_WINDOWPOS_CENTERED_DISPLAY(monitor);
        g_window=SDL_CreateWindow(title.c_str(),center,center,w_x,w_y,SDL_WINDOW_OPENGL|SDL_WINDOW_SHOWN|
                                 (resizable?SDL_WINDOW_RESIZABLE:0)|(bordered?0:SDL_WINDOW_BORDERLESS)|
                                 (maximized?SDL_WINDOW_MAXIMIZED:0));
        if (!g_window) throw std::runtime_error(std::string("Window error: ")+SDL_GetError());
        win.handle=g_window;
        setWindowIcon(blue::decodePng(blue::Bytes(treIcon, treIcon+sizeof(treIcon)),64));
        win.change(mode,{mode=="exclusive"?width:0,mode=="exclusive"?height:0,refresh},monitor);
        g_context=SDL_GL_CreateContext(g_window);
        if (!g_context) throw std::runtime_error(std::string("Context error (OpenGL 3.3 is required): ")+SDL_GetError());
        applyFrameSettings(); //Vsync, unless setFPS was used

        loadGLFunctions();
        g_pipeline.build();
        g_opaque.build(true);
        g_hudPipeline.build();
        g_hudBatch.build(true);
        makeHudQuad();
        GLint texels=0;
        glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE,&texels);
        maxSkinSlots=std::size_t(std::max(texels,0))/6;
        gl.GenBuffers(1,&modelStream);
        gl.GenBuffers(1,&hudStream);
    }catch(...){
        destroyMesh(g_hudQuad);
        g_hudPipeline.destroy(); g_hudBatch.destroy();
        g_pipeline.destroy(); g_opaque.destroy();
        destroyWindow();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        throw;
    }
    updateWindowSize(); //the real size of the window
    glEnable(GL_DEPTH_TEST);

    g_glAlive=true;
    applyProjection();
}

//Frees the models and closes the window. Safe to call more than once
void engineQuit(){
    blue::audio::shutdown();
    scene.clear();
    hudItems.clear();
    instanceData.clear();
    stats=lastStats={};
    gpuSkinning=instancing=true;
    hudBatching=false;
    if (modelStream) gl.DeleteBuffers(1,&modelStream);
    if (hudStream) gl.DeleteBuffers(1,&hudStream);
    modelStream=hudStream=0;
    view={};
    shadows={};
    sceneTarget.destroy();
    lightTarget.destroy();
    for (auto& w: g_models) if (auto m=w.lock()) m->unload();
    g_models.clear();
    playingClips.clear();
    physicsWorld={};
    physicsAuto=true;
    physicsStepped=false;
    g_modelsPruneAt=64;
    for (auto& w: g_huds) if (auto h=w.lock()) h->unload();
    g_huds.clear();
    g_hudsPruneAt=64;
    if (g_glAlive) destroyMesh(g_hudQuad); else g_hudQuad=Mesh();
    g_hudPipeline.destroy(); g_hudBatch.destroy();
    g_pipeline.destroy(); g_opaque.destroy();
    g_glAlive=false;
    g_frameStage=FrameStage::Pending;
    win={};
    if (g_window) {
        destroyWindow();
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
}

void toggleFullscreen(){
    win.toggle();
    updateWindowSize();
}

// Only the optional _pollRaw() compatibility call constructs Python event tuples.
// Normal game frames accumulate SDL events directly in fixed-size native storage.
struct FrameInput {
    std::bitset<SDL_NUM_SCANCODES> keys;
    std::bitset<6> buttons;
    std::int64_t x = 0, y = 0, scrollX = 0, scrollY = 0;
};
struct FrameState {
    FrameInput input;
    bool stopped = false;
    double delta = 0;
    Uint64 last = 0;
};
FrameState frame;

void pollEvents(FrameInput* input, py::list* raw) {
    requireGL();
    auto emit = [raw](const char* kind, std::int64_t a, std::int64_t b) {
        if (raw) raw->append(py::make_tuple(kind, a, b));
    };
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_QUIT:
                if (input) frame.stopped = true;
                emit("quit", 0, 0);
                break;
            case SDL_KEYDOWN: {
                const auto& key = event.key.keysym;
                bool altEnter = key.scancode == SDL_SCANCODE_RETURN && (key.mod & KMOD_ALT);
                if (!event.key.repeat) {
                    if (g_window && (key.scancode == SDL_SCANCODE_F11 || altEnter)) toggleFullscreen();
                    if (input && unsigned(key.scancode) < SDL_NUM_SCANCODES) input->keys.set(key.scancode);
                }
                emit("keydown", key.scancode, event.key.repeat);
                break;
            }
            case SDL_KEYUP: emit("keyup", event.key.keysym.scancode, 0); break;
            case SDL_WINDOWEVENT:
                if (g_window && event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED) {
                    win.resized();
                    updateWindowSize();
                }
                break;
            case SDL_MOUSEMOTION:
                if (input) { input->x += event.motion.xrel; input->y += event.motion.yrel; }
                emit("mouse", event.motion.xrel, event.motion.yrel);
                break;
            case SDL_MOUSEBUTTONDOWN:
                if (input && event.button.button <= 5) input->buttons.set(event.button.button);
                emit("mousebuttondown", event.button.button, 0);
                break;
            case SDL_MOUSEWHEEL: {
                std::int64_t sign = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
                auto x = sign * event.wheel.x, y = sign * event.wheel.y;
                if (input) { input->scrollX += x; input->scrollY += y; }
                emit("wheel", x, y);
                break;
            }
            case SDL_DROPFILE: case SDL_DROPTEXT: SDL_free(event.drop.file); break;
        }
    }
}

py::list engineRawEvents() {
    py::list raw;
    pollEvents(nullptr, &raw);
    return raw;
}

void updateFrame(bool first) {
    frame.input = {};
    pollEvents(&frame.input, nullptr);
    auto now = SDL_GetPerformanceCounter();
    frame.delta = first ? 1.0/60.0 :
        std::min(0.1, double(now - frame.last) / double(SDL_GetPerformanceFrequency()));
    frame.last = now;
}

int mouseButton(const py::object& button) {
    if (py::isinstance<py::str>(button)) {
        auto name = py::cast<std::string>(button);
        auto whitespace = " \t\n\r\v\f";
        name.erase(0, name.find_first_not_of(whitespace));
        name.erase(name.find_last_not_of(whitespace) + 1);
        for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (name.size() >= 7 && name.compare(name.size()-7, 7, " button") == 0)
            name.resize(name.size()-7);
        static const char* names[] = {"left", "middle", "right", "x1", "x2"};
        for (int i=0; i<5; ++i) if (name == names[i]) return i+1;
        throw py::value_error(("Unknown mouse button: " + name).c_str());
    }
    if (py::isinstance<py::bool_>(button) || !PyIndex_Check(button.ptr()))
        throw py::type_error("Mouse button must be a name or an integer from 1 to 5");
    auto n = py::steal<py::object>(PyNumber_Index(button.ptr()));
    if (!n.is_valid()) throw py::python_error();
    int overflow = 0;
    long value = PyLong_AsLongAndOverflow(n.ptr(), &overflow);
    if (overflow || value < 1 || value > 5) throw py::value_error("Mouse button must be from 1 to 5");
    return int(value);
}

//True while the key with this SDL scancode is held down
bool engineKeyHeld(int scancode){
    requireGL();
    if (scancode<=0 || scancode>=SDL_NUM_SCANCODES) return false;
    return SDL_GetKeyboardState(NULL)[scancode]!=0;
}

//SDL scancode of a key name ("w", "space", "escape", "left shift"...), 0 if the name is unknown
int engineScancode(const std::string& name){ return (int)SDL_GetScancodeFromName(name.c_str()); }

int keyCode(const std::string& name) {
    static std::unordered_map<std::string,int> keys;
    auto it = keys.find(name);
    if (it != keys.end()) return it->second;
    int code = engineScancode(name);
    if (code <= 0 || code >= SDL_NUM_SCANCODES)
        throw py::value_error(("Unknown key name: " + name).c_str());
    if (keys.size() < SDL_NUM_SCANCODES) keys.emplace(name, code);
    return code;
}

bool engineMouseHeld(int button){
    requireGL();
    if (button<1 || button>5) return false;
    return (SDL_GetMouseState(nullptr,nullptr)&SDL_BUTTON(button))!=0;
}

std::tuple<int,int> engineMousePosXY(){
    requireGL();
    int x=0,y=0;
    SDL_GetMouseState(&x,&y);
    int w,h;
    SDL_GetWindowSize(g_window,&w,&h);
    if (w>0 && h>0) {
        auto r=presentation(w,h);
        x=int(std::floor(double(x-r.x)*w_x/r.w));
        y=int(std::floor(double(y-(h-r.h-r.y))*w_y/r.h));
    }
    return std::make_tuple(x,y);
}

void engineSetMouseCapture(bool on){ requireGL(); SDL_SetRelativeMouseMode(on?SDL_TRUE:SDL_FALSE); }
bool engineMouseCaptured(){ requireGL(); return SDL_GetRelativeMouseMode()==SDL_TRUE; }

//Sets the color of the window background (0-255 each). The screen is cleared automatically with it at the start of every frame.
//It can be called before start(); inside a frame it is used from the next frame
void engineWindowColor(std::array<double,3> color){
    g_windowColor=finiteValues(color);
}

//Shows what was drawn
void engineFlip(){
    blue::audio::collectFinished();
    requireGL();
    beginFrame(); //a frame where nothing was drawn still shows the window color
    flushScene();
    flushHud();
    lastStats=stats;
    stats={};
    presentScene();
    glFlush();
    SDL_GL_SwapWindow(g_window);
    g_frameStage=FrameStage::Pending;
    limitFrameRate();
}

//Sets the frame rate: a number = limit in frames per second, 0 = no limit, nothing = the default (vsync)
//It can be called before or after start()
void engineSetFPS(const py::object& fps){
    if (fps.is_none()){
        g_targetFps=-1.0;
    }else{
        if (py::isinstance<py::bool_>(fps) || !PyNumber_Check(fps.ptr()))
            throw py::type_error("setFPS needs a number (frames per second), 0 for no limit, or no value for the default (vsync)");
        double value=py::cast<double>(fps);
        if (!std::isfinite(value) || value<0.0)
            throw py::value_error("setFPS needs a number >= 0 (0 = no limit)");
        using Clock=std::chrono::steady_clock;
        if (value>0 && 1.0/value>=std::chrono::duration<double>(Clock::duration::max()/2).count())
            throw py::value_error("Frame interval exceeds the clock range");
        g_targetFps=value;
    }
    applyFrameSettings();
}

//Versions used by ver(). The OpenGL ones only exist after start(): None before it
#if defined(__clang__)
#define TRE_COMPILER __VERSION__
#elif defined(__GNUC__)
#define TRE_COMPILER "GCC " __VERSION__
#else
#define TRE_COMPILER "unknown compiler"
#endif
py::dict engineVersions(){
    py::dict d;
    SDL_version linked;   SDL_GetVersion(&linked);   //the SDL that is running
    SDL_version compiled; SDL_VERSION(&compiled);    //the SDL of the headers used to build this file
    d["sdl_linked"]=py::make_tuple((int)linked.major,(int)linked.minor,(int)linked.patch);
    d["sdl_compiled"]=py::make_tuple((int)compiled.major,(int)compiled.minor,(int)compiled.patch);
    d["engine"]="V0.20 (宇宙ステーションのレベル7)";
    d["nanobind"]=py::make_tuple(NB_VERSION_MAJOR,NB_VERSION_MINOR,NB_VERSION_PATCH);
    d["compiler"]=std::string(TRE_COMPILER);
    d["cpp"]=(long)__cplusplus;
    auto gl=[](GLenum name)->py::object{
        const GLubyte* s=glGetString(name);
        return s?py::object(py::str(reinterpret_cast<const char*>(s))):py::object(py::none());
    };
    d["opengl"]=g_glAlive?gl(GL_VERSION):py::object(py::none());
    d["glsl"]=g_glAlive?gl(GL_SHADING_LANGUAGE_VERSION):py::object(py::none());
    d["renderer"]=g_glAlive?gl(GL_RENDERER):py::object(py::none());
    d["vendor"]=g_glAlive?gl(GL_VENDOR):py::object(py::none());
    return d;
}

void printVersions() {
    auto info = engineVersions();
    py::object print = py::module_::import_("builtins").attr("print");
    auto dotted = [](py::tuple parts) {
        return std::to_string(py::cast<int>(parts[0])) + "." +
               std::to_string(py::cast<int>(parts[1])) + "." +
               std::to_string(py::cast<int>(parts[2]));
    };
    print("TheRottenEngine (TRE)", info["engine"]);
    std::string version = Py_GetVersion();
    print("  Python    ", version.substr(0, version.find(' ')), "(CPython)");
    print("  nanobind  ", dotted(info["nanobind"]));
    print("  SDL2      ", dotted(info["sdl_linked"]), "(running) |", dotted(info["sdl_compiled"]), "(built with)");
    if (g_glAlive) print("  OpenGL    ", info["opengl"], "| GLSL", info["glsl"], "|", info["renderer"]);
    else print("  OpenGL     available after start()");
    print("  C++       ", int(__cplusplus / 100 % 100), "built with", info["compiler"]);
}

//Name of the GPU that OpenGL is really using, for example "NVIDIA GeForce RTX 3060/PCIe/SSE2".
//Something like "llvmpipe" means that the CPU is drawing instead of a graphics card
std::string engineGpuName(){
    requireGL();
    const GLubyte* name=glGetString(GL_RENDERER);
    return name?std::string(reinterpret_cast<const char*>(name)):std::string("unknown");
}

//Loads a model (and its texture, if any) to memory
//If obj is empty but texture is not, it creates a flat plane (like a sheet of paper) with that texture
//If both are empty, it creates a blank 1x1 plane (shade color). With transparent=true that plane is invisible
//transparent=true makes the alpha channel of the texture count (PNG with transparent areas); false ignores it
std::shared_ptr<Model> engineLoadModel(const std::string& obj,const std::string& texture,
                                       std::array<double,3> pos,const py::object& scale,std::array<double,3> rotation,bool transparent, Color color,
                                       const std::string& normalMap,bool lit,bool castShadow,bool receiveShadow){
    requireGL();
    auto md=std::make_shared<Model>();
    if (obj.find('\0')!=std::string::npos || texture.find('\0')!=std::string::npos ||
        normalMap.find('\0')!=std::string::npos)
        throw py::value_error("Model and texture paths cannot contain null characters");
    md->data.pos=finiteValues(pos);
    setModelRotation(md->data,rotation[0],rotation[1],rotation[2]); //0 to 360 each, otherwise ValueError
    setScaleFrom(md->data,scale);
    md->data.transparent=transparent;

    auto& data = md->data;
    data.lit=lit;
    data.castShadow=castShadow;
    data.receiveShadow=receiveShadow;
    data.color = checkColor(color);
    auto kind = obj.empty() ? blue::Primitive::Plane : blue::modelPrimitive(obj);
    md->sphereMesh=kind==blue::Primitive::Sphere;
    if (kind == blue::Primitive::File) {
        loadModel(obj, data, texture,md->rig,md->player);
    } else {
        data.blank = obj.empty() && texture.empty();
        float aspect = 1;
        if (!texture.empty()) {
            int w=0, h=0;
            data.material->textures.emplace_back(0);
            loadTextureInto(texture, data.material->textures.back(), w, h, GL_CLAMP_TO_EDGE);
            if (obj.empty()) aspect = float(w)/h;
        }
        data.mesh = primitiveMesh(kind, aspect);
        data.material->batches.push_back({0, static_cast<std::uint32_t>(data.mesh->indexCount),
                                data.material->textures.empty() ? 0u : data.material->textures.front(), {1,1,1,1}});
    }

    if (!normalMap.empty()) {
        auto& material=*data.material;
        material.textures.emplace_back(0);
        int w=0,h=0;
        loadTextureInto(normalMap,material.textures.back(),w,h,GL_REPEAT);
        for (auto& batch:material.batches) batch.normalMap=material.textures.back();
    }
    forgetReleasedModels();
    g_models.push_back(md);
    return md;
}

// Validate both parameters before committing either one.
void setHudRotation(blue::HudGeometry& h, double degrees, const std::optional<blue::Pixel>& pivot) {
    double value = checkAngle(degrees, "rotation");
    if (pivot) h.setPivot(*pivot);
    h.rot = value;
}

// Update point geometry before explicit transform overrides. All callers work
// on a temporary or a new HUD, so an invalid update leaves the live object intact.
void updateHudBounds(Hud_set& d, const std::optional<blue::Pixel>& pos,
                     const std::optional<blue::Pixel>& size, const std::optional<double>& rotation,
                     const std::optional<blue::HudPoints>& points, const std::optional<double>& thickness,
                     const std::optional<blue::Pixel>& pivot, bool initial = false) {
    if (points) d.setPoints(*points);
    else if (initial && d.shape == blue::HudShape::Polygon)
        throw py::value_error("loadHud('polygon') requires points=[(x1,y1), (x2,y2), (x3,y3)]");
    if (initial && points) {
        d.imgW = static_cast<int>(std::ceil(d.size[0]));
        d.imgH = static_cast<int>(std::ceil(d.size[1]));
    }
    if (size) d.size=hudPixels(*size,true);
    if (thickness) {
        d.setThickness(*thickness);
        if (initial) d.imgH = static_cast<int>(std::ceil(*thickness));
    }
    if (initial && !points) d.pos = {0,0};
    if (pos) d.pos = hudPixels(*pos);
    if (rotation || pivot) setHudRotation(d, rotation.value_or(d.rot), pivot);
}

// A shape uses the same pixel space, transforms and draw order as a HUD image.
std::shared_ptr<Hud> engineLoadHud(const std::string& image, const std::optional<blue::Pixel>& pos,
                                   const std::optional<blue::Pixel>& size, double rotation,
                                   double opacity, bool transparent, Color color,
                                   const std::optional<blue::HudPoints>& points,
                                   const std::optional<double>& thickness,
                                   const std::optional<blue::Pixel>& pivot) {
    requireGL();
    if (image.empty()) throw std::runtime_error("loadHud needs an image path or a shape name");
    auto hud = std::make_shared<Hud>();
    Hud_set& d = hud->data;
    d.color = checkColor(color);
    const auto preset = blue::hudPrimitive(image);
    d.shape = preset.shape;
    if (d.shape == blue::HudShape::Image) {
        loadTextureInto(image, d.texture, d.imgW, d.imgH, GL_CLAMP_TO_EDGE);
    } else {
        d.imgW = preset.width;
        d.imgH = preset.height;
    }
    d.size = {double(d.imgW), double(d.imgH)};
    updateHudBounds(d, pos, size, rotation, points, thickness, pivot, true);
    d.opacity = hudOpacity(opacity);
    d.transparent = transparent;

    forgetReleasedHuds();
    g_huds.push_back(hud);
    return hud;
}

// The same operations accept one playback or every active copy of a sound.
template<class T>
void bindSoundControls(py::module_& m) {
    namespace audio = blue::audio;
    m.def("pauseSound", [](const T& s) { audio::pauseSound(s); }, py::arg("sound"));
    m.def("resumeSound", [](const T& s) { audio::resumeSound(s); }, py::arg("sound"));
    m.def("stopSound", [](const T& s) { audio::stopSound(s); }, py::arg("sound"));
    m.def("setSoundVolume", [](const T& s, double v) { audio::setSoundVolume(s, v); },
          py::arg("sound"), py::arg("volume"));
    m.def("isSoundPlaying", [](const T& s) { return audio::isSoundPlaying(s); }, py::arg("sound"));
    m.def("isSoundPaused", [](const T& s) { return audio::isSoundPaused(s); }, py::arg("sound"));
}

NB_MODULE(tre,m){
    m.doc()="TheRottenEngine (TRE) for Python. Native 3D graphics, audio, animation and physics.";
    m.attr("__version__")="0.20";
    py::module_::import_("atexit").attr("register")(py::cpp_function(&engineQuit));

    m.def("start", [](std::optional<int> w, std::optional<int> h, const std::string& title, bool resizable,
                       const std::string& mode,int monitor,bool maximized,bool bordered,int refresh) {
        bool desktop=mode=="exclusive" && !w && !h;
        if (mode=="exclusive" && w.has_value()!=h.has_value())
            throw py::value_error("Supply both dimensions or neither for exclusive fullscreen");
        if ((w && *w<1) || (h && *h<1)) throw py::value_error("Window size must be positive");
        engineInit(w.value_or(desktop?0:1600),h.value_or(desktop?0:800),title,resizable,
                   mode,monitor,maximized,bordered,refresh);
        frame = {};
        updateFrame(true);
    }, py::arg("width").none()=py::none(), py::arg("height").none()=py::none(), py::arg("title")="TheRottenEngine", py::arg("resizable")=false,
       py::arg("mode")="windowed",py::arg("monitor")=0,py::arg("maximized")=false,
       py::arg("bordered")=true,py::arg("refresh")=0);
    m.def("quit", []() { frame.stopped = true; engineQuit(); });
    m.def("stop", []() { frame.stopped = true; });
    m.def("running", []() { return g_glAlive && !frame.stopped; });
    m.def("flip", []() {
        engineFlip();
        updateFrame(false);
        if (physicsAuto && !physicsStepped && !physicsWorld.empty()) physicsWorld.step(frame.delta);
        physicsStepped=false;
        for (auto i=playingClips.begin();i!=playingClips.end();) {
            auto& a=**i;
            if (a.automatic && !a.manualStep) a.step(frame.delta);
            a.manualStep=false;
            if (!a.isPlaying()) i=playingClips.erase(i);
            else ++i;
        }
    });
    m.def("setGravity",[](phys::Vec v){ physicsWorld.setGravity(v); },py::arg("gravity"));
    m.def("getGravity",[](){ return vectorTuple(physicsWorld.gravity()); });
    m.def("setPhysicsAuto",[](bool on){ physicsAuto=on; },py::arg("on"));
    m.def("stepPhysics",[](double seconds){
        requireGL();
        physicsWorld.step(seconds);
        physicsStepped=true;
    },py::arg("dt"));
    m.def("deltaTime", []() { return frame.delta; });
    m.def("ver", &printVersions);
    blue::bindGpu(m, g_glAlive);

    namespace audio = blue::audio;
    py::class_<audio::Sound>(m, "Sound")
        .def("duration", &audio::Sound::duration, "Duration in seconds.")
        .def("unload", &audio::Sound::unload, "Stop all copies and release the decoded audio.");
    py::class_<audio::Playback>(m, "Playback");
    m.def("loadSound", &audio::loadSound, py::arg("path"), py::call_guard<py::gil_scoped_release>(),
          "Decode a mono or stereo WAV, AIFF, MP3, FLAC or Ogg Vorbis file.");
    m.def("playSound", &audio::playSound, py::arg("sound"), py::arg("volume")=1.0, py::arg("loop")=false,
          "Start a new playback. Volume ranges from 0.0 to 1.0.");
    bindSoundControls<audio::Sound>(m);
    bindSoundControls<audio::Playback>(m);
    m.def("stopAllSounds", &audio::stopAllSounds);
    m.def("setMasterVolume", &audio::setMasterVolume, py::arg("volume"));
    m.def("getMasterVolume", &audio::getMasterVolume);

    // Low-level entry points kept for existing games.
    m.def("_start",[](int w,int h,const std::string& t,bool r){ engineInit(w,h,t,r); },py::arg("width"),py::arg("height"),py::arg("title"),py::arg("resizable")=false);
    m.def("_quit",&engineQuit);
    using Pair=blue::Window::Pair;
    using Mode=blue::Window::Mode;
    m.def("resolution",[](){ requireGL(); return py::make_tuple(w_x,w_y); });
    m.def("setResolution",[](){ setResolution(0,0); });
    m.def("setResolution",[](int width,int height){
        blue::Window::validate({width,height});
        setResolution(width,height);
    },py::arg("width"),py::arg("height"));
    m.def("loadLighting",[](const std::string& file){
        configureLighting(blue::Lighting::read(file));
    },py::arg("path")="lighting.txt");
    m.def("setLighting",[](bool on){
        auto config=lighting;
        config.enabled=on;
        configureLighting(config);
    },py::arg("on"));
    m.def("renderScene",[](){ requireGL(); flushScene(); flushHud(); });
    m.def("setInstancing",[](bool on){
        requireGL();
        if (on!=instancing) { flushScene(); instancing=on; }
    },py::arg("on"));
    m.def("setGpuSkinning",[](bool on){
        requireGL();
        if (gpuSkinning==on) return;
        gpuSkinning=on;
        for (const auto& weak:g_models) if (auto m=weak.lock())
            if (m->player && !m->player->topology) m->player->upload=true;
    },py::arg("on"));
    m.def("setHudBatching",[](bool on){
        requireGL();
        if (!on) flushHud();
        hudBatching=on;
    },py::arg("on"));
    m.def("renderStats",[](){
        const auto& s=g_frameStage==FrameStage::Pending?lastStats:stats;
        py::dict d;
        d["draws3D"]=s.draws3D;
        d["shadowDraws"]=s.shadowDraws;
        d["shadowPixels"]=s.shadowPixels;
        d["instancedDraws"]=s.instancedDraws;
        d["instances"]=s.instances;
        d["hudDraws"]=s.hudDraws;
        d["hudItems"]=s.hudItems;
        d["gpuPoses"]=s.gpuPoses;
        d["cpuPoses"]=s.cpuPoses;
        d["poseBytes"]=s.poseBytes;
        return d;
    });
    m.def("windowMode",[](){ requireGL(); return win.mode; });
    m.def("windowMode",[](const std::string& mode, int width, int height, int refresh){
        requireGL();
        win.change(mode,{width,height,refresh});
        updateWindowSize();
    },py::arg("mode"),py::arg("width")=0,py::arg("height")=0,py::arg("refresh")=0);
    m.def("toggleFullscreen",[](){ requireGL(); toggleFullscreen(); });
    m.def("windowSize",[](){ requireGL(); auto p=win.size(); return py::make_tuple(p[0],p[1]); });
    m.def("windowSize",[](int width,int height){
        requireGL();
        blue::Window::validate({width,height});
        if (win.mode=="exclusive") win.change("exclusive",{width,height,0});
        else {
            win.windowed();
            auto p=win.fit({width,height});
            SDL_SetWindowSize(g_window,p[0],p[1]);
        }
        updateWindowSize();
    },py::arg("width"),py::arg("height"));
    m.def("windowPosition",[](){ requireGL(); auto p=win.position(); return py::make_tuple(p[0],p[1]); });
    m.def("windowPosition",[](int x,int y){
        requireGL(); win.windowed(); SDL_SetWindowPosition(g_window,x,y);
    },py::arg("x"),py::arg("y"));
    m.def("windowCenter",[](){
        requireGL(); win.windowed();
        auto center=SDL_WINDOWPOS_CENTERED_DISPLAY(win.monitor());
        SDL_SetWindowPosition(g_window,center,center);
    });
    m.def("monitorCount",[](){ requireGL(); int n=SDL_GetNumVideoDisplays(); blue::Window::check(n); return n; });
    m.def("displayModes",[](int monitor){
        requireGL();
        py::list result;
        for (auto m:blue::Window::modes(monitor==-1 ? win.monitor() : monitor))
            result.append(py::make_tuple(m[0],m[1],m[2]));
        return result;
    },py::arg("monitor")=-1);
    m.def("windowMonitor",[](){ requireGL(); return win.monitor(); });
    m.def("windowMonitor",[](int index){
        requireGL();
        blue::Window::bounds(index);
        if (win.mode=="windowed") {
            auto center=SDL_WINDOWPOS_CENTERED_DISPLAY(index);
            SDL_SetWindowPosition(g_window,center,center);
        } else {
            win.change(win.mode,win.mode=="exclusive" ? win.exclusive : Mode{},index);
            updateWindowSize();
        }
    },py::arg("index"));
    m.def("windowLimits",[](Pair minimum,Pair maximum){
        requireGL(); win.limits(minimum,maximum,win.ratio); updateWindowSize();
    },py::arg("minimum")=Pair{1,1},py::arg("maximum")=Pair{16384,16384});
    m.def("windowAspect",[](double ratio){
        requireGL(); win.limits(win.minimum,win.maximum,ratio); updateWindowSize();
    },py::arg("ratio")=0.);
    m.def("windowResizable",[](){ requireGL(); return win.resizable; });
    m.def("windowResizable",[](bool on){
        requireGL(); win.resizable=on;
        if (win.mode=="windowed") SDL_SetWindowResizable(g_window,SDL_bool(on));
    },py::arg("on"));
    m.def("windowBordered",[](){ requireGL(); return win.bordered; });
    m.def("windowBordered",[](bool on){
        requireGL(); win.bordered=on;
        if (win.mode=="windowed") SDL_SetWindowBordered(g_window,SDL_bool(on));
    },py::arg("on"));
    m.def("windowOpacity",[](){
        requireGL(); float f=1; blue::Window::check(SDL_GetWindowOpacity(g_window,&f)); return f;
    });
    m.def("windowOpacity",[](double value){
        requireGL();
        if (!(value>=0 && value<=1)) throw py::value_error("Opacity must be in 0..1");
        blue::Window::check(SDL_SetWindowOpacity(g_window,float(value)));
    },py::arg("value"));
    m.def("windowAlwaysOnTop",[](bool on){
        requireGL(); SDL_SetWindowAlwaysOnTop(g_window,SDL_bool(on));
    },py::arg("on"));
    m.def("windowIcon",[](const std::string& path){
        requireGL();
        setWindowIcon(blue::loadImage(path,4096));
    },py::arg("path"));
    m.def("windowMaximize",[](){ requireGL(); win.windowed(); SDL_MaximizeWindow(g_window); updateWindowSize(); });
    m.def("windowMinimize",[](){ requireGL(); SDL_MinimizeWindow(g_window); });
    m.def("windowRestore",[](){ requireGL(); SDL_RestoreWindow(g_window); updateWindowSize(); });
    m.def("windowShow",[](){ requireGL(); SDL_ShowWindow(g_window); });
    m.def("windowHide",[](){ requireGL(); SDL_HideWindow(g_window); });
    m.def("windowFocus",[](){ requireGL(); SDL_RaiseWindow(g_window); });
    m.def("windowTitle",[](const std::string& t){ requireGL(); SDL_SetWindowTitle(g_window,t.c_str()); });
    m.def("windowColor",&engineWindowColor,py::arg("color")=std::make_tuple(0.0,0.0,0.0),
          "windowColor((r,g,b)): color of the window background (0-255); the screen is cleared with it automatically");
    m.def("_flip",&engineFlip);
    m.def("setFPS",&engineSetFPS,py::arg("fps").none()=py::none(),
          "setFPS(fps): limit in frames per second; 0 = no limit; no value = the default (vsync, the monitor refresh rate)");
    m.def("gpuName",&engineGpuName,"Name of the GPU that is really drawing (after start)");
    m.def("_versions",&engineVersions); //raw data for ver()

    //Render settings
    m.def("setShade",[](std::array<double,3> c){ finiteValues(c); for (int i=0; i<3; i++) g_shade[i]=(float)(c[i]*mul_color); },py::arg("color"));
    m.def("setWireframe",[](bool on){ g_wireframe=on; },py::arg("on"));

    m.def("keyDown", [](const std::string& key) { return engineKeyHeld(keyCode(key)); }, py::arg("key"));
    m.def("keyPressed", [](const std::string& key) { return frame.input.keys.test(keyCode(key)); }, py::arg("key"));
    m.def("mouseBTDown", [](py::object button) { return engineMouseHeld(mouseButton(button)); }, py::arg("button"));
    m.def("mouseBTPressed", [](py::object button) { return frame.input.buttons.test(mouseButton(button)); }, py::arg("button"));
    m.def("mousePos", []() { return std::make_tuple(frame.input.x, frame.input.y); });
    m.def("mouseScroll", []() { return std::make_tuple(frame.input.scrollX, frame.input.scrollY); });
    m.def("mousePosXY", &engineMousePosXY);
    m.def("_pollRaw",&engineRawEvents);
    m.def("_keyHeld",&engineKeyHeld,py::arg("scancode"));
    m.def("_scancode",&engineScancode,py::arg("name"));
    m.def("_mouseHeld",&engineMouseHeld,py::arg("button"));
    m.def("_mousePosXY",&engineMousePosXY);
    m.def("_ticks",[](){ return (double)SDL_GetPerformanceCounter()*1000.0/(double)SDL_GetPerformanceFrequency(); }); //ms, with decimals
    m.def("setMouseCap",&engineSetMouseCapture,py::arg("on"));
    m.def("mouseCap",&engineMouseCaptured);

    //Camera
    //Camera: called with values it sets them (camera.pos(0,0,5)), called without values it returns the current ones (camera.pos())
    py::class_<Camera>(m,"Camera")
        .def("pos",[](const Camera& c){ return std::make_tuple(c.pos[0],c.pos[1],c.pos[2]); })
        .def("pos",[](Camera& c,double x,double y,double z){ c.pos=finiteValues<3>({x,y,z}); },py::arg("x"),py::arg("y"),py::arg("z"))
        .def("pos",[](Camera& c,std::array<double,3> v){ c.pos=finiteValues(v); },py::arg("xyz"))
        //Angles go from 0 to 360 (anything else is an error). yaw: 90 = turned to the right, 270 = to the left
        .def("yaw",[](const Camera& c){ return (float)wrapAngle(c.yaw); })
        .def("yaw",[](Camera& c,double degrees){ c.yaw=(float)checkAngle(degrees,"yaw"); },py::arg("degrees"))
        //pitch: 1 to 89 = looking down, 271 to 359 = looking up (the camera stops at those limits: 90 to 180 becomes 89, 181 to 270 becomes 271)
        .def("pitch",[](const Camera& c){ return (float)wrapAngle(c.pitch); })
        .def("pitch",[](Camera& c,double degrees){
                 double d=checkAngle(degrees,"pitch");
                 c.setPitch((float)(d>180.0?d-360.0:d)); },py::arg("degrees"))
        //fov: the opening of the view, greater than 0 and less than 180
        .def("fov",[](const Camera& c){ return c.fov; })
        .def("fov",[](Camera& c,double degrees){
                 if (!(float(degrees)>0.f && float(degrees)<180.f && std::isfinite(1.f/float(degrees)))){
                     std::ostringstream msg;
                     msg<<"fov must be a number greater than 0 and less than 180 degrees (got "<<degrees<<")";
                     throw py::value_error(msg.str().c_str());
                 }
                 c.fov=(float)degrees; c.dirty=true; },py::arg("degrees"))
        //Turns the camera by these amounts (they are not angles but how much to turn, so they can be negative and any size;
        //both are checked before anything changes). yaw: positive = to the right. pitch: positive = down (it stops at the limits)
        .def("rotate",[](Camera& c,double dyaw,double dpitch){
                 double y=checkTurn(dyaw,"yaw"), p=checkTurn(dpitch,"pitch");
                 c.rotate((float)wrapAngle(y),(float)std::max(-360.0,std::min(360.0,p))); },py::arg("yaw")=0.0,py::arg("pitch")=0.0);
    m.attr("camera")=py::cast(&g_camera,py::rv_policy::reference);

    //Models
    py::class_<Model>(m,"Model")
        //Called with values they set them (model.pos(0,-1,-5)), called without values they return the current ones (model.pos())
        .def("pos",[](const Model& md){ return std::make_tuple(md.data.pos[0],md.data.pos[1],md.data.pos[2]); })
        .def("pos",[](Model& md,double x,double y,double z){ md.data.pos=finiteValues<3>({x,y,z}); },
             py::arg("x"),py::arg("y"),py::arg("z"))
        .def("pos",[](Model& md,std::array<double,3> v){ md.data.pos=finiteValues(v); },py::arg("xyz"))
        .def("scale",[](const Model& md){ return std::make_tuple(md.data.scale[0],md.data.scale[1],md.data.scale[2]); })
        .def("scale",[](Model& md,float x,float y,float z){
                 md.data.scale={scaleFactor(x),scaleFactor(y),scaleFactor(z)}; },
             py::arg("x"),py::arg("y"),py::arg("z"))
        .def("scale",[](Model& md,const py::object& o){ setScaleFrom(md.data,o); },py::arg("value")) //one number or (x,y,z)
        .def("rotation",[](const Model& md){ return std::make_tuple(md.data.rot[0],md.data.rot[1],md.data.rot[2]); })
        //rotation angles go from 0 to 360 degrees (anything else is an error)
        .def("rotation",[](Model& md,double x,double y,double z){ setModelRotation(md.data,x,y,z); },
             py::arg("x"),py::arg("y"),py::arg("z"))
        .def("rotation",[](Model& md,std::array<double,3> v){ setModelRotation(md.data,v[0],v[1],v[2]); },py::arg("xyz"))
        .def("move",[](Model& md,double x,double y,double z){ const auto& p=md.data.pos;
                 md.data.pos=finiteValues<3>({p[0]+x,p[1]+y,p[2]+z}); },
             py::arg("x")=0.0,py::arg("y")=0.0,py::arg("z")=0.0)
        //turns the model by these amounts (how much to turn, not angles: negative and bigger than 360 are fine); the rotation read stays from 0 to 360
        .def("rotate",[](Model& md,double x,double y,double z){ addModelRotation(md.data,x,y,z); },
             py::arg("x")=0.0,py::arg("y")=0.0,py::arg("z")=0.0)
        //Called with a value it sets the transparency (model.transparent(True)), without a value it returns it
        .def("transparent",[](const Model& md){ return md.data.transparent; })
        .def("transparent",[](Model& md,bool on){ md.data.transparent=on; },py::arg("on"))
        .def("color",[](const Model& md){ return vectorTuple(md.data.color); })
        .def("color",[](Model& md,const Color& rgb){ md.data.color=checkColor(rgb); },py::arg("color"))
        .def("lighting",[](Model& md,bool on){ md.data.lit=on; },py::arg("on"))
        .def("castShadow",[](Model& md,bool on){ md.data.castShadow=on; },py::arg("on"))
        .def("receiveShadow",[](Model& md,bool on){ md.data.receiveShadow=on; },py::arg("on"))
        .def("addPhysics",&Model::addPhysics,
             py::arg("body")="dynamic",py::arg("collider")="auto",py::arg("mass")=1.,
             py::arg("gravity")=true,py::arg("friction")=.5,py::arg("restitution")=0.,
             py::arg("sensor")=false,py::arg("size")=py::none(),py::arg("offset")=py::none())
        .def("removePhysics",&Model::removePhysics)
        .def("hasPhysics",[](const Model& m){ return bool(m.body); })
        .def("velocity",[](Model& m){ return vectorTuple(m.physics().velocity); })
        .def("velocity",[](Model& m,phys::Vec v){ m.physics().setVelocity(v); },py::arg("xyz"))
        .def("velocity",[](Model& m,double x,double y,double z){ m.physics().setVelocity({x,y,z}); },
             py::arg("x"),py::arg("y"),py::arg("z"))
        .def("force",[](Model& m){ return vectorTuple(m.physics().force); })
        .def("force",[](Model& m,phys::Vec v){ m.physics().setForce(v); },py::arg("xyz"))
        .def("applyImpulse",[](Model& m,phys::Vec v){ m.physics().impulse(v); },py::arg("xyz"))
        .def("gravity",[](Model& m){ return m.physics().gravity; })
        .def("gravity",[](Model& m,bool on){ m.physics().gravity=on; },py::arg("on"))
        .def("collision",[](Model& m){ return m.physics().collision; })
        .def("collision",[](Model& m,bool on){ m.physics().collision=on; },py::arg("on"))
        .def("collidesWith",[](Model& m,Model& other){ return m.physics().touches(other.physics()); },
             py::arg("other"))
        .def("isGrounded",[](Model& m){ return physicsWorld.grounded(m.physics()); })
        .def("animations",[](const Model& m){
            std::vector<std::string> names;
            for (const auto& c:m.skeleton().clips) names.push_back(c.name);
            return names;
        })
        .def("addAnimation",[](Model& m,const std::string& name,const std::vector<py::dict>& frames,
                               const std::string& node){
            std::vector<anim::Frame> keys;
            keys.reserve(frames.size());
            for (auto& frame:frames) {
                anim::Frame k{};
                k.time=-1;
                for (auto [key,value]:frame) {
                    auto field=py::cast<std::string>(key);
                    if (field=="time") k.time=py::cast<double>(value);
                    else if (field=="pos") k.pos=py::cast<anim::Vec>(value);
                    else if (field=="rotation") k.rotation=py::cast<anim::Vec>(value);
                    else if (field=="scale") k.scale=py::cast<anim::Vec>(value);
                    else throw py::value_error("Expected time, pos, rotation or scale");
                }
                keys.push_back(k);
            }
            m.animation().add(name,keys,node);
        },py::arg("name"),py::arg("frames"),py::arg("node")="@model")
        .def("playAnimation",[](Model& m,const std::string& name,bool loop,double speed,double fade,bool restart){
            auto& a=m.animation();
            a.play(name,loop,speed,fade,restart);
            playingClips.insert(&a);
        },py::arg("name"),py::arg("loop")=true,py::arg("speed")=1.,py::arg("fade")=0.,py::arg("restart")=false)
        .def("currentAnimation",[](Model& m){ return m.animation().current(); })
        .def("animationLength",[](Model& m,const std::string& name){ return m.animation().duration(name); },
             py::arg("name")="")
        .def("isAnimationPlaying",[](Model& m){ return m.animation().isPlaying(); })
        .def("pauseAnimation",[](Model& m){ m.animation().pause(); })
        .def("resumeAnimation",[](Model& m){
            auto& a=m.animation();
            a.resume();
            if (a.isPlaying()) playingClips.insert(&a);
        })
        .def("stopAnimation",[](Model& m){ m.animation().stop(); })
        .def("animationTime",[](Model& m){ return m.animation().position(); })
        .def("animationTime",[](Model& m,double s){ m.animation().seek(s); },py::arg("seconds"))
        .def("animationSpeed",[](Model& m){ return m.animation().rate(); })
        .def("animationSpeed",[](Model& m,double s){ m.animation().setSpeed(s); },py::arg("speed"))
        .def("animationAuto",[](Model& m){ return m.animation().automatic; })
        .def("animationAuto",[](Model& m,bool on){ m.animation().automatic=on; },py::arg("on"))
        .def("updateAnimation",[](Model& m,double dt){
            auto& a=m.animation();
            a.step(dt);
            a.manualStep=a.isPlaying();
        },py::arg("dt"))
        .def("nodes",[](const Model& m){
            std::vector<std::string> names;
            for (const auto& n:m.skeleton().nodes) names.push_back(n.name);
            return names;
        })
        .def("bones",[](const Model& m){
            std::vector<std::string> names;
            for (const auto& n:m.skeleton().nodes) if (n.joint) names.push_back(n.name);
            return names;
        })
        .def("nodeParent",[](const Model& m,const std::string& node){
            const auto& rig=m.skeleton();
            auto i=rig.find(node);
            return i ? rig.nodes[rig.nodes[i].parent].name : std::string();
        },py::arg("node"))
        .def("setNodeParent",[](Model& m,const std::string& node,const std::string& parent){
            m.animation().setParent(node,parent);
        },py::arg("node"),py::arg("parent"))
        .def("resetHierarchy",[](Model& m){ m.animation().resetHierarchy(); })
        .def("nodePosition",[](Model& m,const std::string& node){
            auto p=m.animation().nodePosition(node);
            return std::make_tuple(p[0],p[1],p[2]);
        },py::arg("node"))
        .def("setNode",[](Model& m,const std::string& node,anim::Vec pos,anim::Vec rotation,anim::Vec scale){
            m.animation().setNode(node,pos,rotation,scale);
        },py::arg("node"),py::arg("pos")=anim::Vec{},py::arg("rotation")=anim::Vec{},
           py::arg("scale")=anim::Vec{1,1,1})
        .def("resetNode",[](Model& m,const std::string& name){ m.animation().resetNode(name); },py::arg("node")="")
        .def("vertices",[](Model& m,bool posed){ return m.animation().vertices(posed); },py::arg("posed")=false)
        .def("triangles",[](Model& m){ return m.animation().triangles(); })
        .def("setVertex",[](Model& m,std::size_t i,anim::Vec v){
            m.animation().setVertex(i,v);
            m.meshEdited();
        },py::arg("index"),py::arg("pos"))
        .def("setVertices",[](Model& m,const std::vector<anim::Vec>& v){
            m.animation().setVertices(v);
            m.meshEdited();
        },py::arg("vertices"))
        .def("setMesh",[](Model& m,const std::vector<anim::Vec>& v,const std::vector<anim::Triangle>& faces,
                         const std::optional<std::vector<anim::UV>>& uv){
            auto& a=m.animation();
            if (m.data.material->batches.size()!=1) throw py::value_error("Replacement requires one material");
            a.setMesh(v,faces,uv);
            m.meshEdited();
        },py::arg("vertices"),py::arg("triangles"),py::arg("uv")=py::none())
        .def("resetMesh",[](Model& m){ m.animation().resetMesh(); m.meshEdited(); })
        .def("renderInstances",[](Model& m,const std::vector<phys::Vec>& positions,
                const std::optional<std::vector<phys::Vec>>& rotations,
                const std::optional<std::vector<phys::Vec>>& scales,
                const std::optional<std::vector<Color>>& colors){
            requireGL();
            if ((rotations && rotations->size()!=positions.size()) ||
                (scales && scales->size()!=positions.size()) ||
                (colors && colors->size()!=positions.size()))
                throw py::value_error("Provide one rotation, scale or color per position");
            if (positions.empty()) return;
            // Validate every instance before the first one is submitted.
            for (std::size_t i=0;i<positions.size();++i) {
                for (auto v:positions[i]) if (!std::isfinite(v))
                    throw py::value_error("Non-finite instance position");
                if (colors) checkColor((*colors)[i]);
                if (rotations) for (auto v:(*rotations)[i]) checkAngle(v,"rotation");
                if (scales) for (auto v:(*scales)[i]) if (!validScale(float(v)))
                    throw py::value_error("Expected positive instance scales");
            }
            if (!m.data.mesh) throw std::runtime_error("Model was unloaded");
            m.syncPose();
            auto copy=m.data;
            for (std::size_t i=0;i<positions.size();++i) {
                copy.pos=positions[i];
                if (colors) copy.color=(*colors)[i];
                if (rotations) for (int k=0;k<3;++k) copy.rot[k]=float((*rotations)[i][k]);
                if (scales) for (int k=0;k<3;++k) copy.scale[k]=float((*scales)[i][k]);
                drawModel(copy,m.binding.get(),true);
            }
            if (!lighting.enabled) flushScene();
        },py::arg("positions"),py::arg("rotations")=py::none(),
           py::arg("scales")=py::none(),py::arg("colors")=py::none())
        .def("render",&Model::render)
        .def("unload",&Model::unload);

    m.def("loadModel",&engineLoadModel,
          py::arg("obj")="",py::arg("texture")="",
          py::arg("pos")=std::make_tuple(0.0,0.0,0.0),
          py::arg("scale")=1.0,
          py::arg("rotation")=std::make_tuple(0.0,0.0,0.0),
          py::arg("transparent")=false,
          py::arg("color")=std::make_tuple(255,255,255),
          py::arg("normalMap")="",py::arg("lit")=true,py::arg("castShadow")=true,py::arg("receiveShadow")=true,
          "Load a model file or a built-in shape such as cube, sphere or cylinder.");

    //HUD: 2D images over the screen. Positions and sizes are in window pixels, (0,0) = top-left corner, y goes down (like mousePosXY)
    py::class_<Hud>(m,"Hud")
        //Called with values they set them (hud.pos(10,20)), called without values they return the current ones (hud.pos())
        .def("pos",[](const Hud& h){ return std::make_tuple(h.data.pos[0],h.data.pos[1]); })
        .def("pos",[](Hud& h,double x,double y){ h.data.pos=hudPixels({x,y}); },py::arg("x"),py::arg("y"))
        .def("pos",[](Hud& h,std::array<double,2> v){ h.data.pos=hudPixels(v); },py::arg("xy"))
        //size in pixels (it starts as the size of the image)
        .def("size",[](const Hud& h){ return std::make_tuple(h.data.size[0],h.data.size[1]); })
        .def("size",[](Hud& h,double w,double hgt){
                 h.data.size=hudPixels({w,hgt},true); },py::arg("width"),py::arg("height"))
        .def("size",[](Hud& h,std::array<double,2> v){
                 h.data.size=hudPixels(v,true); },py::arg("wh"))
        .def("rotation",[](const Hud& h){ return h.data.rot; })
        .def("rotation",[](Hud& h,double degrees,const std::optional<blue::Pixel>& pivot){
                 setHudRotation(h.data, degrees, pivot);
             },py::arg("degrees"),py::arg("pivot")=py::none(),
             "Set an absolute HUD angle in degrees from 0 to 360, counterclockwise.")
        .def("pivot",[](const Hud& h){ return std::make_tuple(h.data.pivot[0],h.data.pivot[1]); })
        .def("pivot",[](Hud& h,blue::Pixel p){ h.data.setPivot(p); },py::arg("pivot"),
             "Set the rotation pivot as fractions of width and height. The default is (0.5, 0.5).")
        .def("opacity",[](const Hud& h){ return h.data.opacity; })
        .def("opacity",[](Hud& h,double value){ h.data.opacity=hudOpacity(value); },py::arg("value"))
        .def("transparent",[](const Hud& h){ return h.data.transparent; })
        .def("transparent",[](Hud& h,bool on){ h.data.transparent=on; },py::arg("on"))
        .def("move",[](Hud& h,double x,double y){ h.data.pos=hudPixels({h.data.pos[0]+x,h.data.pos[1]+y}); },py::arg("x")=0.0,py::arg("y")=0.0)
        .def("rotate",[](Hud& h,double degrees,const std::optional<blue::Pixel>& pivot){
                 const double delta = wrapAngle(checkTurn(degrees,"rotate"));
                 setHudRotation(h.data, wrapAngle(h.data.rot+delta), pivot);
             },py::arg("degrees"),py::arg("pivot")=py::none(),
             "Turn by a signed number of degrees. Positive turns are counterclockwise.")
        .def("color",[](const Hud& h){ return vectorTuple(h.data.color); })
        .def("color",[](Hud& h,const Color& rgb){ h.data.color=checkColor(rgb); },py::arg("color"))
        .def("points",[](const Hud& h) {
                 const auto p = h.data.points();
                 auto pair = [](blue::Pixel point){ return py::make_tuple(point[0], point[1]); };
                 if (p.size() == 2) return py::make_tuple(pair(p[0]), pair(p[1]));
                 return py::make_tuple(pair(p[0]), pair(p[1]), pair(p[2]));
             }, "Get the current screen coordinates of the line endpoints or polygon vertices.")
        .def("points",[](Hud& h,const blue::HudPoints& points){ h.data.setPoints(points); },py::arg("points"))
        .def("thickness",[](const Hud& h){ return h.data.thickness(); })
        .def("thickness",[](Hud& h,double value){ h.data.setThickness(value); },py::arg("value"))
        .def("imageSize",[](const Hud& h){ return std::make_tuple(h.data.imgW,h.data.imgH); })
        // Apply the new attributes together before drawing. None keeps the existing value.
        .def("render",[](Hud& h,const std::optional<blue::Pixel>& pos,const std::optional<blue::Pixel>& size,
                         const std::optional<double>& rotation,const std::optional<double>& opacity,
                         const std::optional<bool>& transparent,const std::optional<Color>& color,
                         const std::optional<blue::HudPoints>& points,const std::optional<double>& thickness,
                         const std::optional<blue::Pixel>& pivot){
                 auto next = h.data;
                 updateHudBounds(next, pos, size, rotation, points, thickness, pivot);
                 if (color) next.color = checkColor(*color);
                 if (opacity) next.opacity = hudOpacity(*opacity);
                 if (transparent) next.transparent = *transparent;
                 h.data = next;
                 h.render(); },
             py::arg("pos")=py::none(),py::arg("size")=py::none(),py::arg("rotation")=py::none(),
             py::arg("opacity")=py::none(),py::arg("transparent")=py::none(),py::arg("color")=py::none(),
             py::arg("points")=py::none(),py::arg("thickness")=py::none(),py::arg("pivot")=py::none())
        .def("unload",&Hud::unload);

    m.def("renderHuds",[](const std::vector<std::shared_ptr<Hud>>& items) {
        requireGL();
        for (auto& h:items) if (!h) throw py::type_error("Expected HUD objects");
        for (auto& h:items) drawHud(h->data,true);
        if (!hudBatching) flushHud();
    },py::arg("items"));
    m.def("loadHud",&engineLoadHud,
          py::arg("image"),
          py::arg("pos")=py::none(),
          py::arg("size")=py::none(),
          py::arg("rotation")=0.0,
          py::arg("opacity")=1.0,
          py::arg("transparent")=true,
          py::arg("color")=std::make_tuple(255,255,255),
          py::arg("points")=py::none(),
          py::arg("thickness")=py::none(),
          py::arg("pivot")=py::none(),
          "Load a HUD image or shape. Rotation is in degrees around the center or a normalized pivot.");
}
