#pragma once
#include <algorithm>
#include <filesystem>
#include <string>

namespace blue {
namespace fs = std::filesystem;

// Automatic file references stay inside the asset directory. The game can
// still explicitly pass another path through loadModel(texture=...).
inline std::string localAsset(const fs::path& root, const fs::path& parent, std::string name) {
    if (name.empty() || name.find('\0') != std::string::npos || name.find("://") != std::string::npos)
        return {};
    std::replace(name.begin(), name.end(), '\\', '/');
    std::error_code ec;
    auto path = fs::weakly_canonical(parent / fs::path(name), ec);
    if (ec || !fs::is_regular_file(path, ec)) return {};
    const auto relative = path.lexically_relative(root);
    if (relative.empty() || *relative.begin() == "..") return {};
    if (fs::file_size(path, ec) > 512ull * 1024 * 1024 || ec) return {};
    return path.string();
}
} // namespace blue
