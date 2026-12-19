#pragma once
#include <SDL2/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <vector>

namespace blue {
class Window {
public:
    using Pair = std::array<int,2>;
    using Mode = std::array<int,3>;
    SDL_Window* handle = nullptr;
    std::string mode = "windowed", preferred = "fullscreen";
    bool bordered = true, resizable = false;
    Pair minimum{1,1}, maximum{16384,16384};
    double ratio = 0;
    SDL_Rect saved{};
    bool maximized = false;
    Mode exclusive{};

    static void check(int result) {
        if (result < 0) throw std::runtime_error(std::string("SDL window error: ") + SDL_GetError());
    }
    static void validate(Pair size) {
        for (int v : size) if (v < 1 || v > 16384)
            throw std::invalid_argument("Window dimensions must be in 1..16384");
    }
    static SDL_Rect bounds(int index) {
        if (index < 0 || index >= SDL_GetNumVideoDisplays())
            throw std::invalid_argument("Invalid monitor index");
        SDL_Rect rect{};
        check(SDL_GetDisplayBounds(index, &rect));
        return rect;
    }
    int monitor() const {
        int n = SDL_GetWindowDisplayIndex(handle);
        check(n);
        return n;
    }
    static std::vector<Mode> modes(int index) {
        bounds(index);
        int count = SDL_GetNumDisplayModes(index);
        check(count);
        std::vector<Mode> result;
        for (int i=0; i<count; ++i) {
            SDL_DisplayMode m{};
            check(SDL_GetDisplayMode(index, i, &m));
            Mode item{m.w,m.h,m.refresh_rate};
            if (std::find(result.begin(),result.end(),item)==result.end()) result.push_back(item);
        }
        return result;
    }
    static SDL_DisplayMode select(int index, Mode spec) {
        SDL_DisplayMode m{};
        check(SDL_GetDesktopDisplayMode(index,&m));
        if (!spec[0] && !spec[1]) { spec[0]=m.w; spec[1]=m.h; }
        validate({spec[0],spec[1]});
        if (!spec[2] && m.w==spec[0] && m.h==spec[1]) return m;
        for (int i=0; i<SDL_GetNumDisplayModes(index); ++i) {
            check(SDL_GetDisplayMode(index,i,&m));
            if (m.w==spec[0] && m.h==spec[1] && (!spec[2] || spec[2]==m.refresh_rate)) return m;
        }
        throw std::invalid_argument("Unsupported exclusive mode. Check displayModes()");
    }
    Pair size() const {
        Pair p;
        SDL_GetWindowSize(handle,&p[0],&p[1]);
        return p;
    }
    Pair position() const {
        Pair p;
        SDL_GetWindowPosition(handle,&p[0],&p[1]);
        return p;
    }
    void windowed() const {
        if (mode!="windowed") throw std::runtime_error("Switch to windowed mode first");
    }
    // Limit the width first so rounding the height cannot violate the bounds.
    Pair fit(Pair p) const {
        if (!ratio) return {std::clamp(p[0],minimum[0],maximum[0]),std::clamp(p[1],minimum[1],maximum[1])};
        int lo=std::max(minimum[0],int(std::ceil(minimum[1]*ratio)));
        int hi=std::min(maximum[0],int(std::floor(maximum[1]*ratio)));
        if (lo>hi) throw std::invalid_argument("Aspect ratio conflicts with size limits");
        int w=std::clamp(p[0],lo,hi);
        return {w,int(std::round(w/ratio))};
    }
    void limits(Pair low, Pair high, double aspect) {
        validate(low);
        validate(high);
        if (low[0]>high[0] || low[1]>high[1] || !std::isfinite(aspect) ||
            (aspect!=0 && (aspect<1./16384 || aspect>16384)))
            throw std::invalid_argument("Invalid size limits or aspect ratio");
        Window next=*this;
        next.minimum=low; next.maximum=high; next.ratio=aspect;
        Pair target=next.fit(size());
        *this=next;
        if (mode=="windowed") {
            applyLimits();
            if (target!=size()) SDL_SetWindowSize(handle,target[0],target[1]);
        }
    }
    void applyLimits() const {
        SDL_SetWindowMinimumSize(handle,1,1);
        SDL_SetWindowMaximumSize(handle,maximum[0],maximum[1]);
        SDL_SetWindowMinimumSize(handle,minimum[0],minimum[1]);
    }
    void resized() const {
        if (mode!="windowed" || !ratio || SDL_GetWindowFlags(handle)&(SDL_WINDOW_MAXIMIZED|SDL_WINDOW_MINIMIZED)) return;
        auto p=size(), target=fit(p);
        if (target!=p) SDL_SetWindowSize(handle,target[0],target[1]);
    }
    void restore() {
        check(SDL_SetWindowFullscreen(handle,0));
        mode="windowed";
        SDL_SetWindowDisplayMode(handle,nullptr);
        SDL_SetWindowBordered(handle,SDL_bool(bordered));
        SDL_SetWindowResizable(handle,SDL_bool(resizable));
        applyLimits();
        auto p=fit({saved.w,saved.h});
        SDL_SetWindowSize(handle,p[0],p[1]);
        SDL_SetWindowPosition(handle,saved.x,saved.y);
        if (maximized) SDL_MaximizeWindow(handle);
    }
    void change(const std::string& target, Mode spec={}, int index=-1) {
        if (target!="windowed" && target!="fullscreen" && target!="borderless" && target!="exclusive")
            throw std::invalid_argument("Expected windowed, fullscreen, borderless or exclusive");
        if (target!="exclusive" && spec!=Mode{})
            throw std::invalid_argument("Resolution and refresh rate require exclusive mode");
        if (target=="windowed") {
            if (mode!="windowed") restore();
            return;
        }
        if (index==-1) index=monitor();
        auto rect=bounds(index);
        SDL_DisplayMode display{};
        if (target=="exclusive") display=select(index,spec);
        if (mode=="windowed") {
            maximized=(SDL_GetWindowFlags(handle)&SDL_WINDOW_MAXIMIZED)!=0;
            if (maximized || (SDL_GetWindowFlags(handle)&SDL_WINDOW_MINIMIZED)) SDL_RestoreWindow(handle);
            SDL_GetWindowSize(handle,&saved.w,&saved.h);
            SDL_GetWindowPosition(handle,&saved.x,&saved.y);
        } else {
            check(SDL_SetWindowFullscreen(handle,0));
        }
        try {
            SDL_SetWindowMinimumSize(handle,1,1);
            SDL_SetWindowMaximumSize(handle,16384,16384);
            SDL_SetWindowResizable(handle,SDL_FALSE);
            SDL_SetWindowBordered(handle,SDL_bool(target!="borderless" && bordered));
            SDL_SetWindowPosition(handle,SDL_WINDOWPOS_CENTERED_DISPLAY(index),SDL_WINDOWPOS_CENTERED_DISPLAY(index));
            if (target=="borderless") {
                SDL_SetWindowSize(handle,rect.w,rect.h);
                SDL_SetWindowPosition(handle,rect.x,rect.y);
            } else {
                check(SDL_SetWindowDisplayMode(handle,target=="exclusive" ? &display : nullptr));
                check(SDL_SetWindowFullscreen(handle,target=="exclusive" ? SDL_WINDOW_FULLSCREEN : SDL_WINDOW_FULLSCREEN_DESKTOP));
            }
            if (target=="exclusive") exclusive=spec;
            mode=preferred=target;
        } catch (...) {
            restore();
            throw;
        }
    }
    void toggle() {
        if (mode=="windowed") change(preferred,preferred=="exclusive" ? exclusive : Mode{});
        else restore();
    }
};
}
