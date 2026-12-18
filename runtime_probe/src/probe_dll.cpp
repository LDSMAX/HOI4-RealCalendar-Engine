#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <array>
#include <atomic>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <utility>
#include <vector>

#include "real_calendar.h"

namespace {

// Supported HOI4 build. All offsets below are deliberately scoped to this
// fingerprint; a game update must fail closed rather than guess.
constexpr DWORD kExpectedImageSize = 0x038B5000;
constexpr DWORD kExpectedChecksum = 0x036093BA;
constexpr LONG64 kExpectedFileSize = 56600184;
constexpr std::uint32_t kExpectedHourlyTickRva = 0x1F3890;
constexpr std::uint32_t kDayOfMonthFunctionRva = 0x17F710;
constexpr std::uint32_t kMonthIndexFunctionRva = 0x17FAA0;
// 5000 * 365 * 24. This is the signed-division bias used by the engine, not
// the epoch of the date value.
constexpr std::uint32_t kDivisionBias5000Years = 0x029C55C0;

constexpr std::uint32_t kDateObjectOffset = 0x460;
constexpr std::uint32_t kEncodedDateOffset = 0x468;
constexpr std::uint32_t kYearOffset = 0x478;
constexpr std::uint32_t kMonthOffset = 0x488;
constexpr std::uint32_t kDayOffset = 0x480;
constexpr std::uint32_t kDayYearOffset = 0x484;
constexpr std::uint32_t kMonthLengthOffset = 0x47C;
constexpr std::uint32_t kObjectEncodedOffset = 0x8;
constexpr std::uint32_t kGameStateReadSize = 0x490;

// The function prologue ends at the first complete instruction boundary after
// the 14-byte absolute jump. Copying these 21 bytes avoids jumping into the
// middle of "lea rbp,[rsp-0xc8]".
constexpr std::size_t kPatchLength = 21;
constexpr std::array<std::uint8_t, kPatchLength> kExpectedPrologue = {
    0x40, 0x55,                         // push rbp
    0x53,                               // push rbx
    0x56,                               // push rsi
    0x57,                               // push rdi
    0x41, 0x54,                         // push r12
    0x41, 0x55,                         // push r13
    0x41, 0x56,                         // push r14
    0x41, 0x57,                         // push r15
    0x48, 0x8D, 0xAC, 0x24,             // lea rbp,[rsp-0xc8]
    0x38, 0xFF, 0xFF, 0xFF,
};

constexpr std::array<std::uint8_t, 14> kDayOfMonthPrologue = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x57, 0x48,
    0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8,
};

constexpr std::array<std::uint8_t, 14> kMonthIndexPrologue = {
    0x8B, 0x51, 0x08, 0xB8, 0xAB, 0xAA, 0xAA,
    0x2A, 0x81, 0xEA, 0xC0, 0x55, 0x9C, 0x02,
};

constexpr std::size_t kMaxPatchLength = 32;
constexpr std::size_t kGetterPrologueLength = 14;
constexpr std::size_t kMaxProfileBytes = 64 * 1024;
constexpr std::size_t kMaxGameStateReadSize = 0x1000;
constexpr std::size_t kMaxSamples = 25000;
constexpr std::size_t kScanChunkSize = 4 * 1024 * 1024;

enum class ProfileStatus {
    compiled,
    verified,
    candidate,
};

struct BuildProfile {
    ProfileStatus status{ProfileStatus::compiled};
    std::string version{"compiled-default"};
    std::string sha256{};
    DWORD image_size{kExpectedImageSize};
    DWORD pe_checksum{kExpectedChecksum};
    LONG64 file_size{kExpectedFileSize};
    std::uint32_t hourly_tick_rva{kExpectedHourlyTickRva};
    std::uint32_t day_getter_rva{kDayOfMonthFunctionRva};
    std::uint32_t month_getter_rva{kMonthIndexFunctionRva};
    std::uint32_t date_object_offset{kDateObjectOffset};
    std::uint32_t encoded_date_offset{kEncodedDateOffset};
    std::uint32_t year_offset{kYearOffset};
    std::uint32_t month_length_offset{kMonthLengthOffset};
    std::uint32_t day_offset{kDayOffset};
    std::uint32_t day_year_offset{kDayYearOffset};
    std::uint32_t month_offset{kMonthOffset};
    std::uint32_t object_encoded_offset{kObjectEncodedOffset};
    std::uint32_t game_state_read_size{kGameStateReadSize};
    std::size_t patch_length{kPatchLength};
    std::array<std::uint8_t, kMaxPatchLength> hourly_prologue{};
    std::array<std::uint8_t, kGetterPrologueLength> day_getter_prologue{};
    std::array<std::uint8_t, kGetterPrologueLength> month_getter_prologue{};

    bool leap_writes_allowed() const {
        return status == ProfileStatus::compiled ||
               status == ProfileStatus::verified;
    }
};

struct Section {
    char name[9]{};
    std::uint32_t rva{};
    std::uint32_t virtual_size{};
    std::uint32_t raw{};
    std::uint32_t raw_size{};
};

struct ModuleInfo {
    HMODULE module{};
    std::uint8_t* base{};
    IMAGE_NT_HEADERS64* nt{};
    Section sections[32]{};
    std::size_t section_count{};
};

struct HookInfo {
    std::uint32_t string_rva{};
    std::uint32_t instruction_rva{};
    std::uint32_t hourly_tick_rva{};
};

struct Snapshot {
    std::uint32_t encoded{};
    std::uint32_t object_encoded{};
    std::uint32_t cache_year{};
    std::uint32_t cache_month0{};
    std::uint32_t cache_day0{};
    std::uint32_t cache_day_year{};
    std::uint32_t cache_month_length{};
    std::int64_t hour_index{};
    std::uint32_t hour{};
    std::int64_t fixed_year{};
    std::uint32_t fixed_month0{};
    std::uint32_t fixed_day0{};
    std::uint32_t fixed_day_year{};
    bool cache_matches_fixed_calendar{};
    hoirc::GregorianDate leap_date{};
    bool cache_matches_leap_calendar{};
};

using HourlyTickFn = void(__fastcall*)(void*);
using DateGetterFn = std::int32_t(__fastcall*)(void*);

SRWLOCK g_log_lock = SRWLOCK_INIT;
SRWLOCK g_anchor_lock = SRWLOCK_INIT;
HANDLE g_log_file = INVALID_HANDLE_VALUE;
HANDLE g_init_event = nullptr;
HANDLE g_init_thread = nullptr;
HANDLE g_scan_thread = nullptr;
HourlyTickFn g_original_hourly_tick = nullptr;
std::uint8_t* g_trampoline = nullptr;
std::uint8_t* g_hook_target = nullptr;
std::array<std::uint8_t, kMaxPatchLength> g_original_bytes{};
BuildProfile g_profile{};
std::atomic<bool> g_hook_active{false};
std::atomic<bool> g_sampling_enabled{true};
std::atomic<bool> g_shutting_down{false};
std::atomic<std::uint32_t> g_sample_count{0};
std::atomic<std::uint32_t> g_read_failures{0};
std::atomic<std::uint32_t> g_cache_mismatches{0};
std::atomic<std::uint32_t> g_sequence_violations{0};
std::atomic<void*> g_scanned_game_state{nullptr};
std::atomic<std::uint32_t> g_scan_candidates{0};
ModuleInfo g_module_info{};

std::atomic<bool> g_leap_enabled{false};
std::atomic<bool> g_conversion_hook_attempted{false};
bool g_anchor_valid = false;
hoirc::GregorianDate g_anchor_date{};
std::uint32_t g_anchor_encoded = 0;
std::uint32_t g_anchor_last_encoded = 0;
std::uint8_t* g_day_of_month_target = nullptr;
std::uint8_t* g_month_index_target = nullptr;
std::array<std::uint8_t, 14> g_day_of_month_original{};
std::array<std::uint8_t, 14> g_month_index_original{};

std::uint32_t read_u32(const void* base, std::uint32_t offset) {
    std::uint32_t value = 0;
    std::memcpy(&value, static_cast<const std::uint8_t*>(base) + offset, sizeof(value));
    return value;
}

void write_u32(void* base, std::uint32_t offset, std::uint32_t value) {
    std::memcpy(static_cast<std::uint8_t*>(base) + offset, &value, sizeof(value));
}

std::int64_t floor_div(std::int64_t value, std::int64_t divisor) {
    std::int64_t quotient = value / divisor;
    const std::int64_t remainder = value % divisor;
    if (remainder != 0 && ((remainder < 0) != (divisor < 0))) --quotient;
    return quotient;
}

std::uint32_t floor_mod(std::int64_t value, std::int64_t divisor) {
    return static_cast<std::uint32_t>(value - floor_div(value, divisor) * divisor);
}

bool readable_range(const void* address, std::size_t size) {
    if (!address || size == 0) return false;

    auto cursor = reinterpret_cast<const std::uint8_t*>(address);
    auto remaining = size;
    while (remaining > 0) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(cursor, &mbi, sizeof(mbi)) == 0) return false;
        if (mbi.State != MEM_COMMIT) return false;
        if ((mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0) return false;

        const auto region_end =
            reinterpret_cast<std::uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
        const auto cursor_value = reinterpret_cast<std::uintptr_t>(cursor);
        const auto available = region_end > cursor_value ? region_end - cursor_value : 0;
        if (available == 0) return false;

        const auto step = static_cast<std::size_t>(
            available < remaining ? available : remaining);
        cursor += step;
        remaining -= step;
    }
    return true;
}

void log_line(const char* format, ...) {
    if (g_log_file == INVALID_HANDLE_VALUE) return;

    char body[1024]{};
    va_list args;
    va_start(args, format);
    std::vsnprintf(body, sizeof(body), format, args);
    va_end(args);

    SYSTEMTIME time{};
    GetLocalTime(&time);
    char line[1200]{};
    const int length = std::snprintf(
        line, sizeof(line),
        "[%04u-%02u-%02u %02u:%02u:%02u.%03u] %s\r\n",
        time.wYear, time.wMonth, time.wDay,
        time.wHour, time.wMinute, time.wSecond, time.wMilliseconds,
        body);
    if (length <= 0) return;

    const DWORD bytes = static_cast<DWORD>(
        length < static_cast<int>(sizeof(line)) ? length : sizeof(line) - 1);
    AcquireSRWLockExclusive(&g_log_lock);
    if (g_log_file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(g_log_file, line, bytes, &written, nullptr);
    }
    ReleaseSRWLockExclusive(&g_log_lock);
}

BuildProfile default_build_profile() {
    BuildProfile profile{};
    std::memcpy(profile.hourly_prologue.data(), kExpectedPrologue.data(),
                kExpectedPrologue.size());
    std::memcpy(profile.day_getter_prologue.data(),
                kDayOfMonthPrologue.data(), kDayOfMonthPrologue.size());
    std::memcpy(profile.month_getter_prologue.data(),
                kMonthIndexPrologue.data(), kMonthIndexPrologue.size());
    return profile;
}

std::string trim_ascii(const std::string& value) {
    std::size_t begin = 0;
    while (begin < value.size() &&
           (value[begin] == ' ' || value[begin] == '\t' ||
            value[begin] == '\r')) {
        ++begin;
    }
    std::size_t end = value.size();
    while (end > begin &&
           (value[end - 1] == ' ' || value[end - 1] == '\t' ||
            value[end - 1] == '\r')) {
        --end;
    }
    return value.substr(begin, end - begin);
}

bool parse_profile_u64(const std::string& text, std::uint64_t& value) {
    if (text.empty()) return false;
    char* end = nullptr;
    errno = 0;
    const unsigned long long parsed = std::strtoull(text.c_str(), &end, 0);
    if (errno != 0 || !end || *end != '\0') return false;
    value = static_cast<std::uint64_t>(parsed);
    return true;
}

bool parse_profile_u32(const std::string& text, std::uint32_t& value) {
    std::uint64_t parsed = 0;
    if (!parse_profile_u64(text, parsed) || parsed > UINT32_MAX) return false;
    value = static_cast<std::uint32_t>(parsed);
    return true;
}

bool parse_profile_hex(const std::string& text, std::uint8_t* output,
                       std::size_t length) {
    if (text.size() != length * 2) return false;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < length; ++i) {
        const int high = nibble(text[i * 2]);
        const int low = nibble(text[i * 2 + 1]);
        if (high < 0 || low < 0) return false;
        output[i] = static_cast<std::uint8_t>((high << 4) | low);
    }
    return true;
}

bool valid_build_profile(const BuildProfile& profile, std::string& error) {
    if (profile.image_size == 0 || profile.image_size > 0x10000000u) {
        error = "invalid image_size";
        return false;
    }
    if (profile.patch_length < 14 ||
        profile.patch_length > kMaxPatchLength) {
        error = "invalid patch_length";
        return false;
    }
    if (profile.hourly_tick_rva == 0 || profile.day_getter_rva == 0 ||
        profile.month_getter_rva == 0 ||
        profile.day_getter_rva == profile.month_getter_rva) {
        error = "invalid function RVA";
        return false;
    }
    if (profile.date_object_offset >= profile.encoded_date_offset ||
        profile.encoded_date_offset !=
            profile.date_object_offset + profile.object_encoded_offset ||
        profile.game_state_read_size <= profile.month_offset ||
        profile.game_state_read_size > 0x1000) {
        error = "invalid date structure offsets";
        return false;
    }
    if (profile.game_state_read_size <= profile.year_offset ||
        profile.game_state_read_size <= profile.month_length_offset ||
        profile.game_state_read_size <= profile.day_offset ||
        profile.game_state_read_size <= profile.day_year_offset ||
        profile.game_state_read_size <= profile.month_offset) {
        error = "invalid field offsets";
        return false;
    }
    return true;
}

bool load_build_profile(BuildProfile& profile, std::string& error) {
    profile = default_build_profile();

    wchar_t host[MAX_PATH * 8]{};
    const DWORD host_length =
        GetModuleFileNameW(nullptr, host, static_cast<DWORD>(std::size(host)));
    if (host_length == 0 || host_length >= std::size(host)) {
        error = "host path unavailable";
        return false;
    }
    wchar_t* slash = std::wcsrchr(host, L'\\');
    if (!slash) {
        error = "host directory unavailable";
        return false;
    }
    *slash = L'\0';
    const std::wstring profile_path =
        std::wstring(host) + L"\\.hoirc\\active_profile.ini";

    HANDLE file = CreateFileW(profile_path.c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD last_error = GetLastError();
        if (last_error == ERROR_FILE_NOT_FOUND ||
            last_error == ERROR_PATH_NOT_FOUND) {
            return true;
        }
        error = "profile open failed";
        return false;
    }

    std::string text(kMaxProfileBytes, '\0');
    DWORD bytes_read = 0;
    const BOOL read_ok =
        ReadFile(file, text.data(), static_cast<DWORD>(text.size()),
                 &bytes_read, nullptr);
    CloseHandle(file);
    if (!read_ok || bytes_read == 0 || bytes_read >= text.size()) {
        error = "profile read failed";
        return false;
    }
    text.resize(bytes_read);

    std::vector<std::pair<std::string, std::string>> values;
    std::size_t cursor = 0;
    while (cursor < text.size()) {
        std::size_t end = text.find('\n', cursor);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(cursor, end - cursor);
        cursor = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        line = trim_ascii(line);
        if (line.empty() || line[0] == '#' || line[0] == '[') continue;
        const std::size_t equals = line.find('=');
        if (equals == std::string::npos) continue;
        values.emplace_back(
            trim_ascii(line.substr(0, equals)),
            trim_ascii(line.substr(equals + 1)));
    }

    auto get = [&](const char* key) -> std::string {
        for (const auto& entry : values) {
            if (entry.first == key) return entry.second;
        }
        return {};
    };
    auto parse_u32_key = [&](const char* key, std::uint32_t& target) {
        return parse_profile_u32(get(key), target);
    };

    std::uint64_t parsed = 0;
    if (!parse_profile_u64(get("image_size"), parsed) ||
        parsed > UINT32_MAX) {
        error = "missing or invalid image_size";
        return false;
    }
    profile.image_size = static_cast<DWORD>(parsed);
    if (!parse_profile_u64(get("pe_checksum"), parsed) ||
        parsed > UINT32_MAX) {
        error = "missing or invalid pe_checksum";
        return false;
    }
    profile.pe_checksum = static_cast<DWORD>(parsed);
    if (!parse_profile_u64(get("file_size"), parsed)) {
        error = "missing or invalid file_size";
        return false;
    }
    profile.file_size = static_cast<LONG64>(parsed);
    if (!parse_profile_u64(get("patch_length"), parsed) ||
        parsed > kMaxPatchLength) {
        error = "missing or invalid patch_length";
        return false;
    }
    profile.patch_length = static_cast<std::size_t>(parsed);

    if (!parse_u32_key("hourly_tick_rva", profile.hourly_tick_rva) ||
        !parse_u32_key("day_getter_rva", profile.day_getter_rva) ||
        !parse_u32_key("month_getter_rva", profile.month_getter_rva) ||
        !parse_u32_key("date_object_offset", profile.date_object_offset) ||
        !parse_u32_key("encoded_date_offset", profile.encoded_date_offset) ||
        !parse_u32_key("year_offset", profile.year_offset) ||
        !parse_u32_key("month_length_offset",
                       profile.month_length_offset) ||
        !parse_u32_key("day_offset", profile.day_offset) ||
        !parse_u32_key("day_year_offset", profile.day_year_offset) ||
        !parse_u32_key("month_offset", profile.month_offset) ||
        !parse_u32_key("object_encoded_offset",
                       profile.object_encoded_offset) ||
        !parse_u32_key("game_state_read_size",
                       profile.game_state_read_size)) {
        error = "missing or invalid numeric profile field";
        return false;
    }
    if (!parse_profile_hex(get("hourly_prologue"),
                           profile.hourly_prologue.data(),
                           profile.patch_length) ||
        !parse_profile_hex(get("day_getter_prologue"),
                           profile.day_getter_prologue.data(),
                           kGetterPrologueLength) ||
        !parse_profile_hex(get("month_getter_prologue"),
                           profile.month_getter_prologue.data(),
                           kGetterPrologueLength)) {
        error = "missing or invalid machine-code signature";
        return false;
    }

    const std::string status = get("status");
    if (status == "verified") {
        profile.status = ProfileStatus::verified;
    } else if (status == "candidate") {
        profile.status = ProfileStatus::candidate;
    } else {
        error = "missing or invalid profile status";
        return false;
    }
    profile.version = get("version");
    profile.sha256 = get("sha256");
    if (!valid_build_profile(profile, error)) return false;
    return true;
}

bool host_path(char* path, DWORD capacity) {
    return GetModuleFileNameA(nullptr, path, capacity) != 0;
}

bool is_hoi4_host() {
    char path[MAX_PATH]{};
    if (!host_path(path, static_cast<DWORD>(std::size(path)))) return false;
    const char* name = std::strrchr(path, '\\');
    name = name ? name + 1 : path;
    return _stricmp(name, "hoi4.exe") == 0;
}

void* rva_to_ptr(const ModuleInfo& image, std::uint32_t rva, std::size_t size = 1) {
    for (std::size_t i = 0; i < image.section_count; ++i) {
        const Section& section = image.sections[i];
        if (rva >= section.rva) {
            const std::uint64_t offset = static_cast<std::uint64_t>(rva) - section.rva;
            if (offset + size <= section.virtual_size) return image.base + rva;
        }
    }
    return nullptr;
}

const Section* find_section(const ModuleInfo& image, const char* name) {
    for (std::size_t i = 0; i < image.section_count; ++i) {
        if (std::strcmp(image.sections[i].name, name) == 0) {
            return &image.sections[i];
        }
    }
    return nullptr;
}

bool parse_module(HMODULE module, ModuleInfo& image) {
    auto* base = reinterpret_cast<std::uint8_t*>(module);
    if (!readable_range(base, sizeof(IMAGE_DOS_HEADER))) return false;
    if (base[0] != 'M' || base[1] != 'Z') return false;

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_lfanew <= 0 ||
        !readable_range(base + dos->e_lfanew, sizeof(IMAGE_NT_HEADERS64))) {
        return false;
    }

    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
        return false;
    }

    image.module = module;
    image.base = base;
    image.nt = nt;

    const auto* section = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0;
         i < nt->FileHeader.NumberOfSections && i < std::size(image.sections);
         ++i, ++section) {
        Section& out = image.sections[image.section_count++];
        std::memcpy(out.name, section->Name, 8);
        out.rva = section->VirtualAddress;
        out.virtual_size = section->Misc.VirtualSize;
        out.raw = section->PointerToRawData;
        out.raw_size = section->SizeOfRawData;
    }
    return true;
}

bool validate_fingerprint(const ModuleInfo& image) {
    if (image.nt->OptionalHeader.SizeOfImage != g_profile.image_size ||
        image.nt->OptionalHeader.CheckSum != g_profile.pe_checksum) {
        return false;
    }

    char path[MAX_PATH]{};
    if (!host_path(path, static_cast<DWORD>(std::size(path)))) return false;
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER size{};
    const BOOL size_ok = GetFileSizeEx(file, &size);
    CloseHandle(file);
    return size_ok && size.QuadPart == g_profile.file_size;
}

bool find_bytes(const std::uint8_t* data, std::size_t size,
                const char* needle, std::size_t needle_size,
                std::size_t& found) {
    if (!data || needle_size == 0 || size < needle_size) return false;
    for (std::size_t i = 0; i <= size - needle_size; ++i) {
        if (std::memcmp(data + i, needle, needle_size) == 0) {
            found = i;
            return true;
        }
    }
    return false;
}

bool resolve_hook(const ModuleInfo& image, HookInfo& info) {
    const Section* rdata = find_section(image, ".rdata");
    const Section* text = find_section(image, ".text");
    const Section* pdata = find_section(image, ".pdata");
    if (!rdata || !text || !pdata) {
        log_line("resolve_failed stage=sections count=%zu rdata=%p text=%p pdata=%p",
                 image.section_count, rdata, text, pdata);
        for (std::size_t i = 0; i < image.section_count; ++i) {
            log_line("section[%zu] name='%s' rva=0x%08lX size=0x%08lX",
                     i, image.sections[i].name, image.sections[i].rva,
                     image.sections[i].virtual_size);
        }
        return false;
    }

    const char needle[] = "Hourly tick on ";
    std::size_t string_offset = 0;
    if (!find_bytes(image.base + rdata->rva, rdata->virtual_size,
                    needle, sizeof(needle) - 1, string_offset)) {
        log_line("resolve_failed stage=string rdata_rva=0x%08lX rdata_size=0x%08lX",
                 rdata->rva, rdata->virtual_size);
        return false;
    }
    info.string_rva = rdata->rva + static_cast<std::uint32_t>(string_offset);
    log_line("resolve_stage=string rva=0x%08lX", info.string_rva);

    const std::uint8_t* code = image.base + text->rva;
    for (std::size_t i = 0; i + 7 <= text->virtual_size; ++i) {
        // REX.W + lea r64,[rip+disp32]. The destination register varies, so
        // inspect the ModRM r/m field rather than assuming a specific register.
        if ((code[i] & 0xF8) == 0x48 && code[i + 1] == 0x8D &&
            (code[i + 2] & 0xC7) == 0x05) {
            std::int32_t displacement = 0;
            std::memcpy(&displacement, code + i + 3, sizeof(displacement));
            const auto instruction_rva = text->rva + static_cast<std::uint32_t>(i);
            const auto target_rva = static_cast<std::int64_t>(instruction_rva) +
                                    7 + displacement;
            if (target_rva == info.string_rva) {
                info.instruction_rva = instruction_rva;
                break;
            }
        }
    }
    if (info.instruction_rva == 0) {
        log_line("resolve_failed stage=lea string_rva=0x%08lX", info.string_rva);
        return false;
    }
    log_line("resolve_stage=lea rva=0x%08lX", info.instruction_rva);

    const auto* entries = reinterpret_cast<const IMAGE_RUNTIME_FUNCTION_ENTRY*>(
        image.base + pdata->rva);
    const std::size_t entry_count =
        pdata->virtual_size / sizeof(IMAGE_RUNTIME_FUNCTION_ENTRY);
    for (std::size_t i = 0; i < entry_count; ++i) {
        const auto& entry = entries[i];
        if (entry.BeginAddress <= info.instruction_rva &&
            info.instruction_rva < entry.EndAddress) {
            info.hourly_tick_rva = entry.BeginAddress;
            break;
        }
    }
    if (info.hourly_tick_rva != g_profile.hourly_tick_rva) {
        log_line("resolve_failed stage=pdata function_rva=0x%08lX expected=0x%08lX",
                 info.hourly_tick_rva, g_profile.hourly_tick_rva);
        return false;
    }

    const auto* prologue = reinterpret_cast<const std::uint8_t*>(
        rva_to_ptr(image, info.hourly_tick_rva, g_profile.patch_length));
    if (!prologue) {
        log_line("resolve_failed stage=prologue_address rva=0x%08lX",
                 info.hourly_tick_rva);
        return false;
    }
    if (std::memcmp(prologue, g_profile.hourly_prologue.data(),
                    g_profile.patch_length) != 0) {
        std::string actual;
        std::string expected;
        actual.reserve(g_profile.patch_length * 2);
        expected.reserve(g_profile.patch_length * 2);
        for (std::size_t i = 0; i < g_profile.patch_length; ++i) {
            char digits[3]{};
            std::snprintf(digits, sizeof(digits), "%02X", prologue[i]);
            actual += digits;
            std::snprintf(digits, sizeof(digits), "%02X",
                          g_profile.hourly_prologue[i]);
            expected += digits;
        }
        log_line("resolve_failed stage=prologue actual=%s expected=%s",
                 actual.c_str(), expected.c_str());
        return false;
    }
    return true;
}

void decode_fixed_calendar(Snapshot& snapshot) {
    constexpr std::uint64_t kHoursPerDay = 24;
    constexpr std::uint64_t kHoursPerYear = 365 * kHoursPerDay;
    const std::uint64_t raw_hours = snapshot.encoded;
    const std::uint64_t biased_hours =
        raw_hours >= kDivisionBias5000Years
            ? raw_hours - kDivisionBias5000Years
            : 0;
    snapshot.fixed_year =
        static_cast<std::int64_t>(biased_hours / kHoursPerYear);
    const std::uint64_t hours_into_year = biased_hours % kHoursPerYear;
    snapshot.fixed_day_year =
        static_cast<std::uint32_t>(hours_into_year / kHoursPerDay);
    snapshot.hour = static_cast<std::uint32_t>(hours_into_year % kHoursPerDay);
    snapshot.hour_index = static_cast<std::int64_t>(raw_hours);

    static constexpr std::array<std::uint32_t, 12> month_lengths = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    std::uint32_t remaining = snapshot.fixed_day_year;
    std::uint32_t month = 0;
    while (month < month_lengths.size() && remaining >= month_lengths[month]) {
        remaining -= month_lengths[month];
        ++month;
    }
    snapshot.fixed_month0 = month < month_lengths.size() ? month : 0;
    snapshot.fixed_day0 = remaining;
}

bool fixed_snapshot_to_gregorian(const Snapshot& snapshot,
                                 hoirc::GregorianDate& date) {
    if (snapshot.fixed_year < 1 || snapshot.fixed_year > INT32_MAX ||
        snapshot.fixed_month0 >= 12 || snapshot.fixed_day0 >= 31 ||
        snapshot.hour >= 24) {
        return false;
    }
    date = {
        static_cast<std::int32_t>(snapshot.fixed_year),
        static_cast<std::int32_t>(snapshot.fixed_month0 + 1),
        static_cast<std::int32_t>(snapshot.fixed_day0 + 1),
        static_cast<std::int32_t>(snapshot.hour)
    };
    return hoirc::is_valid_date(date);
}

bool read_leap_anchor(hoirc::GregorianDate& date,
                      std::uint32_t& encoded) {
    AcquireSRWLockShared(&g_anchor_lock);
    const bool valid = g_anchor_valid;
    if (valid) {
        date = g_anchor_date;
        encoded = g_anchor_encoded;
    }
    ReleaseSRWLockShared(&g_anchor_lock);
    return valid;
}

bool ensure_leap_anchor(const Snapshot& engine_snapshot) {
    hoirc::GregorianDate fixed_date{};
    if (!fixed_snapshot_to_gregorian(engine_snapshot, fixed_date)) {
        return false;
    }

    AcquireSRWLockExclusive(&g_anchor_lock);
    const bool should_anchor =
        !g_anchor_valid ||
        engine_snapshot.encoded != g_anchor_last_encoded + 1;
    if (should_anchor) {
        g_anchor_date = fixed_date;
        g_anchor_encoded = engine_snapshot.encoded;
        g_anchor_valid = true;
    }
    g_anchor_last_encoded = engine_snapshot.encoded;
    ReleaseSRWLockExclusive(&g_anchor_lock);

    if (should_anchor) {
        log_line(
            "leap_anchor_set encoded=0x%08X date=%d-%02d-%02d hour=%u",
            engine_snapshot.encoded,
            fixed_date.year, fixed_date.month, fixed_date.day,
            static_cast<unsigned>(fixed_date.hour));
    }
    return true;
}

bool decode_current_leap_date(std::uint32_t encoded,
                              hoirc::GregorianDate& date) {
    hoirc::GregorianDate anchor{};
    std::uint32_t anchor_encoded = 0;
    if (read_leap_anchor(anchor, anchor_encoded)) {
        return hoirc::decode_engine_leap_date_from_anchor(
            encoded, anchor, anchor_encoded, date);
    }
    return hoirc::decode_engine_fixed_as_gregorian(encoded, date);
}

void read_snapshot_fields(const std::uint8_t* base, Snapshot& snapshot) {
    snapshot.encoded = read_u32(base, g_profile.encoded_date_offset);
    snapshot.object_encoded =
        read_u32(base, g_profile.date_object_offset +
                           g_profile.object_encoded_offset);
    snapshot.cache_year = read_u32(base, g_profile.year_offset);
    snapshot.cache_month0 = read_u32(base, g_profile.month_offset);
    snapshot.cache_day0 = read_u32(base, g_profile.day_offset);
    snapshot.cache_day_year = read_u32(base, g_profile.day_year_offset);
    snapshot.cache_month_length =
        read_u32(base, g_profile.month_length_offset);

    decode_fixed_calendar(snapshot);
    const std::uint32_t expected_month_length =
        snapshot.fixed_month0 == 1 ? 28u :
        (snapshot.fixed_month0 == 3 || snapshot.fixed_month0 == 5 ||
         snapshot.fixed_month0 == 8 || snapshot.fixed_month0 == 10) ? 30u : 31u;
    snapshot.cache_matches_fixed_calendar =
        snapshot.cache_year == static_cast<std::uint32_t>(snapshot.fixed_year) &&
        snapshot.cache_month0 == snapshot.fixed_month0 &&
        snapshot.cache_day0 == snapshot.fixed_day0 &&
        snapshot.cache_day_year == snapshot.fixed_day_year &&
        snapshot.cache_month_length == expected_month_length;

    if (decode_current_leap_date(snapshot.encoded, snapshot.leap_date)) {
        const hoirc::GregorianDate january_first{
            snapshot.leap_date.year, 1, 1, 0};
        const auto leap_day_of_year =
            hoirc::day_index_from_date(snapshot.leap_date) -
            hoirc::day_index_from_date(january_first);
        snapshot.cache_matches_leap_calendar =
            snapshot.cache_year ==
                static_cast<std::uint32_t>(snapshot.leap_date.year) &&
            snapshot.cache_month0 ==
                static_cast<std::uint32_t>(snapshot.leap_date.month - 1) &&
            snapshot.cache_day0 ==
                static_cast<std::uint32_t>(snapshot.leap_date.day - 1) &&
            snapshot.cache_day_year ==
                static_cast<std::uint32_t>(leap_day_of_year) &&
            snapshot.cache_month_length ==
                static_cast<std::uint32_t>(
                    hoirc::days_in_month(
                        snapshot.leap_date.year, snapshot.leap_date.month));
    }
}

bool read_snapshot(void* game_state, Snapshot& snapshot) {
    snapshot = {};
    if (!readable_range(game_state, g_profile.game_state_read_size)) return false;
    read_snapshot_fields(static_cast<const std::uint8_t*>(game_state), snapshot);
    return true;
}

bool cache_shape_valid(const Snapshot& snapshot) {
    return snapshot.cache_month0 < 12 &&
           snapshot.cache_day0 < snapshot.cache_month_length &&
           snapshot.cache_month_length >= 28 &&
           snapshot.cache_month_length <= 31;
}

bool candidate_game_state(const ModuleInfo& image, const std::uint8_t* state,
                          Snapshot& snapshot) {
    std::uintptr_t vtable = 0;
    std::memcpy(&vtable, state + g_profile.date_object_offset, sizeof(vtable));
    const auto image_begin = reinterpret_cast<std::uintptr_t>(image.base);
    if (vtable < image_begin || vtable >= image_begin + g_profile.image_size) {
        return false;
    }
    snapshot = {};
    read_snapshot_fields(state, snapshot);
    const bool date_cache_matches =
        g_leap_enabled.load(std::memory_order_acquire)
            ? (snapshot.cache_matches_fixed_calendar ||
               snapshot.cache_matches_leap_calendar)
            : snapshot.cache_matches_fixed_calendar;
    return date_cache_matches && cache_shape_valid(snapshot);
}

std::uint8_t* scan_for_game_state(const ModuleInfo& image) {
    SYSTEM_INFO system{};
    GetNativeSystemInfo(&system);
    const std::uint32_t state_size = g_profile.game_state_read_size;

    auto* chunk = static_cast<std::uint8_t*>(VirtualAlloc(
        nullptr, kScanChunkSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    if (!chunk) return nullptr;

    auto cursor = static_cast<std::uint8_t*>(system.lpMinimumApplicationAddress);
    const auto maximum = reinterpret_cast<std::uintptr_t>(
        system.lpMaximumApplicationAddress);
    while (reinterpret_cast<std::uintptr_t>(cursor) < maximum) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (VirtualQuery(cursor, &mbi, sizeof(mbi)) == 0) break;

        const auto region_begin =
            reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
        const auto region_end = region_begin + mbi.RegionSize;
        const DWORD access = mbi.Protect & 0xFF;
        const bool writable = access == PAGE_READWRITE ||
                              access == PAGE_WRITECOPY ||
                              access == PAGE_EXECUTE_READWRITE ||
                              access == PAGE_EXECUTE_WRITECOPY;

        if (mbi.State == MEM_COMMIT && mbi.Type == MEM_PRIVATE && writable &&
            (mbi.Protect & PAGE_GUARD) == 0 &&
            mbi.RegionSize >= state_size) {
            for (std::uintptr_t chunk_begin = region_begin;
                 chunk_begin < region_end;
                 chunk_begin += kScanChunkSize) {
                const SIZE_T requested = static_cast<SIZE_T>(
                    region_end - chunk_begin < kScanChunkSize
                        ? region_end - chunk_begin
                        : kScanChunkSize);
                SIZE_T bytes_read = 0;
                if (!ReadProcessMemory(GetCurrentProcess(),
                                       reinterpret_cast<const void*>(chunk_begin),
                                       chunk, requested, &bytes_read)) {
                    continue;
                }

                for (SIZE_T offset = 0; offset + 4 <= bytes_read;
                     offset += alignof(std::uint32_t)) {
                    std::uint32_t year = 0;
                    std::memcpy(&year, chunk + offset, sizeof(year));
                    if (year < 1 || year > 3000) continue;
                    if (offset < g_profile.year_offset -
                                     g_profile.encoded_date_offset) {
                        continue;
                    }

                    std::uint32_t nearby_encoded = 0;
                    std::memcpy(&nearby_encoded,
                                chunk + offset -
                                    (g_profile.year_offset -
                                     g_profile.encoded_date_offset),
                                sizeof(nearby_encoded));
                    if (nearby_encoded < kDivisionBias5000Years ||
                        nearby_encoded >
                            kDivisionBias5000Years + 3000u * 365u * 24u) {
                        continue;
                    }

                    if (offset < g_profile.year_offset -
                                     g_profile.date_object_offset) {
                        continue;
                    }
                    std::uintptr_t nearby_vtable = 0;
                    std::memcpy(&nearby_vtable,
                                chunk + offset -
                                    (g_profile.year_offset -
                                     g_profile.date_object_offset),
                                sizeof(nearby_vtable));
                    const auto nearby_image_begin =
                        reinterpret_cast<std::uintptr_t>(image.base);
                    if (nearby_vtable < nearby_image_begin ||
                        nearby_vtable >=
                            nearby_image_begin + g_profile.image_size) {
                        continue;
                    }

                    if (offset < g_profile.year_offset ||
                        offset - g_profile.year_offset + state_size >
                            bytes_read) {
                        continue;
                    }

                    const std::uintptr_t year_address =
                        chunk_begin + offset;
                    if (year_address <
                        region_begin + g_profile.year_offset) {
                        continue;
                    }
                    const auto candidate_address = reinterpret_cast<std::uint8_t*>(
                        year_address - g_profile.year_offset);
                    if (reinterpret_cast<std::uintptr_t>(candidate_address) +
                            state_size > region_end) {
                        continue;
                    }

                    std::array<std::uint8_t, kMaxGameStateReadSize>
                        state_buffer{};
                    std::memcpy(state_buffer.data(),
                                chunk + offset - g_profile.year_offset,
                                state_size);
                    Snapshot snapshot{};
                    if (candidate_game_state(image, state_buffer.data(),
                                             snapshot)) {
                        std::array<std::uint8_t, kMaxGameStateReadSize>
                            verified_buffer{};
                        SIZE_T verified_read = 0;
                        if (ReadProcessMemory(
                                GetCurrentProcess(), candidate_address,
                                verified_buffer.data(), state_size,
                                &verified_read) &&
                            verified_read == state_size) {
                            Snapshot verified{};
                            read_snapshot_fields(verified_buffer.data(),
                                                 verified);
                            if ((verified.cache_matches_fixed_calendar ||
                                 verified.cache_matches_leap_calendar) &&
                                cache_shape_valid(verified)) {
                                VirtualFree(chunk, 0, MEM_RELEASE);
                                return candidate_address;
                            }
                        }
                    } else {
                        const bool plausible_cache =
                            snapshot.cache_year <= 3000 &&
                            snapshot.cache_month0 < 12 &&
                            snapshot.cache_day0 < 31 &&
                            snapshot.cache_day_year < 366 &&
                            snapshot.cache_month_length >= 28 &&
                            snapshot.cache_month_length <= 31;
                        if (plausible_cache) {
                            const std::uint32_t candidate_number =
                                g_scan_candidates.fetch_add(
                                    1, std::memory_order_relaxed) + 1;
                            if (candidate_number <= 30) {
                                log_line(
                                    "scan_candidate_mismatch n=%u ptr=%p raw=0x%08X "
                                    "fixed=%lld-%u-%u cache_year_delta=%u "
                                    "cache_month0=%u cache_day0=%u doy0=%u month_len=%u",
                                    candidate_number, candidate_address,
                                    snapshot.encoded,
                                    static_cast<long long>(snapshot.fixed_year),
                                    snapshot.fixed_month0, snapshot.fixed_day0,
                                    snapshot.cache_year, snapshot.cache_month0,
                                    snapshot.cache_day0, snapshot.cache_day_year,
                                    snapshot.cache_month_length);
                            }
                        }
                    }
                }
            }
        }

        if (region_end <= reinterpret_cast<std::uintptr_t>(cursor)) break;
        cursor = reinterpret_cast<std::uint8_t*>(region_end);
    }
    VirtualFree(chunk, 0, MEM_RELEASE);
    return nullptr;
}

void log_snapshot(void* game_state, const Snapshot& snapshot) {
    log_line(
        "sample=%u ptr=%p raw=0x%08X object_raw=0x%08X raw_hours=%lld hour=%u "
        "fixed=%lld-%02u-%02u cache=%u-%02u-%02u doy0=%u month_len=%u "
        "cache_match=%u leap_cache_match=%u valid=%u",
        g_sample_count.load(std::memory_order_relaxed),
        game_state,
        snapshot.encoded,
        snapshot.object_encoded,
        static_cast<long long>(snapshot.hour_index),
        snapshot.hour,
        static_cast<long long>(snapshot.fixed_year),
        snapshot.fixed_month0 + 1,
        snapshot.fixed_day0 + 1,
        snapshot.cache_year,
        snapshot.cache_month0 + 1,
        snapshot.cache_day0 + 1,
        snapshot.cache_day_year,
        snapshot.cache_month_length,
        snapshot.cache_matches_fixed_calendar ? 1u : 0u,
        snapshot.cache_matches_leap_calendar ? 1u : 0u,
        cache_shape_valid(snapshot) ? 1u : 0u);
}

std::int32_t __fastcall LeapMonthIndex(void* date_object) {
    hoirc::GregorianDate date{};
    if (decode_current_leap_date(
            read_u32(date_object, g_profile.object_encoded_offset), date)) {
        return date.month - 1;
    }

    Snapshot fixed{};
    fixed.encoded =
        read_u32(date_object, g_profile.object_encoded_offset);
    decode_fixed_calendar(fixed);
    return fixed.fixed_month0;
}

std::int32_t __fastcall LeapDayOfMonth(void* date_object) {
    hoirc::GregorianDate date{};
    if (decode_current_leap_date(
            read_u32(date_object, g_profile.object_encoded_offset), date)) {
        return date.day - 1;
    }

    Snapshot fixed{};
    fixed.encoded =
        read_u32(date_object, g_profile.object_encoded_offset);
    decode_fixed_calendar(fixed);
    return fixed.fixed_day0;
}

bool apply_leap_cache(void* game_state) {
    if (!readable_range(game_state, g_profile.game_state_read_size)) {
        return false;
    }
    const std::uint32_t encoded =
        read_u32(game_state, g_profile.encoded_date_offset);
    Snapshot engine_snapshot{};
    engine_snapshot.encoded = encoded;
    decode_fixed_calendar(engine_snapshot);
    if (!ensure_leap_anchor(engine_snapshot)) return false;

    hoirc::GregorianDate anchor{};
    std::uint32_t anchor_encoded = 0;
    if (!read_leap_anchor(anchor, anchor_encoded)) return false;

    hoirc::GregorianDate date{};
    if (!hoirc::decode_engine_leap_date_from_anchor(
            encoded, anchor, anchor_encoded, date)) {
        return false;
    }

    const hoirc::GregorianDate january_first{date.year, 1, 1, 0};
    const auto day_of_year =
        hoirc::day_index_from_date(date) -
        hoirc::day_index_from_date(january_first);
    write_u32(game_state, g_profile.year_offset,
              static_cast<std::uint32_t>(date.year));
    write_u32(
        game_state, g_profile.month_length_offset,
        static_cast<std::uint32_t>(hoirc::days_in_month(date.year, date.month)));
    write_u32(
        game_state, g_profile.day_offset,
        static_cast<std::uint32_t>(date.day - 1));
    write_u32(
        game_state, g_profile.day_year_offset,
        static_cast<std::uint32_t>(day_of_year));
    write_u32(
        game_state, g_profile.month_offset,
        static_cast<std::uint32_t>(date.month - 1));
    return true;
}

bool install_jump_hook(std::uint8_t* target, void* detour,
                       std::array<std::uint8_t, 14>& original) {
    if (!target || !detour) return false;
    std::memcpy(original.data(), target, original.size());

    std::array<std::uint8_t, 14> patch{};
    patch.fill(0x90);
    patch[0] = 0xFF;
    patch[1] = 0x25;
    *reinterpret_cast<std::int32_t*>(patch.data() + 2) = 0;
    *reinterpret_cast<std::uintptr_t*>(patch.data() + 6) =
        reinterpret_cast<std::uintptr_t>(detour);

    DWORD old_protect = 0;
    if (!VirtualProtect(target, patch.size(),
                        PAGE_EXECUTE_READWRITE, &old_protect)) {
        return false;
    }
    std::memcpy(target, patch.data(), patch.size());
    DWORD ignored = 0;
    VirtualProtect(target, patch.size(), old_protect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), target, patch.size());
    return true;
}

bool install_calendar_conversion_hooks(const ModuleInfo& image) {
    g_day_of_month_target = image.base + g_profile.day_getter_rva;
    g_month_index_target = image.base + g_profile.month_getter_rva;
    if (std::memcmp(g_day_of_month_target,
                    g_profile.day_getter_prologue.data(),
                    kGetterPrologueLength) != 0 ||
        std::memcmp(g_month_index_target,
                    g_profile.month_getter_prologue.data(),
                    kGetterPrologueLength) != 0) {
        g_day_of_month_target = nullptr;
        g_month_index_target = nullptr;
        return false;
    }
    if (!install_jump_hook(
            g_day_of_month_target,
            reinterpret_cast<void*>(&LeapDayOfMonth),
            g_day_of_month_original)) {
        return false;
    }
    if (!install_jump_hook(
            g_month_index_target,
            reinterpret_cast<void*>(&LeapMonthIndex),
            g_month_index_original)) {
        DWORD old_protect = 0;
        if (VirtualProtect(g_day_of_month_target,
                           g_day_of_month_original.size(),
                           PAGE_EXECUTE_READWRITE, &old_protect)) {
            std::memcpy(g_day_of_month_target,
                        g_day_of_month_original.data(),
                        g_day_of_month_original.size());
            DWORD ignored = 0;
            VirtualProtect(g_day_of_month_target,
                           g_day_of_month_original.size(),
                           old_protect, &ignored);
        }
        g_day_of_month_target = nullptr;
        return false;
    }
    return true;
}

void __fastcall DetourHourlyTick(void* game_state) {
    if (!g_original_hourly_tick) {
        return;
    }
    if (g_shutting_down.load(std::memory_order_acquire)) {
        g_original_hourly_tick(game_state);
        return;
    }
    if (!g_hook_active.load(std::memory_order_acquire)) {
        g_original_hourly_tick(game_state);
        return;
    }

    const bool sampling =
        g_sampling_enabled.load(std::memory_order_acquire);
    Snapshot before{};
    const bool before_ok = sampling && read_snapshot(game_state, before);

    g_original_hourly_tick(game_state);

    if (g_leap_enabled.load(std::memory_order_acquire)) {
        bool expected = false;
        if (g_conversion_hook_attempted.compare_exchange_strong(
                expected, true, std::memory_order_acq_rel)) {
            if (install_calendar_conversion_hooks(g_module_info)) {
                log_line(
                    "experimental_leap_installed_after_first_tick "
                    "day_rva=0x%08lX month_rva=0x%08lX",
                    g_profile.day_getter_rva,
                    g_profile.month_getter_rva);
            } else {
                g_leap_enabled.store(false, std::memory_order_release);
                log_line(
                    "experimental_leap_failed_after_first_tick: "
                    "conversion hook installation failed");
            }
        }
    }
    if (g_leap_enabled.load(std::memory_order_acquire)) {
        apply_leap_cache(game_state);
    }
    if (!sampling) return;

    const std::uint32_t sample =
        g_sample_count.fetch_add(1, std::memory_order_relaxed) + 1;
    Snapshot after{};
    const bool after_ok = read_snapshot(game_state, after);

    const bool date_changed = before_ok && after_ok &&
        (before.fixed_year != after.fixed_year ||
         before.fixed_month0 != after.fixed_month0 ||
         before.fixed_day0 != after.fixed_day0);
    const bool cache_mismatch = before_ok && after_ok &&
        (g_leap_enabled.load(std::memory_order_acquire)
            ? (!before.cache_matches_leap_calendar ||
               !after.cache_matches_leap_calendar)
            : (!before.cache_matches_fixed_calendar ||
               !after.cache_matches_fixed_calendar));
    const bool sequence_violation = before_ok && after_ok &&
        after.hour_index != before.hour_index + 1;

    if (!after_ok) g_read_failures.fetch_add(1, std::memory_order_relaxed);
    if (cache_mismatch) {
        g_cache_mismatches.fetch_add(1, std::memory_order_relaxed);
    }
    if (sequence_violation) {
        g_sequence_violations.fetch_add(1, std::memory_order_relaxed);
        log_line(
            "sequence_violation sample=%u before_day=%lld before_hour=%u "
            "after_day=%lld after_hour=%u expected_day=%lld expected_hour=%u",
            sample,
            static_cast<long long>(before.hour_index), before.hour,
            static_cast<long long>(after.hour_index), after.hour,
            static_cast<long long>(before.hour_index + 1),
            floor_mod(before.hour_index + 1, 24));
    }

    if (sample <= 64 || date_changed || cache_mismatch || sequence_violation ||
        !after_ok ||
        sample % 720 == 0) {
        if (!after_ok) {
            log_line("sample=%u ptr=%p read_failed before_ok=%u",
                     sample, game_state, before_ok ? 1u : 0u);
        } else {
            log_snapshot(game_state, after);
            if (before_ok && before.object_encoded == before.encoded &&
                after.object_encoded == after.encoded && sample == 1) {
                log_line(
                    "note=encoded and date_object+0x%X both resolve to "
                    "ptr+0x%X; equality is structural, not independent "
                    "verification",
                    g_profile.object_encoded_offset,
                    g_profile.encoded_date_offset);
            }
        }
        if (sample % 720 == 0) {
            log_line(
                "summary sample=%u read_failures=%u cache_mismatches=%u "
                "sequence_violations=%u",
                sample,
                g_read_failures.load(std::memory_order_relaxed),
                g_cache_mismatches.load(std::memory_order_relaxed),
                g_sequence_violations.load(std::memory_order_relaxed));
        }
    }

    if (sample >= kMaxSamples) {
        g_sampling_enabled.store(false, std::memory_order_release);
        log_line("sampling_limit_reached samples=%u hook_remains_active=1", sample);
    }
}

bool install_inline_hook(const ModuleInfo& image, const HookInfo& info) {
    std::uint8_t* target = image.base + info.hourly_tick_rva;
    const std::size_t patch_length = g_profile.patch_length;
    if (std::memcmp(target, g_profile.hourly_prologue.data(),
                    patch_length) != 0) {
        return false;
    }

    g_trampoline = static_cast<std::uint8_t*>(VirtualAlloc(
        nullptr, 64, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    if (!g_trampoline) return false;

    std::memcpy(g_original_bytes.data(), target, patch_length);
    std::memcpy(g_trampoline, target, patch_length);

    std::uint8_t* return_jump = g_trampoline + patch_length;
    return_jump[0] = 0xFF;
    return_jump[1] = 0x25;
    *reinterpret_cast<std::int32_t*>(return_jump + 2) = 0;
    *reinterpret_cast<std::uintptr_t*>(return_jump + 6) =
        reinterpret_cast<std::uintptr_t>(target + patch_length);

    std::array<std::uint8_t, kMaxPatchLength> patch{};
    patch.fill(0x90);
    patch[0] = 0xFF;
    patch[1] = 0x25;
    *reinterpret_cast<std::int32_t*>(patch.data() + 2) = 0;
    *reinterpret_cast<std::uintptr_t*>(patch.data() + 6) =
        reinterpret_cast<std::uintptr_t>(&DetourHourlyTick);

    g_original_hourly_tick = reinterpret_cast<HourlyTickFn>(g_trampoline);
    g_hook_target = target;

    DWORD old_protect = 0;
    if (!VirtualProtect(target, patch_length,
                        PAGE_EXECUTE_READWRITE, &old_protect)) {
        VirtualFree(g_trampoline, 0, MEM_RELEASE);
        g_trampoline = nullptr;
        g_original_hourly_tick = nullptr;
        return false;
    }

    g_hook_active.store(true, std::memory_order_release);
    std::memcpy(target, patch.data(), patch_length);

    DWORD ignored = 0;
    VirtualProtect(target, patch_length, old_protect, &ignored);
    FlushInstructionCache(GetCurrentProcess(), target, patch_length);
    FlushInstructionCache(GetCurrentProcess(), g_trampoline, 64);
    return true;
}

void remove_inline_hook() {
    g_hook_active.store(false, std::memory_order_release);
    g_shutting_down.store(true, std::memory_order_release);
    if (!g_hook_target) return;

    const std::size_t patch_length = g_profile.patch_length;
    DWORD old_protect = 0;
    if (VirtualProtect(g_hook_target, patch_length,
                       PAGE_EXECUTE_READWRITE, &old_protect)) {
        std::memcpy(g_hook_target, g_original_bytes.data(), patch_length);
        DWORD ignored = 0;
        VirtualProtect(g_hook_target, patch_length, old_protect, &ignored);
        FlushInstructionCache(GetCurrentProcess(), g_hook_target,
                              patch_length);
    }
}

bool open_log() {
    char path[MAX_PATH]{};
    if (!host_path(path, static_cast<DWORD>(std::size(path)))) return false;
    char* slash = std::strrchr(path, '\\');
    if (!slash) return false;
    *slash = '\0';

    char log_path[MAX_PATH]{};
    std::snprintf(log_path, sizeof(log_path),
                  "%s\\hoi4_real_calendar_probe.log", path);
    g_log_file = CreateFileA(log_path, GENERIC_WRITE, FILE_SHARE_READ,
                             nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    return g_log_file != INVALID_HANDLE_VALUE;
}

bool experimental_leap_requested() {
    if (!g_profile.leap_writes_allowed()) return false;

    char path[MAX_PATH]{};
    if (!host_path(path, static_cast<DWORD>(std::size(path)))) return false;
    char* slash = std::strrchr(path, '\\');
    if (!slash) return false;
    *slash = '\0';

    char flag_path[MAX_PATH]{};
    std::snprintf(flag_path, sizeof(flag_path),
                  "%s\\hoirc_enable_leap.flag", path);
    HANDLE flag = CreateFileA(
        flag_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (flag == INVALID_HANDLE_VALUE) return false;
    CloseHandle(flag);
    return true;
}

bool paused_scan_requested() {
    char path[MAX_PATH]{};
    if (!host_path(path, static_cast<DWORD>(std::size(path)))) return false;
    char* slash = std::strrchr(path, '\\');
    if (!slash) return false;
    *slash = '\0';

    char flag_path[MAX_PATH]{};
    std::snprintf(flag_path, sizeof(flag_path),
                  "%s\\hoirc_enable_paused_scan.flag", path);
    HANDLE flag = CreateFileA(
        flag_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (flag == INVALID_HANDLE_VALUE) return false;
    CloseHandle(flag);
    return true;
}

DWORD WINAPI scan_paused_state(void* parameter) {
    const auto& image = *static_cast<const ModuleInfo*>(parameter);
    for (unsigned attempt = 1; ; ++attempt) {
        if (g_shutting_down.load(std::memory_order_acquire) ||
            g_sample_count.load(std::memory_order_relaxed) != 0) {
            return 0;
        }

        std::uint8_t* state = scan_for_game_state(image);
        if (state) {
            Snapshot snapshot{};
            if (read_snapshot(state, snapshot)) {
                if (g_leap_enabled.load(std::memory_order_acquire)) {
                    apply_leap_cache(state);
                    read_snapshot(state, snapshot);
                }
                g_scanned_game_state.store(state, std::memory_order_release);
                log_line(
                    "paused_memory_scan=confirmed attempt=%u ptr=%p "
                    "note=read_only structure fingerprint",
                    attempt, state);
                log_snapshot(state, snapshot);
                return 0;
            }
        }
        if (attempt <= 10 || attempt % 20 == 0) {
            log_line("paused_memory_scan=not_found attempt=%u", attempt);
        }
        const unsigned delay_ms = attempt <= 10 ? 2000 : 5000;
        for (unsigned elapsed_ms = 0;
             elapsed_ms < delay_ms; elapsed_ms += 100) {
            if (g_shutting_down.load(std::memory_order_acquire)) return 0;
            Sleep(100);
        }
    }
    return 0;
}

DWORD WINAPI initialize_probe(void*) {
    const bool log_ok = open_log();
    if (!log_ok) {
        if (g_init_event) SetEvent(g_init_event);
        return 1;
    }

    log_line("probe_version=8 read_only=1 profile_runtime=1");
    if (!is_hoi4_host()) {
        log_line("inactive_host");
        SetEvent(g_init_event);
        return 0;
    }

    std::string profile_error;
    if (!load_build_profile(g_profile, profile_error)) {
        log_line("profile_load_failed reason=%s", profile_error.c_str());
        SetEvent(g_init_event);
        return 0;
    }
    const char* profile_status =
        g_profile.status == ProfileStatus::verified ? "verified" :
        (g_profile.status == ProfileStatus::candidate ? "candidate" :
         "compiled");
    log_line(
        "profile_loaded status=%s sha256=%s version=%s expected_size=%lu "
        "expected_checksum=0x%08lX hourly_rva=0x%08lX patch_length=%zu",
        profile_status, g_profile.sha256.c_str(),
        g_profile.version.c_str(), g_profile.image_size,
        g_profile.pe_checksum, g_profile.hourly_tick_rva,
        g_profile.patch_length);

    if (!parse_module(GetModuleHandleA(nullptr), g_module_info)) {
        log_line("pe_parse_failed");
        SetEvent(g_init_event);
        return 0;
    }
    if (!validate_fingerprint(g_module_info)) {
        log_line("unsupported_build: expected_size=%lu actual_size=0x%08lX "
                 "expected_checksum=0x%08lX actual_checksum=0x%08lX",
                 g_profile.image_size,
                 g_module_info.nt->OptionalHeader.SizeOfImage,
                 g_profile.pe_checksum,
                 g_module_info.nt->OptionalHeader.CheckSum);
        SetEvent(g_init_event);
        return 0;
    }

    HookInfo hook{};
    if (!resolve_hook(g_module_info, hook)) {
        log_line("hook_signature_resolution_failed expected_rva=0x%08lX",
                 g_profile.hourly_tick_rva);
        SetEvent(g_init_event);
        return 0;
    }

    log_line("resolved string_rva=0x%08lX lea_rva=0x%08lX hourly_rva=0x%08lX",
             hook.string_rva, hook.instruction_rva, hook.hourly_tick_rva);
    if (!install_inline_hook(g_module_info, hook)) {
        log_line("hook_installation_failed last_error=%lu", GetLastError());
        SetEvent(g_init_event);
        return 0;
    }

    log_line("hourly_hook_installed patch_address=%p patch_length=%zu "
             "note=read_only calendar writes disabled",
             g_hook_target, g_profile.patch_length);

    const bool leap_requested = experimental_leap_requested();
    g_leap_enabled.store(leap_requested, std::memory_order_release);
    if (leap_requested) {
        log_line(
            "experimental_leap_deferred_until_first_tick "
            "day_rva=0x%08lX month_rva=0x%08lX",
            g_profile.day_getter_rva, g_profile.month_getter_rva);
    } else if (g_profile.status == ProfileStatus::candidate) {
        log_line("candidate_profile_read_only=1 leap_writes_disabled=1");
    }

    if (paused_scan_requested()) {
        g_scan_thread = CreateThread(nullptr, 0, scan_paused_state,
                                     &g_module_info, 0, nullptr);
        if (!g_scan_thread) {
            log_line(
                "paused_memory_scan_thread_failed last_error=%lu",
                GetLastError());
        }
    } else {
        log_line("paused_memory_scan=disabled_by_default");
    }
    SetEvent(g_init_event);
    return 0;
}

void shutdown_probe() {
    g_shutting_down.store(true, std::memory_order_release);
    if (g_init_event && g_init_thread) {
        WaitForSingleObject(g_init_event, 5000);
    }
    if (g_scan_thread) {
        WaitForSingleObject(g_scan_thread, 5000);
        CloseHandle(g_scan_thread);
        g_scan_thread = nullptr;
    }
    remove_inline_hook();

    auto restore_jump = [](std::uint8_t* target,
                           std::array<std::uint8_t, 14>& original) {
        if (!target) return;
        DWORD old_protect = 0;
        if (VirtualProtect(target, original.size(),
                           PAGE_EXECUTE_READWRITE, &old_protect)) {
            std::memcpy(target, original.data(), original.size());
            DWORD ignored = 0;
            VirtualProtect(target, original.size(), old_protect, &ignored);
            FlushInstructionCache(
                GetCurrentProcess(), target, original.size());
        }
    };
    restore_jump(g_day_of_month_target, g_day_of_month_original);
    restore_jump(g_month_index_target, g_month_index_original);

    log_line(
        "probe_shutdown samples=%u read_failures=%u cache_mismatches=%u "
        "sequence_violations=%u",
        g_sample_count.load(std::memory_order_relaxed),
        g_read_failures.load(std::memory_order_relaxed),
        g_cache_mismatches.load(std::memory_order_relaxed),
        g_sequence_violations.load(std::memory_order_relaxed));
    AcquireSRWLockExclusive(&g_log_lock);
    if (g_log_file != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(g_log_file);
        CloseHandle(g_log_file);
        g_log_file = INVALID_HANDLE_VALUE;
    }
    ReleaseSRWLockExclusive(&g_log_lock);

    if (g_trampoline) {
        VirtualFree(g_trampoline, 0, MEM_RELEASE);
        g_trampoline = nullptr;
    }
    if (g_init_event) {
        CloseHandle(g_init_event);
        g_init_event = nullptr;
    }
    if (g_init_thread) {
        CloseHandle(g_init_thread);
        g_init_thread = nullptr;
    }
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
        g_init_event = CreateEventA(nullptr, TRUE, FALSE, nullptr);
        if (!g_init_event) return FALSE;
        g_init_thread = CreateThread(nullptr, 0, initialize_probe, nullptr, 0, nullptr);
        if (!g_init_thread) {
            CloseHandle(g_init_event);
            g_init_event = nullptr;
            return FALSE;
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        // During process termination the game thread can no longer be safely
        // synchronized. The OS is about to tear down the address space anyway.
        if (reserved == nullptr) shutdown_probe();
    }
    return TRUE;
}
