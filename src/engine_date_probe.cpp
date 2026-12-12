#include "engine_date_probe.h"

namespace hoirc {

static std::uint32_t read_u32(const void* base, std::uint32_t offset) noexcept {
    const auto* p = static_cast<const unsigned char*>(base);
    std::uint32_t value{};
    for (unsigned i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(p[offset + i]) << (8 * i);
    return value;
}

EngineDateSnapshot read_engine_date_snapshot(const void* game_state) noexcept {
    EngineDateSnapshot snapshot{};
    if (!game_state) return snapshot;

    const auto* base = static_cast<const unsigned char*>(game_state);
    snapshot.encoded_date = read_u32(base, EngineDateOffsets::encoded_date);

    const void* date_object = base + EngineDateOffsets::date_object;
    snapshot.encoded_date_in_object = read_u32(date_object, EngineDateOffsets::encoded_date_in_object);
    snapshot.year = read_u32(base, EngineDateOffsets::year_field);
    snapshot.month_index = read_u32(base, EngineDateOffsets::month_field);
    snapshot.day_of_month = read_u32(base, EngineDateOffsets::day_field);
    snapshot.day_of_year = read_u32(base, EngineDateOffsets::day_of_year_field);
    snapshot.month_length = read_u32(base, EngineDateOffsets::month_length_field);

    snapshot.offsets_valid =
        snapshot.encoded_date == snapshot.encoded_date_in_object &&
        snapshot.month_index < 12 &&
        snapshot.month_length >= 28 && snapshot.month_length <= 31;

    return snapshot;
}

} // namespace hoirc
