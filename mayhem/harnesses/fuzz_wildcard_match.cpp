// Fuzzes clp::string_utils wildcard matching (the code behind every CLP wildcard search) plus the
// other string parsers in the same library. Input: <tame> '\0' <wild>. The wildcard string is first
// passed through clean_up_wildcard_search_string(), which is the precondition the API documents for
// wildcard_match_unsafe*() (no consecutive '*', no dangling escape); nothing is added around it, so
// patterns without a leading/trailing '*' (upstream fix 583fdde) are reached.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <string_utils/string_utils.hpp>

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    std::string_view const input{reinterpret_cast<char const*>(data), size};
    auto const sep = input.find('\0');
    std::string_view tame = input;
    std::string_view raw_wild;
    if (std::string_view::npos != sep) {
        tame = input.substr(0, sep);
        raw_wild = input.substr(sep + 1);
    }

    std::string const wild = clp::string_utils::clean_up_wildcard_search_string(raw_wild);
    // Copy tame into an exactly-sized heap buffer so ASan sees any read past its end.
    std::string const tame_copy{tame};
    (void)clp::string_utils::wildcard_match_unsafe_case_sensitive(tame_copy, wild);
    (void)clp::string_utils::wildcard_match_unsafe(tame_copy, wild, false);

    std::string const unescaped = clp::string_utils::unescape_string(raw_wild);
    std::string lowered{tame};
    clp::string_utils::to_lower(lowered);
    (void)clp::string_utils::trim_trailing_whitespace(tame);

    int64_t i64{};
    (void)clp::string_utils::convert_string_to_int(tame, i64);
    double dbl{};
    (void)clp::string_utils::convert_string_to_double(tame, dbl);
    return 0;
}
