#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace {

HMODULE g_original = nullptr;
INIT_ONCE g_load_once = INIT_ONCE_STATIC_INIT;

using GetFileVersionInfoA_t = BOOL(WINAPI*)(LPCSTR, DWORD, DWORD, LPVOID);
using GetFileVersionInfoByHandle_t = BOOL(WINAPI*)(HANDLE, LPVOID);
using GetFileVersionInfoExA_t = BOOL(WINAPI*)(DWORD, LPCSTR, DWORD, DWORD, LPVOID);
using GetFileVersionInfoExW_t = BOOL(WINAPI*)(DWORD, LPCWSTR, DWORD, DWORD, LPVOID);
using GetFileVersionInfoSizeA_t = DWORD(WINAPI*)(LPCSTR, LPDWORD);
using GetFileVersionInfoSizeExA_t = DWORD(WINAPI*)(DWORD, LPCSTR, LPDWORD);
using GetFileVersionInfoSizeExW_t = DWORD(WINAPI*)(DWORD, LPCWSTR, LPDWORD);
using GetFileVersionInfoSizeW_t = DWORD(WINAPI*)(LPCWSTR, LPDWORD);
using GetFileVersionInfoW_t = BOOL(WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID);
using VerFindFileA_t = DWORD(WINAPI*)(DWORD, LPSTR, LPSTR, LPSTR, LPSTR, PUINT, LPSTR, PUINT);
using VerFindFileW_t = DWORD(WINAPI*)(DWORD, LPWSTR, LPWSTR, LPWSTR, LPWSTR, PUINT, LPWSTR, PUINT);
using VerInstallFileA_t = DWORD(WINAPI*)(DWORD, LPSTR, LPSTR, LPSTR, LPSTR, LPSTR, LPSTR, PUINT);
using VerInstallFileW_t = DWORD(WINAPI*)(DWORD, LPWSTR, LPWSTR, LPWSTR, LPWSTR, LPWSTR, LPWSTR, PUINT);
using VerLanguageNameA_t = DWORD(WINAPI*)(DWORD, LPSTR, DWORD);
using VerLanguageNameW_t = DWORD(WINAPI*)(DWORD, LPWSTR, DWORD);
using VerQueryValueA_t = BOOL(WINAPI*)(LPCVOID, LPCSTR, LPVOID*, PUINT);
using VerQueryValueW_t = BOOL(WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT);

GetFileVersionInfoA_t g_GetFileVersionInfoA = nullptr;
GetFileVersionInfoByHandle_t g_GetFileVersionInfoByHandle = nullptr;
GetFileVersionInfoExA_t g_GetFileVersionInfoExA = nullptr;
GetFileVersionInfoExW_t g_GetFileVersionInfoExW = nullptr;
GetFileVersionInfoSizeA_t g_GetFileVersionInfoSizeA = nullptr;
GetFileVersionInfoSizeExA_t g_GetFileVersionInfoSizeExA = nullptr;
GetFileVersionInfoSizeExW_t g_GetFileVersionInfoSizeExW = nullptr;
GetFileVersionInfoSizeW_t g_GetFileVersionInfoSizeW = nullptr;
GetFileVersionInfoW_t g_GetFileVersionInfoW = nullptr;
VerFindFileA_t g_VerFindFileA = nullptr;
VerFindFileW_t g_VerFindFileW = nullptr;
VerInstallFileA_t g_VerInstallFileA = nullptr;
VerInstallFileW_t g_VerInstallFileW = nullptr;
VerLanguageNameA_t g_VerLanguageNameA = nullptr;
VerLanguageNameW_t g_VerLanguageNameW = nullptr;
VerQueryValueA_t g_VerQueryValueA = nullptr;
VerQueryValueW_t g_VerQueryValueW = nullptr;

BOOL CALLBACK load_originals(PINIT_ONCE, PVOID, PVOID*) {
    g_original = LoadLibraryA("C:\\Windows\\System32\\version.dll");
    if (!g_original) return FALSE;

#define LOAD(name) g_##name = reinterpret_cast<decltype(g_##name)>(GetProcAddress(g_original, #name))
    LOAD(GetFileVersionInfoA);
    LOAD(GetFileVersionInfoByHandle);
    LOAD(GetFileVersionInfoExA);
    LOAD(GetFileVersionInfoExW);
    LOAD(GetFileVersionInfoSizeA);
    LOAD(GetFileVersionInfoSizeExA);
    LOAD(GetFileVersionInfoSizeExW);
    LOAD(GetFileVersionInfoSizeW);
    LOAD(GetFileVersionInfoW);
    LOAD(VerFindFileA);
    LOAD(VerFindFileW);
    LOAD(VerInstallFileA);
    LOAD(VerInstallFileW);
    LOAD(VerLanguageNameA);
    LOAD(VerLanguageNameW);
    LOAD(VerQueryValueA);
    LOAD(VerQueryValueW);
#undef LOAD

    return g_GetFileVersionInfoA && g_GetFileVersionInfoSizeA && g_VerQueryValueA;
}

bool ensure_originals() {
    PVOID unused = nullptr;
    return InitOnceExecuteOnce(&g_load_once, load_originals, nullptr, &unused) != FALSE;
}

bool is_hoi4_host() {
    char path[MAX_PATH]{};
    if (!GetModuleFileNameA(nullptr, path, static_cast<DWORD>(std::size(path)))) {
        return false;
    }
    const char* name = std::strrchr(path, '\\');
    name = name ? name + 1 : path;
    return _stricmp(name, "hoi4.exe") == 0;
}

DWORD WINAPI load_probe_thread(void*) {
    if (!is_hoi4_host()) return 0;

    char host[MAX_PATH]{};
    if (!GetModuleFileNameA(nullptr, host, static_cast<DWORD>(std::size(host)))) return 1;
    char* slash = std::strrchr(host, '\\');
    if (!slash) return 1;
    *slash = '\0';

    char plugin[MAX_PATH]{};
    std::snprintf(plugin, sizeof(plugin),
                  "%s\\plugins\\hoi4_real_calendar_probe.dll", host);
    HMODULE module = LoadLibraryA(plugin);
    return module ? 0 : 2;
}

} // namespace

extern "C" {

__declspec(dllexport) BOOL WINAPI GetFileVersionInfoA(LPCSTR a, DWORD b, DWORD c, LPVOID d) {
    return ensure_originals() && g_GetFileVersionInfoA
        ? g_GetFileVersionInfoA(a, b, c, d) : FALSE;
}

__declspec(dllexport) BOOL WINAPI GetFileVersionInfoByHandle(HANDLE a, LPVOID b) {
    return ensure_originals() && g_GetFileVersionInfoByHandle
        ? g_GetFileVersionInfoByHandle(a, b) : FALSE;
}

__declspec(dllexport) BOOL WINAPI GetFileVersionInfoExA(
    DWORD a, LPCSTR b, DWORD c, DWORD d, LPVOID e) {
    return ensure_originals() && g_GetFileVersionInfoExA
        ? g_GetFileVersionInfoExA(a, b, c, d, e) : FALSE;
}

__declspec(dllexport) BOOL WINAPI GetFileVersionInfoExW(
    DWORD a, LPCWSTR b, DWORD c, DWORD d, LPVOID e) {
    return ensure_originals() && g_GetFileVersionInfoExW
        ? g_GetFileVersionInfoExW(a, b, c, d, e) : FALSE;
}

__declspec(dllexport) DWORD WINAPI GetFileVersionInfoSizeA(LPCSTR a, LPDWORD b) {
    return ensure_originals() && g_GetFileVersionInfoSizeA
        ? g_GetFileVersionInfoSizeA(a, b) : 0;
}

__declspec(dllexport) DWORD WINAPI GetFileVersionInfoSizeExA(
    DWORD a, LPCSTR b, LPDWORD c) {
    return ensure_originals() && g_GetFileVersionInfoSizeExA
        ? g_GetFileVersionInfoSizeExA(a, b, c) : 0;
}

__declspec(dllexport) DWORD WINAPI GetFileVersionInfoSizeExW(
    DWORD a, LPCWSTR b, LPDWORD c) {
    return ensure_originals() && g_GetFileVersionInfoSizeExW
        ? g_GetFileVersionInfoSizeExW(a, b, c) : 0;
}

__declspec(dllexport) DWORD WINAPI GetFileVersionInfoSizeW(LPCWSTR a, LPDWORD b) {
    return ensure_originals() && g_GetFileVersionInfoSizeW
        ? g_GetFileVersionInfoSizeW(a, b) : 0;
}

__declspec(dllexport) BOOL WINAPI GetFileVersionInfoW(
    LPCWSTR a, DWORD b, DWORD c, LPVOID d) {
    return ensure_originals() && g_GetFileVersionInfoW
        ? g_GetFileVersionInfoW(a, b, c, d) : FALSE;
}

__declspec(dllexport) DWORD WINAPI VerFindFileA(
    DWORD a, LPSTR b, LPSTR c, LPSTR d, LPSTR e, PUINT f, LPSTR g, PUINT h) {
    return ensure_originals() && g_VerFindFileA
        ? g_VerFindFileA(a, b, c, d, e, f, g, h) : 0;
}

__declspec(dllexport) DWORD WINAPI VerFindFileW(
    DWORD a, LPWSTR b, LPWSTR c, LPWSTR d, LPWSTR e, PUINT f, LPWSTR g, PUINT h) {
    return ensure_originals() && g_VerFindFileW
        ? g_VerFindFileW(a, b, c, d, e, f, g, h) : 0;
}

__declspec(dllexport) DWORD WINAPI VerInstallFileA(
    DWORD a, LPSTR b, LPSTR c, LPSTR d, LPSTR e, LPSTR f, LPSTR g, PUINT h) {
    return ensure_originals() && g_VerInstallFileA
        ? g_VerInstallFileA(a, b, c, d, e, f, g, h) : 0;
}

__declspec(dllexport) DWORD WINAPI VerInstallFileW(
    DWORD a, LPWSTR b, LPWSTR c, LPWSTR d, LPWSTR e, LPWSTR f, LPWSTR g, PUINT h) {
    return ensure_originals() && g_VerInstallFileW
        ? g_VerInstallFileW(a, b, c, d, e, f, g, h) : 0;
}

__declspec(dllexport) DWORD WINAPI VerLanguageNameA(DWORD a, LPSTR b, DWORD c) {
    return ensure_originals() && g_VerLanguageNameA
        ? g_VerLanguageNameA(a, b, c) : 0;
}

__declspec(dllexport) DWORD WINAPI VerLanguageNameW(DWORD a, LPWSTR b, DWORD c) {
    return ensure_originals() && g_VerLanguageNameW
        ? g_VerLanguageNameW(a, b, c) : 0;
}

__declspec(dllexport) BOOL WINAPI VerQueryValueA(
    LPCVOID a, LPCSTR b, LPVOID* c, PUINT d) {
    return ensure_originals() && g_VerQueryValueA
        ? g_VerQueryValueA(a, b, c, d) : FALSE;
}

__declspec(dllexport) BOOL WINAPI VerQueryValueW(
    LPCVOID a, LPCWSTR b, LPVOID* c, PUINT d) {
    return ensure_originals() && g_VerQueryValueW
        ? g_VerQueryValueW(a, b, c, d) : FALSE;
}

} // extern "C"

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        ensure_originals();

        HANDLE thread = CreateThread(nullptr, 0, load_probe_thread, nullptr, 0, nullptr);
        if (thread) CloseHandle(thread);
    } else if (reason == DLL_PROCESS_DETACH && g_original) {
        FreeLibrary(g_original);
        g_original = nullptr;
    }
    return TRUE;
}
