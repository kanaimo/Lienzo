#pragma once

#include <string>

namespace p3 {

struct SystemMemorySnapshot {
    double processWorkingSetMB = -1.0;
    double gpuLocalMemMB = -1.0;
};

std::string queryOsDescription();
SystemMemorySnapshot queryProcessAndGpuMemory();

} // namespace p3
