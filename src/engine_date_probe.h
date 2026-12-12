#pragma once
#include <cstdint>
#include "real_calendar.h"

namespace hoirc {

// 以下偏移来自本地 hoi4.exe 机器码候选分析。
// 只允许在实际 CHourlyTick 运行期读取验证，不允许直接写入。
struct EngineDateOffsets {
    static constexpr std::uint32_t date_object = 0x460;
    static constexpr std::uint32_t encoded_date = 0x468;
    static constexpr std::uint32_t year_field = 0x478;
    static constexpr std::uint32_t month_field = 0x488;
    static constexpr std::uint32_t day_field = 0x480;
    static constexpr std::uint32_t day_of_year_field = 0x484;
    static constexpr std::uint32_t month_length_field = 0x47c;
    static constexpr std::uint32_t encoded_date_in_object = 0x8;
};

struct EngineDateSnapshot {
    std::uint32_t encoded_date{};
    std::uint32_t encoded_date_in_object{};
    std::uint32_t year{};
    std::uint32_t month_index{};
    std::uint32_t day_of_month{};
    std::uint32_t day_of_year{};
    std::uint32_t month_length{};
    bool offsets_valid{};
};

// 运行期探针使用者必须首先验证 snapshot 连续性和编译版本。
EngineDateSnapshot read_engine_date_snapshot(const void* game_state) noexcept;

} // namespace hoirc
