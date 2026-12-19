#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_set>

namespace blue {
struct Lighting {
    using Vector = std::array<float,3>;
    bool enabled=true, shadows=true, normalMaps=true;
    Vector direction{-0.65f,1,0.55f}, sun{255,240,216}, sky{174,206,255}, ground{153,136,130};
    float intensity=1.35f, ambient=.42f, specular=.2f, shininess=48, exposure=1, normalStrength=1;
    float indirect=.55f, bounceRadius=1.6f, distance=24, bias=.65f, strength=.87f;
    int size=2048, filter=1;

    bool needsMap() const { return enabled && (shadows || indirect>0); }

    static Lighting read(const std::string& path, bool optional=false) {
        Lighting v;
        if (path.find('\0')!=std::string::npos)
            throw std::invalid_argument("Lighting path contains a null character");
        if (optional && !std::filesystem::exists(path)) return v;
        std::ifstream in(path);
        if (!in) throw std::runtime_error("Cannot open lighting settings: "+path);
        std::unordered_set<std::string> seen;
        int line=0;
        std::string text;
        while (std::getline(in,text)) {
            ++line;
            text=text.substr(0,text.find('#'));
            auto eq=text.find('=');
            if (eq!=std::string::npos) text[eq]=' ';
            std::istringstream row(text);
            row.imbue(std::locale::classic());
            std::string key;
            if (!(row>>key)) continue;
            auto fail=[&]() {
                throw std::invalid_argument(path+":"+std::to_string(line)+": invalid or repeated lighting setting "+key);
            };
            if (eq==std::string::npos || !seen.insert(key).second) fail();
            auto scalar=[&](auto& x,double lo,double hi) {
                if (!(row>>x) || !(x>=lo && x<=hi)) fail();
            };
            auto flag=[&](bool& b){ if (!(row>>std::boolalpha>>b)) fail(); };
            auto color=[&](Vector& rgb){ for (auto& x:rgb) scalar(x,0,255); };
            if (key=="enabled") flag(v.enabled);
            else if (key=="shadows") flag(v.shadows);
            else if (key=="normal_maps") flag(v.normalMaps);
            else if (key=="sun_direction") {
                float length=0;
                for (auto& x:v.direction) { scalar(x,-10000,10000); length+=x*x; }
                if (length<1e-10f) fail();
            }
            else if (key=="sun_color") color(v.sun);
            else if (key=="sky_color") color(v.sky);
            else if (key=="ground_color") color(v.ground);
            else if (key=="sun_intensity") scalar(v.intensity,0,32);
            else if (key=="ambient") scalar(v.ambient,0,8);
            else if (key=="specular") scalar(v.specular,0,8);
            else if (key=="shininess") scalar(v.shininess,1,512);
            else if (key=="exposure") scalar(v.exposure,0,16);
            else if (key=="normal_strength") scalar(v.normalStrength,0,8);
            else if (key=="indirect") scalar(v.indirect,0,4);
            else if (key=="bounce_radius") scalar(v.bounceRadius,.01,100);
            else if (key=="shadow_distance") scalar(v.distance,.1,5000);
            else if (key=="shadow_bias") scalar(v.bias,0,16);
            else if (key=="shadow_strength") scalar(v.strength,0,1);
            else if (key=="shadow_filter") scalar(v.filter,0,2);
            else if (key=="shadow_size") {
                scalar(v.size,128,4096);
                if (v.size & (v.size-1)) fail();
            }
            else fail();
            std::string extra;
            if (row>>extra) fail();
        }
        if (in.bad()) throw std::runtime_error("Error reading lighting settings: "+path);
        return v;
    }
};
}
