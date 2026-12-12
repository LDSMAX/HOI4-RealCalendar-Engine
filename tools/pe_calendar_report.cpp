#include <windows.h>
#include <cstdio>
#include <cstring>

static bool find_bytes(const unsigned char* data, size_t size,
                       const char* needle, size_t needle_size,
                       size_t& offset) {
    if (needle_size == 0 || size < needle_size) return false;
    for (size_t i = 0; i <= size - needle_size; ++i) {
        if (std::memcmp(data + i, needle, needle_size) == 0) {
            offset = i;
            return true;
        }
    }
    return false;
}

int main(int argc, char** argv) {
    if (argc != 2) {
        std::puts("Usage: pe_calendar_report.exe <path\\hoi4.exe>");
        return 2;
    }

    HANDLE file = CreateFileA(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        std::printf("Cannot open: %s\n", argv[1]);
        return 3;
    }

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > 512LL * 1024 * 1024) {
        CloseHandle(file);
        std::puts("Invalid file size");
        return 4;
    }

    auto* data = new unsigned char[static_cast<size_t>(size.QuadPart)];
    DWORD read = 0;
    BOOL ok = ReadFile(file, data, static_cast<DWORD>(size.QuadPart), &read, nullptr);
    CloseHandle(file);
    if (!ok || read != static_cast<DWORD>(size.QuadPart)) {
        delete[] data;
        std::puts("Read failed");
        return 5;
    }

    const char* terms[] = {
        "Hourly tick on ",
        "CGregorianDate",
        "CDate@@",
        "CHourlyTickCommand"
    };

    std::puts("Offline HOI4 calendar symbol scan:");
    for (const char* term : terms) {
        size_t offset = 0;
        if (find_bytes(data, read, term, std::strlen(term), offset)) {
            std::printf("0x%llX  %s\n",
                        static_cast<unsigned long long>(offset), term);
        }
    }

    delete[] data;
    return 0;
}
