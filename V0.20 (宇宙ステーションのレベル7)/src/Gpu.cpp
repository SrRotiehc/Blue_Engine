#include "Gpu.h"
#include <nanobind/stl/string.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace blue {
namespace {
namespace py = nanobind;
namespace fs = std::filesystem;
struct Gpu {
    std::string slot, driver, name;
    bool boot;
};

std::string readId(const fs::path& file) {
    std::ifstream stream(file);
    std::string value;
    stream >> value;
    return value;
}

std::string gpuName(std::string vendor, std::string device) {
    vendor = vendor.size() == 6 ? vendor.substr(2) : "0000";
    device = device.size() == 6 ? device.substr(2) : "0000";
    std::string brand, name;
    for (auto path : {"/usr/share/hwdata/pci.ids", "/usr/share/misc/pci.ids", "/usr/share/pci.ids"}) {
        std::ifstream file(path);
        if (!file) continue;
        std::string line;
        while (std::getline(file, line)) {
            if (line.empty() || line[0] == '#') continue;
            if (line[0] != '\t') {
                if (!brand.empty()) break;
                if (line.compare(0, 6, vendor + "  ") == 0) brand = line.substr(6);
            } else if (!brand.empty() && line.compare(1, 4, device) == 0 && line.size() >= 7) {
                name = line.substr(7);
                break;
            }
        }
        if (!brand.empty()) break;
    }
    if (vendor == "10de") brand = "NVIDIA";
    if (vendor == "1002" || vendor == "1022") brand = "AMD";
    if (vendor == "8086") brand = "Intel";
    if (name.empty()) return brand.empty() ? "GPU " + vendor + ":" + device :
                                             brand + " GPU (device " + device + ")";
    auto start = name.rfind('[');
    if (name.back() == ']' && start != std::string::npos)
        name = name.substr(start+1, name.size()-start-2);
    auto same = [](unsigned char a, unsigned char b) { return std::tolower(a) == std::tolower(b); };
    if (name.size() >= brand.size() && std::equal(brand.begin(), brand.end(), name.begin(), same)) return name;
    return brand + " " + name;
}

std::vector<Gpu> listGpus() {
    std::vector<Gpu> gpus;
    std::error_code ec;
    for (fs::directory_iterator it("/sys/bus/pci/devices", ec), end; !ec && it != end; it.increment(ec)) {
        const auto& dir = it->path();
        if (readId(dir/"class").compare(0, 4, "0x03") != 0) continue;
        std::error_code err;
        auto driver = fs::read_symlink(dir/"driver", err).filename().string();
        if (err || driver.empty() || driver == "vfio-pci" || driver == "pci-stub") continue;
        gpus.push_back({dir.filename().string(), driver, gpuName(readId(dir/"vendor"), readId(dir/"device")),
                        readId(dir/"boot_vga") == "1"});
    }
    std::sort(gpus.begin(), gpus.end(), [](const Gpu& a, const Gpu& b) {
        return a.boot != b.boot ? a.boot : a.slot < b.slot;
    });
    return gpus;
}

// Keep os.environ and the driver's process environment in sync. Restore the
// user's original values before changing selection, including unset variables.
void selectGpu(const std::vector<Gpu>& gpus, int index, py::dict& backup) {
    py::object env = py::module_::import_("os").attr("environ");
    for (auto [key, value] : backup) {
        if (value.is_none()) env.attr("pop")(key, py::none());
        else env[key] = value;
    }
    backup = py::dict();
    if (index < 0) return;
    const auto& gpu = gpus[index];
    auto set = [&](const char* key, const std::string& value) {
        backup[key] = env.attr("get")(key);
        env[key] = value;
    };
    auto egl = [&](const char* path) {
        std::error_code error;
        if (fs::exists(path, error)) set("__EGL_VENDOR_LIBRARY_FILENAMES", path);
    };
    if (gpu.driver == "nvidia") {
        set("__NV_PRIME_RENDER_OFFLOAD", "1");
        set("__GLX_VENDOR_LIBRARY_NAME", "nvidia");
        set("__VK_LAYER_NV_optimus", "NVIDIA_only");
        egl("/usr/share/glvnd/egl_vendor.d/10_nvidia.json");
    } else {
        std::string slot = gpu.slot;
        for (char& c : slot) if (c == ':' || c == '.') c = '_';
        set("DRI_PRIME", "pci-" + slot);
        if (std::any_of(gpus.begin(), gpus.end(), [](const Gpu& g) { return g.boot && g.driver == "nvidia"; })) {
            set("__GLX_VENDOR_LIBRARY_NAME", "mesa");
            egl("/usr/share/glvnd/egl_vendor.d/50_mesa.json");
        }
    }
}

std::string describe(py::list self) {
    if (!py::len(self)) return "Available GPUs: none found (the system default is used)";
    std::ostringstream out;
    out << "Available GPUs:";
    py::list tags = self.attr("_tags");
    for (std::size_t i = 0; i < py::len(self); ++i) {
        out << "\n  " << i << ": " << py::cast<std::string>(py::str(self[i]));
        if (i < py::len(tags)) out << py::cast<std::string>(tags[i]);
    }
    return out.str();
}
} // namespace

void bindGpu(nanobind::module_& module, const bool& contextActive) {
    // Preserve list indexing, iteration and the numbered V0.15 printout.
    auto builtins = py::module_::import_("builtins");
    py::dict methods;
    methods["__module__"] = module.attr("__name__");
    methods["__str__"] = py::cpp_function(&describe, py::is_method());
    methods["__repr__"] = methods["__str__"];
    py::object listType = builtins.attr("type")("_GPUList", py::make_tuple(builtins.attr("list")), methods);
    module.attr("_GPUList") = listType;
    struct Selection {
        int index = -1;
        py::dict backup;
    };
    auto state = std::make_shared<Selection>();
    module.def("setGPU", [listType, &contextActive, state](py::object index) {
        auto gpus = listGpus();
        if (contextActive && !index.is_none())
            throw std::runtime_error("setGPU must be called before start()");
        if (!contextActive) {
            int next = -1;
            if (!index.is_none()) {
                if (py::isinstance<py::bool_>(index) || !PyIndex_Check(index.ptr()))
                    throw py::type_error("setGPU needs an integer GPU index or None");
                auto number = py::steal<py::object>(PyNumber_Index(index.ptr()));
                if (!number.is_valid()) throw py::python_error();
                int overflow = 0;
                long value = PyLong_AsLongAndOverflow(number.ptr(), &overflow);
                if (overflow || value < 0 || static_cast<std::size_t>(value) >= gpus.size())
                    throw py::value_error("GPU does not exist. Use print(setGPU()) to list devices.");
                next = static_cast<int>(value);
            }
            selectGpu(gpus, next, state->backup);
            state->index = next;
        }
        py::list result = py::cast<py::list>(listType());
        py::list tags;
        for (int i = 0; i < static_cast<int>(gpus.size()); ++i) {
            const auto& g = gpus[i];
            result.append(g.name + " (" + g.driver + ", " + g.slot + ")");
            std::string tag = g.boot ? "default" : "";
            if (i == state->index) tag += tag.empty() ? "selected" : ", selected";
            tags.append(tag.empty() ? std::string() : "  [" + tag + "]");
        }
        result.attr("_tags") = tags;
        return result;
    }, py::arg("index").none() = py::none());
}
} // namespace blue
