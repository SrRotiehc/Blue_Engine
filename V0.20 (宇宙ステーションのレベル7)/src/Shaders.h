#pragma once
// The light pass and the camera pass use the same vertex layout, UV convention
// and alpha tests. Coordinates stay relative to the camera for large worlds.
const char* VERTEX_SHADER_SRC=R"GLSL(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec2 aUV;
layout(location=2) in vec3 aNormal;
layout(location=3) in vec4 aJoints;
layout(location=4) in vec4 aWeights;
layout(location=5) in mat4 iClip;
layout(location=9) in mat3x4 iModelRows;
layout(location=12) in mat3 iNormal;
layout(location=15) in vec3 iShade;
uniform mat4 uMVP, uModel, uNormal, uLightView;
uniform bool uInstanced, uSkinned;
uniform samplerBuffer uPalette;
uniform vec3 uShade;
out vec2 vUV;
out vec3 vP, vN, vLight;
flat out vec3 vShade;

vec3 transformRows(int row,vec4 v) {
    return vec3(dot(texelFetch(uPalette,row),v),
                dot(texelFetch(uPalette,row+1),v),
                dot(texelFetch(uPalette,row+2),v));
}
void main(){
    vec4 p=vec4(aPos,1);
    vec3 n=aNormal;
    if (uSkinned) {
        vec3 position=vec3(0);
        n=vec3(0);
        for (int j=0;j<4;++j) {
            float weight=aWeights[j];
            if (weight==0.0) break;
            int row=6*int(aJoints[j]);
            position+=weight*transformRows(row,p);
            n+=weight*transformRows(row+3,vec4(aNormal,0));
        }
        p.xyz=position;
        float len=length(n);
        if (len>1e-12) n/=len;
    }
    if (uInstanced) {
        gl_Position=iClip*p;
        vP=transpose(iModelRows)*p;
        vN=iNormal*n;
        vShade=iShade;
    } else {
        gl_Position=uMVP*p;
        vP=(uModel*p).xyz;
        vN=mat3(uNormal)*n;
        vShade=uShade;
    }
    vUV=vec2(aUV.x,1.0-aUV.y);
    vLight=(uLightView*vec4(vP,1)).xyz;
}
)GLSL";

const char* FRAGMENT_SHADER_SRC=R"GLSL(#version 330 core
in vec2 vUV;
in vec3 vP, vN, vLight;
uniform sampler2D uTex, uNormals, uDepth, uFlux, uFacing;
uniform int uUseTex, uUseNormal, uPass, uFilter;
flat in vec3 vShade;
uniform vec3 uSun, uSky, uGround;
uniform float uSurfaceAlpha, uRadius, uBias, uStrength, uIndirect, uBounce;
uniform float uSpecular, uGloss, uExposure, uNormalStrength;
uniform vec2 uAlphaRange;
uniform mat4 uLightView;
layout(location=0) out vec4 FragColor;
layout(location=1) out vec2 Facing;

vec3 safeUnit(vec3 v) { return v*inversesqrt(max(dot(v,v),1e-20)); }

vec3 surfaceNormal(out vec3 face) {
    vec3 dx=dFdx(vP), dy=dFdy(vP);
    face=safeUnit(cross(dx,dy));
    vec3 n=dot(vN,vN)>1e-16 ? normalize(vN) : face;
    if (dot(n,face)<0.0) n=-n;
    if (uUseNormal==0) return n;
    // Derive the tangent frame in the original bottom-left UV space.
    vec2 tx=dFdx(vUV)*vec2(1,-1), ty=dFdy(vUV)*vec2(1,-1);
    float det=tx.x*ty.y-tx.y*ty.x;
    vec3 t=(dx*ty.y-dy*tx.y)*sign(det);
    t-=n*dot(n,t);
    if (abs(det)<1e-16 || dot(t,t)<1e-20) return n;
    t=normalize(t);
    vec3 b=cross(n,t)*sign(det);
    vec3 m=texture(uNormals,vUV).xyz*2.0-1.0;
    m.xy*=uNormalStrength;
    return safeUnit(t*m.x+b*m.y+n*max(m.z,0.001));
}

// Depth comparison with a separable tent filter. The bias follows texel
// size in world space, so changing shadow distance does not change its units.
float visibility(vec3 q,vec3 face) {
    if (uStrength<=0.0) return 1.0;
    float size=float(textureSize(uDepth,0).x);
    // Project each PCF tap onto the geometric receiver plane. Comparing all
    // taps to one depth would leave stripes on sloping or curved surfaces.
    vec2 slope=0.5*face.xy/max(face.z,0.04);
    float z=q.z-uBias*0.25/size;
    vec2 p=q.xy*size-0.5;
    vec2 center=floor(p+0.5);
    float sum=0.0, weight=0.0;
    for (int y=-uFilter; y<=uFilter; ++y)
    for (int x=-uFilter; x<=uFilter; ++x) {
        vec2 xy=center+vec2(x,y);
        vec2 w=max(vec2(0),float(uFilter)+0.5-abs(xy-p));
        float compare=z+dot(xy-p,slope)/size;
        sum+=w.x*w.y*float(compare>texture(uDepth,(xy+0.5)/size).r);
        weight+=w.x*w.y;
    }
    return 1.0-uStrength*sum/max(weight,0.001);
}

// Single diffuse bounce from sunlit texels. The orthographic depth map
// reconstructs their positions in the light's coordinate system.
vec3 bounce(vec3 q,vec3 n) {
    vec3 result=vec3(0);
    if (uIndirect<=0.0) return result;
    const int samples=12;
    vec2 axis=vec2(1,0);
    for (int i=0;i<samples;++i) {
        float r=(float(i)+0.5)/float(samples);
        axis=mat2(-0.737369,0.67549,-0.67549,-0.737369)*axis;
        vec2 offset=axis*r*uBounce;
        vec2 uv=q.xy+offset/(2.0*uRadius);
        if (any(lessThan(uv,vec2(0))) || any(greaterThan(uv,vec2(1)))) continue;
        float size=float(textureSize(uDepth,0).x);
        uv=(floor(uv*size)+0.5)/size;
        offset=(uv-q.xy)*(2.0*uRadius);
        float depth=texture(uDepth,uv).r;
        if (depth>=1.0) continue;
        vec3 delta=vec3(offset,(q.z-depth)*4.0*uRadius);
        float d2=dot(delta,delta);
        vec3 dir=safeUnit(delta);
        float incoming=max(0.0,dot(n,dir)-0.04);
        if (incoming<=0.0) continue;
        vec2 xy=texture(uFacing,uv).rg*2.0-1.0;
        vec3 facing=vec3(xy,sqrt(max(0.0,1.0-dot(xy,xy))));
        float outgoing=max(0.0,-dot(facing,dir)-0.04);
        float falloff=max(0.0,1.0-d2/(uBounce*uBounce));
        result+=texture(uFlux,uv).rgb*incoming*outgoing*falloff*2.0*r/(d2+0.02*uBounce*uBounce);
    }
    return result*(uIndirect*uBounce*uBounce/float(samples));
}

void main(){
#ifdef OPAQUE
    if (uPass==3) return;
#endif
    vec4 color=vec4(vShade,uSurfaceAlpha);
    if (uUseTex!=0) color*=texture(uTex,vUV);
#ifndef OPAQUE
    if (uPass==3) {
        if (color.a<=uAlphaRange.x || color.a>uAlphaRange.y) discard;
        return;
    }
#endif
    vec3 face=vec3(0);
    vec3 normal=uPass==0 ? vec3(0) : surfaceNormal(face);
#ifndef OPAQUE
    if (color.a<=uAlphaRange.x || color.a>uAlphaRange.y) discard;
#endif
    if (uPass==0) { FragColor=color; return; }
    vec3 n=mat3(uLightView)*normal;
    vec3 albedo=pow(max(color.rgb,vec3(0)),vec3(2.2));
    if (uPass==1) {
        FragColor=vec4(albedo*max(n.z,0.0),1.0);
        Facing=n.xy*0.5+0.5;
        return;
    }
    vec3 q=vLight*vec3(0.5,0.5,-0.25)/uRadius+0.5;
    float edge=max(max(abs(q.x-0.5),abs(q.y-0.5)),abs(q.z-0.5));
    float fade=1.0-smoothstep(0.44,0.5,edge);
    float light=1.0;
    vec3 indirect=vec3(0);
    if (fade>0.0) {
        vec3 geometric=mat3(uLightView)*face;
        if (n.z>0.0) light=mix(1.0,visibility(q,geometric),fade);
        indirect=bounce(q,n)*fade;
    }
    vec3 view=mat3(uLightView)*safeUnit(-vP);
    float spec=pow(max(0.0,dot(n,safeUnit(view+vec3(0,0,1)))),uGloss)*uSpecular;
    vec3 ambient=mix(uGround,uSky,normal.y*0.5+0.5);
    vec3 rgb=albedo*(ambient+uSun*indirect)+(albedo+vec3(spec))*uSun*light*max(n.z,0.0);
    FragColor=vec4(pow(max(vec3(0),rgb*uExposure),vec3(1.0/2.2)),color.a);
}
)GLSL";
