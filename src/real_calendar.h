#pragma once
#include <cstdint>

namespace hoirc {

struct GregorianDate {
    int32_t year{};
    int32_t month{};
    int32_t day{};
    int32_t hour{};
    bool operator==(const GregorianDate&) const noexcept;
};

bool is_leap_year(int32_t year) noexcept;
int32_t days_in_month(int32_t year, int32_t month) noexcept;
bool is_valid_date(const GregorianDate&) noexcept;
GregorianDate advance_hour(GregorianDate date) noexcept;

// HOI4 stores an absolute year plus a fixed 365-day day-of-year, biased by
// 5000 years for signed division. The leap-aware helpers reinterpret that
// serialization clock without requiring 1936 as the scenario epoch.
constexpr int32_t calendar_epoch_year = 1936;
constexpr std::int64_t engine_calendar_bias =
    5000LL * 365LL * 24LL;
std::int64_t day_index_from_date(const GregorianDate& date) noexcept;
GregorianDate calendar_from_day_index(std::int64_t day_index, int32_t hour = 0) noexcept;

struct EngineFixedDate {
    int32_t year{};
    int32_t day_of_year{};
    int32_t hour{};
};

bool decode_engine_fixed_date(std::uint32_t encoded,
                              EngineFixedDate& date) noexcept;
bool encode_engine_fixed_date(const EngineFixedDate& date,
                              std::uint32_t& encoded) noexcept;

bool decode_engine_leap_date(std::uint32_t encoded,
                             GregorianDate& date) noexcept;
bool encode_engine_leap_date(const GregorianDate& date,
                             std::uint32_t& encoded) noexcept;

// Decode the engine's own 365-day date while keeping its absolute year. This
// is used before a campaign anchor has been established and prevents old
// scenarios from falling back through the 1936 leap-day projection.
bool decode_engine_fixed_as_gregorian(std::uint32_t encoded,
                                      GregorianDate& date) noexcept;

// The engine's fixed 365-day calendar is only a serialization clock. Map it
// onto the Gregorian calendar relative to the first date observed in the
// current campaign. Anchoring at the campaign date preserves early and late
// start years instead of forcing every scenario through a 1936 epoch.
bool decode_engine_leap_date_from_anchor(
    std::uint32_t encoded,
    const GregorianDate& anchor_date,
    std::uint32_t anchor_encoded,
    GregorianDate& date) noexcept;
bool encode_engine_leap_date_from_anchor(
    const GregorianDate& date,
    const GregorianDate& anchor_date,
    std::uint32_t anchor_encoded,
    std::uint32_t& encoded) noexcept;

} // namespace hoirc
