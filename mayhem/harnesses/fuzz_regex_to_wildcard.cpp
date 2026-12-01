// Fuzzes clp::regex_utils::regex_to_wildcard (regex -> wildcard translation used for search
// queries). First byte selects the translator config; the rest is the regex string. A successful
// translation is then used as a wildcard query against the regex text, as a search would.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include <regex_utils/regex_translation_utils.hpp>
#include <regex_utils/RegexToWildcardTranslatorConfig.hpp>
#include <string_utils/string_utils.hpp>

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    if (size < 1) {
        return -1;
    }
    uint8_t const flags = data[0];
    std::string const regex{reinterpret_cast<char const*>(data + 1), size - 1};

    auto default_result = clp::regex_utils::regex_to_wildcard(regex);
    clp::regex_utils::RegexToWildcardTranslatorConfig const config{
            0 != (flags & 1U),
            0 != (flags & 2U)
    };
    auto result = clp::regex_utils::regex_to_wildcard(regex, config);
    for (auto* r : {&default_result, &result}) {
        if (false == r->has_error()) {
            std::string const wild = clp::string_utils::clean_up_wildcard_search_string(r->value());
            (void)clp::string_utils::wildcard_match_unsafe(regex, wild, false == config.case_insensitive_wildcard());
        }
    }
    return 0;
}
