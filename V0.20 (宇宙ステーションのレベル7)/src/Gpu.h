#pragma once
#include <nanobind/nanobind.h>

namespace blue {
void bindGpu(nanobind::module_& module, const bool& contextActive);
}
