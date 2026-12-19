#pragma once
#include <algorithm>
#include <cmath>

namespace blue {
// Half-open pixel bounds in the orthographic light target. The same
// conservative projection drives culling, clearing and caster selection.
struct ShadowRegion {
    int left=0,bottom=0,right=0,top=0;
    int width() const { return right-left; }
    int height() const { return top-bottom; }
    int area() const { return width()*height(); }
    bool overlaps(ShadowRegion b) const {
        return left<b.right && right>b.left && bottom<b.top && top>b.bottom;
    }
    void include(ShadowRegion b) {
        if (!area()) { *this=b; return; }
        left=std::min(left,b.left);
        bottom=std::min(bottom,b.bottom);
        right=std::max(right,b.right);
        top=std::max(top,b.top);
    }
    static ShadowRegion project(const double* center,const double* radius,int size) {
        // Clamp before conversion. Keep a guard at rasterization boundaries.
        auto edge=[size](double value) {
            return (.5+.5*std::clamp(value,-1.,1.))*size;
        };
        for (int i=0;i<2;++i)
            if (!std::isfinite(center[i]) || !std::isfinite(radius[i])) return {0,0,size,size};
        return {std::max(0,int(std::floor(edge(center[0]-radius[0])))-2),
                std::max(0,int(std::floor(edge(center[1]-radius[1])))-2),
                std::min(size,int(std::ceil(edge(center[0]+radius[0])))+2),
                std::min(size,int(std::ceil(edge(center[1]+radius[1])))+2)};
    }
};

// Damage includes old coverage, so removing or moving an object restores
// surfaces that were behind it. A matching suffix survives insertions.
template<class List>
ShadowRegion shadowDamage(const List& last,const List& current) {
    ShadowRegion result;
    std::size_t a=last.size(), b=current.size();
    if (a==b) {
        for (std::size_t i=0;i<a;++i) {
            if (last[i]==current[i]) continue;
            result.include(last[i].region);
            result.include(current[i].region);
        }
    } else {
        std::size_t i=0;
        while (i<a && i<b && last[i]==current[i]) ++i;
        while (i<a && i<b && last[a-1]==current[b-1]) { --a; --b; }
        for (auto k=i;k<a;++k) result.include(last[k].region);
        for (auto k=i;k<b;++k) result.include(current[k].region);
    }
    return result;
}
} // namespace blue
