#pragma once
#include "real_calendar.h"
#include <cstdint>

namespace hoirc {

struct EngineProbeResult {
    bool read_success{};
    bool write_attempted{};
    bool write_allowed{};
    GregorianDate engine_date{};
    GregorianDate expected_next{};
};

// 安全默认实现：只读，不访问进程、不写入任何引擎内存。
class SafeCalendarProbe {
public:
    EngineProbeResult compare(const GregorianDate& engine_date) const noexcept;
};

} // namespace hoirc
