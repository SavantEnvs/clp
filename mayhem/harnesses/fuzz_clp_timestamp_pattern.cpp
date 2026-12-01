// Fuzzes clp::TimestampPattern, the strptime-like timestamp detector/parser `clp c` runs on every
// line it compresses (search_known_ts_patterns), plus parsing with an input-supplied format and
// re-inserting the formatted timestamp (what `clp x` does on decompression).
// Input: <line> or <format> '\0' <line>.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <clp/Defs.h>
#include <clp/TimestampPattern.hpp>
#include <clp/TraceableException.hpp>

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    // Builds the static table of known patterns from constant strings; read-only afterwards.
    clp::TimestampPattern::init();
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    std::string_view const input{reinterpret_cast<char const*>(data), size};
    auto const sep = input.find('\0');
    std::string const line{std::string_view::npos == sep ? input : input.substr(sep + 1)};
    try {
        clp::epochtime_t ts{};
        size_t begin{};
        size_t end{};
        auto const* known = clp::TimestampPattern::search_known_ts_patterns(line, ts, begin, end);
        if (nullptr != known) {
            std::string msg = line.substr(0, begin) + line.substr(end);
            known->insert_formatted_timestamp(ts, msg);
        }
        if (std::string_view::npos != sep) {
            std::string const format{input.substr(0, sep)};
            for (uint8_t spaces = 0; spaces < 2; ++spaces) {
                clp::TimestampPattern const pattern{spaces, format};
                if (pattern.parse_timestamp(line, ts, begin, end)) {
                    std::string msg = line.substr(0, begin) + line.substr(end);
                    pattern.insert_formatted_timestamp(ts, msg);
                }
            }
        }
    } catch (clp::TraceableException const&) {
        // Documented failure mode (TimestampPattern::OperationFailed).
    }
    return 0;
}
