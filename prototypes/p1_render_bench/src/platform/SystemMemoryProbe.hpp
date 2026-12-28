#pragma once

#include <string>

namespace p1 {

struct SystemMemorySnapshot {
    double processWorkingSetMB = 0.0;
    double gpuLocalMemMB = -1.0; // -1.0 si no es observable por plataforma
};

std::string queryOsDescription();
SystemMemorySnapshot queryProcessAndGpuMemory();

} // namespace p1
