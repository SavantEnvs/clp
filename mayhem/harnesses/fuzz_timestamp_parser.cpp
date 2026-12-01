// Fuzzes clp_s::timestamp_parser (timestamp pattern compiler, timestamp parsing and marshalling used
// when clp-s ingests JSON/log records). Input: <pattern> '\0' <timestamp>; without a '\0' the whole
// input is a timestamp string matched against the default known patterns.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <clp_s/timestamp_parser/TimestampParser.hpp>

namespace tp = clp_s::timestamp_parser;

namespace {
auto default_patterns() -> std::vector<tp::TimestampPattern> const& {
    // Read-only after construction: built from constant pattern strings, never input-dependent.
    static std::vector<tp::TimestampPattern> const patterns = [] {
        auto r = tp::get_all_default_timestamp_patterns();
        return r.has_error() ? std::vector<tp::TimestampPattern>{} : std::move(r.value());
    }();
    return patterns;
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    std::string_view const input{reinterpret_cast<char const*>(data), size};
    auto const sep = input.find('\0');
    std::string generated;
    if (std::string_view::npos == sep) {
        std::string const ts{input};
        for (bool json : {false, true}) {
            generated.clear();
            auto found = tp::search_known_timestamp_patterns(ts, default_patterns(), json, generated);
            (void)found;
        }
        return 0;
    }

    std::string const pattern_str{input.substr(0, sep)};
    std::string const ts{input.substr(sep + 1)};
    auto pattern = tp::TimestampPattern::create(pattern_str);
    if (pattern.has_error()) {
        return 0;
    }
    for (bool json : {false, true}) {
        generated.clear();
        auto parsed = tp::parse_timestamp(ts, pattern.value(), json, generated);
        if (false == parsed.has_error()) {
            std::string out;
            (void)tp::marshal_timestamp(parsed.value().first, pattern.value(), out);
        }
    }
    return 0;
}
