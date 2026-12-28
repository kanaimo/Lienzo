#include "SystemMemoryProbe.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#include <dxgi1_4.h>
#include <sstream>
#else
#include <fstream>
#include <sys/utsname.h>
#include <unistd.h>
#endif

namespace p1 {

std::string queryOsDescription() {
#ifdef _WIN32
    OSVERSIONINFOEXW osvi{};
    osvi.dwOSVersionInfoSize = sizeof(osvi);
    // RtlGetVersion evita compat shims de GetVersionEx
    using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOEXW);
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (ntdll) {
        auto fn = reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
        if (fn && fn(&osvi) == 0) {
            std::ostringstream ss;
            ss << "Windows " << osvi.dwMajorVersion << "." << osvi.dwMinorVersion
               << " (Build " << osvi.dwBuildNumber << ")";
            return ss.str();
        }
    }
    return "Windows (version unknown)";
#else
    struct utsname uts{};
    if (uname(&uts) == 0) {
        return std::string(uts.sysname) + " " + uts.release + " " + uts.machine;
    }
    return "POSIX";
#endif
}

SystemMemorySnapshot queryProcessAndGpuMemory() {
    SystemMemorySnapshot snap{};
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                             sizeof(pmc))) {
        snap.processWorkingSetMB = static_cast<double>(pmc.WorkingSetSize) / (1024.0 * 1024.0);
    }

    // Consultar memoria local DXGI (adaptador 0). No siempre refleja VRAM exclusiva en iGPUs compartidas,
    // pero registra el dato real reportado por DXGI sin inventar cifras.
    static IDXGIAdapter3* s_adapter3 = nullptr;
    static bool s_triedInit = false;
    if (!s_triedInit) {
        s_triedInit = true;
        IDXGIFactory4* factory = nullptr;
        const IID kIID_IDXGIFactory4 = {0x1bc6ea02, 0xef36, 0x464f, {0xbf, 0x0c, 0x21, 0xca, 0x39, 0xe5, 0x16, 0x8a}};
        const IID kIID_IDXGIAdapter3 = {0x64596774, 0x2708, 0x4167, {0xbb, 0x0e, 0x4d, 0x5e, 0x60, 0xce, 0x0f, 0xc9}};

        if (SUCCEEDED(CreateDXGIFactory1(kIID_IDXGIFactory4, reinterpret_cast<void**>(&factory))) && factory) {
            IDXGIAdapter1* adapter1 = nullptr;
            if (SUCCEEDED(factory->EnumAdapters1(0, &adapter1)) && adapter1) {
                adapter1->QueryInterface(kIID_IDXGIAdapter3, reinterpret_cast<void**>(&s_adapter3));
                adapter1->Release();
            }
            factory->Release();
        }
    }
    if (s_adapter3) {
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (SUCCEEDED(s_adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) {
            snap.gpuLocalMemMB = static_cast<double>(info.CurrentUsage) / (1024.0 * 1024.0);
        }
    }
#else
    std::ifstream statm("/proc/self/statm");
    long pages = 0;
    long resident = 0;
    if (statm >> pages >> resident) {
        const long pageSize = sysconf(_SC_PAGESIZE);
        snap.processWorkingSetMB = (static_cast<double>(resident) * static_cast<double>(pageSize)) / (1024.0 * 1024.0);
    }
#endif
    return snap;
}

} // namespace p1
