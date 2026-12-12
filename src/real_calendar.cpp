#include "real_calendar.h"

namespace hoirc {

namespace {

// Proleptic Gregorian conversion. The algorithm maps a civil date to an
// arbitrary integer day number and back without any time-zone or historical
// calendar cutover rules.
std::int64_t days_from_civil(std::int64_t year, std::uint32_t month, std::uint32_t day) noexcept {
    year -= month <= 2 ? 1 : 0;
    const std::int64_t era = (year >= 0 ? year : year - 399) / 400;
    const auto year_of_era = static_cast<std::uint32_t>(year - era * 400);
    const auto adjusted_month = static_cast<std::uint32_t>(
        static_cast<std::int32_t>(month) + (month > 2 ? -3 : 9));
    const std::uint32_t day_of_year =
        (153 * adjusted_month + 2) / 5 +
        day - 1;
    const std::uint32_t day_of_era =
        year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return era * 146097 + static_cast<std::int64_t>(day_of_era) - 719468;
}

GregorianDate civil_from_days(std::int64_t day_number) noexcept {
    day_number += 719468;
    const std::int64_t era = (day_number >= 0 ? day_number : day_number - 146096) / 146097;
    const auto day_of_era = static_cast<std::uint32_t>(day_number - era * 146097);
    const std::uint32_t year_of_era =
        (day_of_era - day_of_era / 1460 + day_of_era / 36524 -
         day_of_era / 146096) / 365;
    std::int64_t year = static_cast<std::int64_t>(year_of_era) + era * 400;
    const std::uint32_t day_of_year =
        day_of_era - (365 * year_of_era + year_of_era / 4 - year_of_era / 100);
    const std::uint32_t month_prime = (5 * day_of_year + 2) / 153;
    const std::uint32_t day = day_of_year - (153 * month_prime + 2) / 5 + 1;
    const auto month = static_cast<std::uint32_t>(
        static_cast<std::int32_t>(month_prime) + (month_prime < 10 ? 3 : -9));
    year += month <= 2 ? 1 : 0;

    return {
        static_cast<std::int32_t>(year),
        static_cast<std::int32_t>(month),
        static_cast<std::int32_t>(day),
        0
    };
}

std::int64_t floor_divide(std::int64_t value, std::int64_t divisor) noexcept {
    std::int64_t quotient = value / divisor;
    const std::int64_t remainder = value % divisor;
    if (remainder != 0 && ((remainder < 0) != (divisor < 0))) --quotient;
    return quotient;
}

} // namespace

bool GregorianDate::operator==(const GregorianDate& other) const noexcept {
    return year == other.year && month == other.month && day == other.day && hour == other.hour;
}

bool is_leap_year(int32_t year) noexcept {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

int32_t days_in_month(int32_t year, int32_t month) noexcept {
    if (month == 2) return is_leap_year(year) ? 29 : 28;
    if (month == 4 || month == 6 || month == 9 || month == 11) return 30;
    if (month >= 1 && month <= 12) return 31;
    return 0;
}

bool is_valid_date(const GregorianDate& date) noexcept {
    if (date.year < 1 || date.month < 1 || date.month > 12) return false;
    if (date.day < 1 || date.day > days_in_month(date.year, date.month)) return false;
    return date.hour >= 0 && date.hour < 24;
}

GregorianDate advance_hour(GregorianDate date) noexcept {
    if (!is_valid_date(date)) return date;

    ++date.hour;
    if (date.hour < 24) return date;

    date.hour = 0;
    ++date.day;
    if (date.day <= days_in_month(date.year, date.month)) return date;

    date.day = 1;
    ++date.month;
    if (date.month <= 12) return date;

    date.month = 1;
    ++date.year;
    return date;
}

std::int64_t day_index_from_date(const GregorianDate& date) noexcept {
    if (!is_valid_date(date)) return 0;
    const std::int64_t epoch = days_from_civil(calendar_epoch_year, 1, 1);
    return days_from_civil(date.year, static_cast<std::uint32_t>(date.month),
                           static_cast<std::uint32_t>(date.day)) - epoch;
}

GregorianDate calendar_from_day_index(std::int64_t day_index, int32_t hour) noexcept {
    if (hour < 0 || hour >= 24) return {};
    const std::int64_t epoch = days_from_civil(calendar_epoch_year, 1, 1);
    GregorianDate result = civil_from_days(epoch + day_index);
    result.hour = hour;
    return result;
}

bool decode_engine_fixed_date(std::uint32_t encoded,
                              EngineFixedDate& date) noexcept {
    if (encoded < engine_calendar_bias) return false;
    const std::uint64_t biased = encoded - engine_calendar_bias;
    constexpr std::uint64_t hours_per_day = 24;
    constexpr std::uint64_t hours_per_year = 365 * hours_per_day;

    date.year = static_cast<int32_t>(biased / hours_per_year);
    const std::uint64_t hours_into_year = biased % hours_per_year;
    date.day_of_year = static_cast<int32_t>(hours_into_year / hours_per_day);
    date.hour = static_cast<int32_t>(hours_into_year % hours_per_day);
    return true;
}

bool encode_engine_fixed_date(const EngineFixedDate& date,
                              std::uint32_t& encoded) noexcept {
    if (date.year < 1 || date.day_of_year < 0 || date.day_of_year >= 365 ||
        date.hour < 0 || date.hour >= 24) {
        return false;
    }

    const std::uint64_t value = static_cast<std::uint64_t>(engine_calendar_bias) +
        (static_cast<std::uint64_t>(date.year) * 365 +
         static_cast<std::uint64_t>(date.day_of_year)) * 24 +
        static_cast<std::uint64_t>(date.hour);
    if (value > UINT32_MAX) return false;
    encoded = static_cast<std::uint32_t>(value);
    return true;
}

bool decode_engine_fixed_as_gregorian(std::uint32_t encoded,
                                      GregorianDate& date) noexcept {
    EngineFixedDate fixed{};
    if (!decode_engine_fixed_date(encoded, fixed) || fixed.year < 1) {
        return false;
    }

    static constexpr std::int32_t month_lengths[12] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
    };
    std::int32_t remaining = fixed.day_of_year;
    std::int32_t month = 0;
    while (month < 12 && remaining >= month_lengths[month]) {
        remaining -= month_lengths[month];
        ++month;
    }
    if (month >= 12) return false;

    date = {
        fixed.year,
        month + 1,
        remaining + 1,
        fixed.hour
    };
    return is_valid_date(date);
}

bool decode_engine_leap_date(std::uint32_t encoded,
                             GregorianDate& date) noexcept {
    constexpr std::uint64_t epoch_year_hours =
        static_cast<std::uint64_t>(calendar_epoch_year) * 365 * 24;
    constexpr std::uint32_t epoch_encoded =
        static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(engine_calendar_bias) + epoch_year_hours);
    return decode_engine_leap_date_from_anchor(
        encoded, {calendar_epoch_year, 1, 1, 0}, epoch_encoded, date);
}

bool encode_engine_leap_date(const GregorianDate& date,
                             std::uint32_t& encoded) noexcept {
    constexpr std::uint64_t epoch_year_hours =
        static_cast<std::uint64_t>(calendar_epoch_year) * 365 * 24;
    constexpr std::uint32_t epoch_encoded =
        static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(engine_calendar_bias) + epoch_year_hours);
    return encode_engine_leap_date_from_anchor(
        date, {calendar_epoch_year, 1, 1, 0}, epoch_encoded, encoded);
}

bool decode_engine_leap_date_from_anchor(
    std::uint32_t encoded,
    const GregorianDate& anchor_date,
    std::uint32_t anchor_encoded,
    GregorianDate& date) noexcept {
    if (!is_valid_date(anchor_date)) return false;

    const std::int64_t anchor_day = day_index_from_date(anchor_date);
    const std::int64_t relative_hours =
        static_cast<std::int64_t>(encoded) -
        static_cast<std::int64_t>(anchor_encoded);
    const std::int64_t absolute_hours =
        anchor_day * 24 + anchor_date.hour + relative_hours;
    const std::int64_t day = floor_divide(absolute_hours, 24);
    const auto hour = static_cast<std::int32_t>(absolute_hours - day * 24);
    date = calendar_from_day_index(day, hour);
    return is_valid_date(date);
}

bool encode_engine_leap_date_from_anchor(
    const GregorianDate& date,
    const GregorianDate& anchor_date,
    std::uint32_t anchor_encoded,
    std::uint32_t& encoded) noexcept {
    if (!is_valid_date(date) || !is_valid_date(anchor_date)) return false;

    const std::int64_t date_hours =
        day_index_from_date(date) * 24 + date.hour;
    const std::int64_t anchor_hours =
        day_index_from_date(anchor_date) * 24 + anchor_date.hour;
    const std::int64_t value =
        static_cast<std::int64_t>(anchor_encoded) +
        date_hours - anchor_hours;
    if (value < 0 ||
        value > static_cast<std::int64_t>(UINT32_MAX)) {
        return false;
    }
    encoded = static_cast<std::uint32_t>(value);
    return true;
}

} // namespace hoirc
