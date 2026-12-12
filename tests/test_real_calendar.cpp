#include "real_calendar.h"
#include "calendar_probe.h"
#include <iostream>

using namespace hoirc;

int main() {
    if (!is_leap_year(1936)) return 1;
    if (is_leap_year(1937)) return 2;
    if (is_leap_year(1900)) return 3;
    if (!is_leap_year(2000)) return 4;

    GregorianDate leap{1936, 2, 28, 23};
    leap = advance_hour(leap);
    if (leap != GregorianDate{1936, 2, 29, 0}) return 5;

    leap = advance_hour(leap);
    if (leap != GregorianDate{1936, 2, 29, 1}) return 6;

    GregorianDate century{2000, 2, 28, 23};
    century = advance_hour(century);
    if (century != GregorianDate{2000, 2, 29, 0}) return 7;

    if (calendar_from_day_index(58, 23) != GregorianDate{1936, 2, 28, 23}) return 8;
    if (calendar_from_day_index(59, 0) != GregorianDate{1936, 2, 29, 0}) return 9;
    if (calendar_from_day_index(60, 0) != GregorianDate{1936, 3, 1, 0}) return 10;
    if (calendar_from_day_index(365, 0) != GregorianDate{1936, 12, 31, 0}) return 11;
    if (calendar_from_day_index(366, 0) != GregorianDate{1937, 1, 1, 0}) return 15;

    for (GregorianDate date : {
             GregorianDate{1, 1, 1, 0},
             GregorianDate{4, 2, 29, 12},
             GregorianDate{100, 3, 1, 5},
             GregorianDate{400, 2, 29, 23},
             GregorianDate{1936, 2, 29, 18},
             GregorianDate{2000, 12, 31, 22},
             GregorianDate{2100, 3, 1, 0},
             GregorianDate{9999, 12, 31, 23}}) {
        const auto index = day_index_from_date(date);
        if (calendar_from_day_index(index, date.hour) != date) return 12;
    }

    EngineFixedDate fixed{};
    if (!decode_engine_fixed_date(0x039F22C8u, fixed)) return 16;
    if (fixed.year != 1936 || fixed.day_of_year != 59 || fixed.hour != 0) return 17;

    std::uint32_t reencoded = 0;
    if (!encode_engine_fixed_date(fixed, reencoded)) return 18;
    if (reencoded != 0x039F22C8u) return 19;

    GregorianDate leapEncoded{};
    if (!decode_engine_leap_date(0x039F22C8u, leapEncoded)) return 20;
    if (leapEncoded != GregorianDate{1936, 2, 29, 0}) return 21;

    std::uint32_t leapRaw = 0;
    if (!encode_engine_leap_date({1936, 2, 29, 12}, leapRaw)) return 22;
    if (!decode_engine_leap_date(leapRaw, leapEncoded)) return 23;
    if (leapEncoded != GregorianDate{1936, 2, 29, 12}) return 24;

    for (GregorianDate date : {
             GregorianDate{1936, 2, 29, 0},
             GregorianDate{1936, 2, 29, 23},
             GregorianDate{1936, 3, 1, 0},
             GregorianDate{1937, 1, 1, 6},
             GregorianDate{1940, 2, 29, 18},
             GregorianDate{2000, 2, 29, 12},
             GregorianDate{2100, 3, 1, 0}}) {
        std::uint32_t encoded_date = 0;
        if (!encode_engine_leap_date(date, encoded_date)) return 27;
        GregorianDate decoded_date{};
        if (!decode_engine_leap_date(encoded_date, decoded_date)) return 28;
        if (decoded_date != date) return 29;
    }

    const auto anchor_date = GregorianDate{1936, 1, 1, 0};
    const auto anchor_encoded = 0x029C55C0u + 1936u * 365u * 24u;
    GregorianDate anchored{};
    if (!decode_engine_leap_date_from_anchor(
            anchor_encoded + 59u * 24u, anchor_date,
            anchor_encoded, anchored)) return 30;
    if (anchored != GregorianDate{1936, 2, 29, 0}) return 31;
    if (!decode_engine_leap_date_from_anchor(
            anchor_encoded + 60u * 24u, anchor_date,
            anchor_encoded, anchored)) return 32;
    if (anchored != GregorianDate{1936, 3, 1, 0}) return 33;

    EngineFixedDate early_fixed{1900, 0, 0};
    std::uint32_t early_anchor = 0;
    if (!encode_engine_fixed_date(early_fixed, early_anchor)) return 34;
    GregorianDate early{};
    if (!decode_engine_leap_date_from_anchor(
            early_anchor, {1900, 1, 1, 0}, early_anchor, early)) return 35;
    if (early != GregorianDate{1900, 1, 1, 0}) return 36;
    if (!decode_engine_leap_date_from_anchor(
            early_anchor + 365u * 24u, {1900, 1, 1, 0},
            early_anchor, early)) return 37;
    if (early != GregorianDate{1901, 1, 1, 0}) return 38;

    EngineFixedDate late_fixed{1944, 157, 0};
    std::uint32_t late_anchor = 0;
    if (!encode_engine_fixed_date(late_fixed, late_anchor)) return 39;
    GregorianDate late{};
    if (!decode_engine_leap_date_from_anchor(
            late_anchor, {1944, 6, 6, 0}, late_anchor, late)) return 40;
    if (late != GregorianDate{1944, 6, 6, 0}) return 41;
    if (!decode_engine_leap_date_from_anchor(
            late_anchor + 1u, {1944, 6, 6, 0},
            late_anchor, late)) return 42;
    if (late != GregorianDate{1944, 6, 6, 1}) return 43;

    std::uint32_t anchored_encoded = 0;
    if (!encode_engine_leap_date_from_anchor(
            {1944, 6, 7, 12}, {1944, 6, 6, 0},
            late_anchor, anchored_encoded)) return 44;
    if (anchored_encoded != late_anchor + 36u) return 45;

    EngineFixedDate year_2000{2000, 0, 12};
    std::uint32_t year_2000_encoded = 0;
    if (!encode_engine_fixed_date(year_2000, year_2000_encoded)) return 46;
    GregorianDate preserved{};
    if (!decode_engine_fixed_as_gregorian(
            year_2000_encoded, preserved)) return 47;
    if (preserved != GregorianDate{2000, 1, 1, 12}) return 48;

    EngineFixedDate year_2020{2020, 0, 1};
    std::uint32_t year_2020_encoded = 0;
    if (!encode_engine_fixed_date(year_2020, year_2020_encoded)) return 49;
    if (!decode_engine_fixed_as_gregorian(
            year_2020_encoded, preserved)) return 50;
    if (preserved != GregorianDate{2020, 1, 1, 1}) return 51;

    SafeCalendarProbe probe;
    EngineProbeResult result = probe.compare({1936, 2, 28, 23});
    if (!result.read_success) return 25;
    if (result.write_attempted || result.write_allowed) return 26;

    std::cout << "real calendar tests passed\n";
    return 0;
}
