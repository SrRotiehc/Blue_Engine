#pragma once
// Included after the engine's GL function table. Targets own only GPU objects
// from the current context and are released before SDL tears that context down.
struct RenderTarget {
    GLuint fbo=0, depth=0, color=0, facing=0;
    int width=0,height=0;
    void destroy() {
        if (fbo) gl.DeleteFramebuffers(1,&fbo);
        if (depth) glDeleteTextures(1,&depth);
        if (color) glDeleteTextures(1,&color);
        if (facing) glDeleteTextures(1,&facing);
        *this={};
    }
    void bind() const {
        gl.BindFramebuffer(GL_FRAMEBUFFER,fbo);
        glViewport(0,0,width,height);
    }
    void resize(int w,int h,bool light,bool depthOnly=false) {
        if (width==w && height==h && depthOnly==(color==0)) return;
        GLint limit=0,previous=0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
        if (w<=0 || h<=0 || w>limit || h>limit || std::int64_t(w)*h>67108864)
            throw std::invalid_argument("Render target exceeds GPU or engine limits");
        glGetIntegerv(GL_FRAMEBUFFER_BINDING,&previous);
        RenderTarget next;
        next.width=w; next.height=h;
        while (glGetError()!=GL_NO_ERROR) {}
        gl.GenFramebuffers(1,&next.fbo);
        gl.BindFramebuffer(GL_FRAMEBUFFER,next.fbo);
        auto attach=[&](GLuint& texture,GLenum target,GLenum format,GLenum channels) {
            glGenTextures(1,&texture);
            glBindTexture(GL_TEXTURE_2D,texture);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D,0,format,w,h,0,channels,
                         channels==GL_DEPTH_COMPONENT?GL_UNSIGNED_INT:GL_UNSIGNED_BYTE,nullptr);
            gl.FramebufferTexture2D(GL_FRAMEBUFFER,target,GL_TEXTURE_2D,texture,0);
        };
        attach(next.depth,GL_DEPTH_ATTACHMENT,GL_DEPTH_COMPONENT24,GL_DEPTH_COMPONENT);
        if (depthOnly) {
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
        } else {
            attach(next.color,GL_COLOR_ATTACHMENT0,GL_RGBA8,GL_RGBA);
            if (light) attach(next.facing,GL_COLOR_ATTACHMENT1,GL_RG8,GL_RG);
            GLenum attachments[]={GL_COLOR_ATTACHMENT0,GL_COLOR_ATTACHMENT1};
            gl.DrawBuffers(light?2:1,attachments);
        }
        auto state=gl.CheckFramebufferStatus(GL_FRAMEBUFFER);
        gl.BindFramebuffer(GL_FRAMEBUFFER,GLuint(previous));
        if (!next.fbo || state!=GL_FRAMEBUFFER_COMPLETE || glGetError()!=GL_NO_ERROR) {
            next.destroy();
            throw std::runtime_error("Could not allocate OpenGL framebuffer");
        }
        destroy();
        *this=next;
    }
};
RenderTarget sceneTarget, lightTarget;

struct Presentation { int x,y,w,h; };
Presentation presentation(int width,int height) {
    double factor=std::min(double(width)/w_x,double(height)/w_y);
    int w=std::max(1,int(std::round(w_x*factor))), h=std::max(1,int(std::round(w_y*factor)));
    return {(width-w)/2,(height-h)/2,w,h};
}
void bindScene() {
    gl.BindFramebuffer(GL_FRAMEBUFFER,sceneTarget.fbo);
    glViewport(0,0,w_x,w_y);
}
void presentScene() {
    if (!sceneTarget.fbo) return;
    int w,h;
    SDL_GL_GetDrawableSize(g_window,&w,&h);
    if (w<1 || h<1) return;
    auto rect=presentation(w,h);
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    if (rect.w!=w || rect.h!=h) {
        glClearColor(0,0,0,1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    gl.BlitFramebuffer(0,0,w_x,w_y,rect.x,rect.y,rect.x+rect.w,rect.y+rect.h,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    gl.BindFramebuffer(GL_FRAMEBUFFER,0);
}
