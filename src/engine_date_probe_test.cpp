#include "engine_date_probe.h"
#include <cstdio>
#include <cstring>

int main() {
    unsigned char fake_game_state[0x490]{};

    const std::uint32_t encoded = 0x29c55c0u + 100000u;
    for (unsigned i = 0; i < 4; ++i) {
        fake_game_state[hoirc::EngineDateOffsets::encoded_date + i] = static_cast<unsigned char>((encoded >> (8 * i)) & 0xff);
        fake_game_state[hoirc::EngineDateOffsets::date_object + hoirc::EngineDateOffsets::encoded_date_in_object + i] = static_cast<unsigned char>((encoded >> (8 * i)) & 0xff);
    }

    const std::uint32_t year = 1936;
    const std::uint32_t month = 1;
    const std::uint32_t day = 28;
    const std::uint32_t day_year = 58;
    const std::uint32_t month_length = 29;

    for (unsigned i = 0; i < 4; ++i) {
        fake_game_state[hoirc::EngineDateOffsets::year_field + i] = static_cast<unsigned char>((year >> (8 * i)) & 0xff);
        fake_game_state[hoirc::EngineDateOffsets::month_field + i] = static_cast<unsigned char>((month >> (8 * i)) & 0xff);
        fake_game_state[hoirc::EngineDateOffsets::day_field + i] = static_cast<unsigned char>((day >> (8 * i)) & 0xff);
        fake_game_state[hoirc::EngineDateOffsets::day_of_year_field + i] = static_cast<unsigned char>((day_year >> (8 * i)) & 0xff);
        fake_game_state[hoirc::EngineDateOffsets::month_length_field + i] = static_cast<unsigned char>((month_length >> (8 * i)) & 0xff);
    }

    hoirc::EngineDateSnapshot snapshot = hoirc::read_engine_date_snapshot(fake_game_state);
    if (!snapshot.offsets_valid) return 1;

    std::printf("year=%u month=%u day=%u month_length=%u encoded_match=%u\n",
                snapshot.year, snapshot.month_index, snapshot.day_of_month,
                snapshot.month_length,
                snapshot.encoded_date == snapshot.encoded_date_in_object);
    return 0;
}
