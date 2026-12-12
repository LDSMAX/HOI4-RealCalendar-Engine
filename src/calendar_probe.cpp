#include "calendar_probe.h"

namespace hoirc {

EngineProbeResult SafeCalendarProbe::compare(const GregorianDate& engine_date) const noexcept {
    EngineProbeResult result{};
    result.read_success = is_valid_date(engine_date);
    result.write_attempted = false;
    result.write_allowed = false;
    result.engine_date = engine_date;
    result.expected_next = advance_hour(engine_date);
    return result;
}

} // namespace hoirc
