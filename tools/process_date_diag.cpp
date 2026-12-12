#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr std::uint32_t kEncodedBase = 0x029C55C0;
constexpr std::uint32_t kDateObjectOffset = 0x460;
constexpr std::uint32_t kEncodedDateOffset = 0x468;
constexpr std::uint32_t kYearOffset = 0x478;
constexpr std::uint32_t kMonthOffset = 0x488;
constexpr std::uint32_t kDayOffset = 0x480;
constexpr std::uint32_t kDayYearOffset = 0x484;
constexpr std::uint32_t kMonthLengthOffset = 0x47C;
constexpr std::uint32_t kStateReadSize = 0x500;
constexpr std::size_t kChunkSize = 4 * 1024 * 1024;

std::uint32_t read_u32(const std::uint8_t* base, std::uint32_t offset) {
    std::uint32_t value = 0;
    std::memcpy(&value, base + offset, sizeof(value));
    return value;
}

DWORD find_process(const char* name) {
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) return 0;

    PROCESSENTRY32 process{};
    process.dwSize = sizeof(process);
    DWORD result = 0;
    if (Process32First(snapshot, &process)) {
        do {
            if (_stricmp(process.szExeFile, name) == 0) {
                result = process.th32ProcessID;
                break;
            }
        } while (Process32Next(snapshot, &process));
    }
    CloseHandle(snapshot);
    return result;
}

bool module_range(HANDLE process, std::uintptr_t& begin, std::uintptr_t& end) {
    HMODULE modules[256]{};
    DWORD needed = 0;
    if (!EnumProcessModules(process, modules, sizeof(modules), &needed)) return false;

    char main_name[MAX_PATH]{};
    if (!GetModuleBaseNameA(process, modules[0], main_name,
                            static_cast<DWORD>(std::size(main_name)))) {
        return false;
    }
    if (_stricmp(main_name, "hoi4.exe") != 0) return false;

    MODULEINFO info{};
    if (!GetModuleInformation(process, modules[0], &info, sizeof(info))) return false;
    begin = reinterpret_cast<std::uintptr_t>(info.lpBaseOfDll);
    end = begin + info.SizeOfImage;
    return true;
}

void dump_candidate(HANDLE process, std::uintptr_t encoded_address,
                    std::uintptr_t module_begin, std::uintptr_t module_end) {
    std::array<std::uint8_t, kStateReadSize> state{};
    const auto candidate = encoded_address - kEncodedDateOffset;
    SIZE_T read = 0;
    if (!ReadProcessMemory(process, reinterpret_cast<const void*>(candidate),
                           state.data(), state.size(), &read) ||
        read != state.size()) {
        return;
    }

    std::uintptr_t vtable = 0;
    std::memcpy(&vtable, state.data() + kDateObjectOffset, sizeof(vtable));
    if (vtable < module_begin || vtable >= module_end) return;

    const std::uint32_t encoded = read_u32(state.data(), kEncodedDateOffset);
    const std::uint32_t object_encoded =
        read_u32(state.data(), kDateObjectOffset + 8);
    const std::uint32_t year_delta = read_u32(state.data(), kYearOffset);
    const std::uint32_t month_length = read_u32(state.data(), kMonthLengthOffset);
    const std::uint32_t day0 = read_u32(state.data(), kDayOffset);
    const std::uint32_t day_year0 = read_u32(state.data(), kDayYearOffset);
    const std::uint32_t month0 = read_u32(state.data(), kMonthOffset);

    const auto delta = static_cast<std::int64_t>(
        static_cast<std::int32_t>(encoded)) -
        static_cast<std::int32_t>(kEncodedBase);
    const auto day_index = delta / 24;
    const auto hour = delta % 24;
    const auto fixed_year_delta = day_index / 365;
    const auto fixed_day_year = day_index - fixed_year_delta * 365;

    std::printf(
        "candidate=%p encoded=%p raw=0x%08X object_raw=0x%08X "
        "vtable=%p delta=%lld day=%lld hour=%lld "
        "cache=[year_delta=%u,month_len=%u,day0=%u,doy0=%u,month0=%u] "
        "fixed=[year_delta=%lld,doy=%lld]\n",
        reinterpret_cast<void*>(candidate),
        reinterpret_cast<void*>(encoded_address),
        encoded, object_encoded, reinterpret_cast<void*>(vtable),
        static_cast<long long>(delta), static_cast<long long>(day_index),
        static_cast<long long>(hour),
        year_delta, month_length, day0, day_year0, month0,
        static_cast<long long>(fixed_year_delta),
        static_cast<long long>(fixed_day_year));
}

void dump_cache_candidate(HANDLE process, std::uintptr_t candidate,
                          std::uintptr_t module_begin,
                          std::uintptr_t module_end) {
    std::array<std::uint8_t, kStateReadSize> state{};
    SIZE_T read = 0;
    if (!ReadProcessMemory(process, reinterpret_cast<const void*>(candidate),
                           state.data(), state.size(), &read) ||
        read != state.size()) {
        return;
    }

    std::uintptr_t vtable = 0;
    std::memcpy(&vtable, state.data() + kDateObjectOffset, sizeof(vtable));
    const bool vtable_in_module =
        vtable >= module_begin && vtable < module_end;
    const std::uint32_t encoded = read_u32(state.data(), kEncodedDateOffset);
    const std::uint32_t object_encoded =
        read_u32(state.data(), kDateObjectOffset + 8);
    const std::uint32_t year_delta = read_u32(state.data(), kYearOffset);
    const std::uint32_t month_length = read_u32(state.data(), kMonthLengthOffset);
    const std::uint32_t day0 = read_u32(state.data(), kDayOffset);
    const std::uint32_t day_year0 = read_u32(state.data(), kDayYearOffset);
    const std::uint32_t month0 = read_u32(state.data(), kMonthOffset);
    const auto delta = static_cast<std::int64_t>(
        static_cast<std::int32_t>(encoded)) -
        static_cast<std::int32_t>(kEncodedBase);

    std::printf(
        "cache_candidate=%p vtable=%p vtable_in_module=%u "
        "raw=0x%08X object_raw=0x%08X delta=%lld "
        "cache=[year_delta=%u,month_len=%u,day0=%u,doy0=%u,month0=%u]\n",
        reinterpret_cast<void*>(candidate), reinterpret_cast<void*>(vtable),
        vtable_in_module ? 1u : 0u, encoded, object_encoded,
        static_cast<long long>(delta),
        year_delta, month_length, day0, day_year0, month0);
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2 || argc > 8) {
        std::puts(
            "Usage:\n"
            "  process_date_diag.exe <encoded-hex> [pid]\n"
            "  process_date_diag.exe --cache <year_delta> <month_len> "
            "<day0> <doy0> <month0> [pid]\n"
            "  process_date_diag.exe --state <candidate-hex> [samples] [pid]");
        return 2;
    }

    const bool cache_mode = std::strcmp(argv[1], "--cache") == 0;
    const bool state_mode = std::strcmp(argv[1], "--state") == 0;
    std::uint32_t encoded = 0;
    std::uintptr_t state_address = 0;
    unsigned state_samples = 5;
    std::array<std::uint32_t, 5> cache_values{};
    const char* pid_arg = nullptr;
    if (state_mode) {
        if (argc < 3) {
            std::puts("--state requires a candidate address.");
            return 2;
        }
        state_address = static_cast<std::uintptr_t>(
            std::strtoull(argv[2], nullptr, 0));
        if (argc >= 4) {
            state_samples = static_cast<unsigned>(
                std::strtoul(argv[3], nullptr, 10));
        }
        if (argc >= 5) pid_arg = argv[4];
    } else if (cache_mode) {
        if (argc < 7) {
            std::puts("--cache requires five values.");
            return 2;
        }
        for (std::size_t i = 0; i < cache_values.size(); ++i) {
            cache_values[i] = static_cast<std::uint32_t>(
                std::strtoul(argv[2 + i], nullptr, 0));
        }
        if (argc == 8) pid_arg = argv[7];
    } else {
        char* end = nullptr;
        encoded = static_cast<std::uint32_t>(
            std::strtoul(argv[1], &end, 0));
        if (!end || *end != '\0') {
            std::puts("Invalid encoded value.");
            return 3;
        }
        if (argc == 3) pid_arg = argv[2];
    }

    DWORD pid = pid_arg
        ? static_cast<DWORD>(std::strtoul(pid_arg, nullptr, 10))
        : find_process("hoi4.exe");
    if (!pid) {
        std::puts("hoi4.exe is not running.");
        return 4;
    }

    HANDLE process = OpenProcess(
        PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ,
        FALSE, pid);
    if (!process) {
        std::printf("OpenProcess failed: %lu\n", GetLastError());
        return 5;
    }

    std::uintptr_t module_begin = 0;
    std::uintptr_t module_end = 0;
    if (!module_range(process, module_begin, module_end)) {
        std::puts("Unable to locate the target hoi4.exe image.");
        CloseHandle(process);
        return 6;
    }

    auto* chunk = static_cast<std::uint8_t*>(VirtualAlloc(
        nullptr, kChunkSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!chunk) {
        CloseHandle(process);
        return 7;
    }

    SYSTEM_INFO system{};
    GetNativeSystemInfo(&system);
    auto cursor = reinterpret_cast<std::uintptr_t>(
        system.lpMinimumApplicationAddress);
    const auto maximum = reinterpret_cast<std::uintptr_t>(
        system.lpMaximumApplicationAddress);
    unsigned hits = 0;

    if (state_mode) {
        std::printf(
            "Monitoring pid=%lu candidate=%p samples=%u\n",
            pid, reinterpret_cast<void*>(state_address), state_samples);
        for (unsigned i = 0; i < state_samples; ++i) {
            std::printf("sample=%u ", i + 1);
            dump_cache_candidate(process, state_address,
                                 module_begin, module_end);
            if (i + 1 < state_samples) Sleep(1000);
        }
        CloseHandle(process);
        return 0;
    }

    if (cache_mode) {
        std::printf(
            "Searching pid=%lu cache=[year_delta=%u,month_len=%u,"
            "day0=%u,doy0=%u,month0=%u] module=%p-%p\n",
            pid, cache_values[0], cache_values[1], cache_values[2],
            cache_values[3], cache_values[4],
            reinterpret_cast<void*>(module_begin),
            reinterpret_cast<void*>(module_end));
    } else {
        std::printf(
            "Searching pid=%lu encoded=0x%08X module=%p-%p\n",
            pid, encoded,
            reinterpret_cast<void*>(module_begin),
            reinterpret_cast<void*>(module_end));
    }

    while (cursor < maximum) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQueryEx(process, reinterpret_cast<const void*>(cursor),
                           &mbi, sizeof(mbi)) == 0) {
            break;
        }

        const auto region_begin = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
        const auto region_end = region_begin + mbi.RegionSize;
        const DWORD access = mbi.Protect & 0xFF;
        const bool readable =
            mbi.State == MEM_COMMIT &&
            (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) == 0 &&
            (access == PAGE_READONLY ||
             access == PAGE_READWRITE ||
             access == PAGE_WRITECOPY ||
             access == PAGE_EXECUTE_READ ||
             access == PAGE_EXECUTE_READWRITE ||
             access == PAGE_EXECUTE_WRITECOPY);

        if (readable) {
            for (std::uintptr_t chunk_begin = region_begin;
                 chunk_begin < region_end;
                 chunk_begin += kChunkSize) {
                const SIZE_T requested = static_cast<SIZE_T>(
                    region_end - chunk_begin < kChunkSize
                        ? region_end - chunk_begin
                        : kChunkSize);
                SIZE_T bytes_read = 0;
                if (!ReadProcessMemory(process,
                                       reinterpret_cast<const void*>(chunk_begin),
                                       chunk, requested, &bytes_read)) {
                    continue;
                }

                if (cache_mode) {
                    for (SIZE_T offset = 0; offset + kStateReadSize <= bytes_read;
                         offset += 4) {
                        bool matches = true;
                        for (std::size_t i = 0; i < cache_values.size(); ++i) {
                            if (cache_values[i] == 0xFFFFFFFFu) continue;
                            std::uint32_t value = 0;
                            std::memcpy(
                                &value,
                                chunk + offset + kYearOffset + i * 4,
                                sizeof(value));
                            if (value != cache_values[i]) {
                                matches = false;
                                break;
                            }
                        }
                        if (!matches) continue;

                        ++hits;
                        dump_cache_candidate(process, chunk_begin + offset,
                                             module_begin, module_end);
                    }
                } else {
                    for (SIZE_T offset = 0; offset + 4 <= bytes_read; offset += 4) {
                        std::uint32_t value = 0;
                        std::memcpy(&value, chunk + offset, sizeof(value));
                        if (value != encoded) continue;

                        ++hits;
                        dump_candidate(process, chunk_begin + offset,
                                       module_begin, module_end);
                    }
                }
            }
        }

        if (region_end <= cursor) break;
        cursor = region_end;
    }

    std::printf("Exact-value occurrences: %u\n", hits);
    VirtualFree(chunk, 0, MEM_RELEASE);
    CloseHandle(process);
    return hits ? 0 : 8;
}
