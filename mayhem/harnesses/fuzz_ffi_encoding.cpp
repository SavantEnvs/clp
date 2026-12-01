// Fuzzes clp::ffi message encoding/decoding (how every log message is split into a logtype plus
// encoded/dictionary variables) and wildcard-query handling over encoded messages:
// encode_message -> decode_message, wildcard_query_matches_any_encoded_var, and
// ffi::search::generate_subqueries. Input: <message> '\0' <wildcard query>; the query is cleaned with
// clean_up_wildcard_search_string() as the search APIs require.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <clp/ffi/encoding_methods.hpp>
#include <clp/ffi/search/query_methods.hpp>
#include <clp/ffi/search/Subquery.hpp>
#include <clp/ir/types.hpp>
#include <clp/TraceableException.hpp>
#include <string_utils/string_utils.hpp>

namespace {
template <typename encoded_variable_t>
void round_trip(std::string_view message, std::string const& query) {
    std::string logtype;
    std::vector<encoded_variable_t> encoded_vars;
    std::vector<int32_t> dictionary_var_bounds;
    if (false == clp::ffi::encode_message(message, logtype, encoded_vars, dictionary_var_bounds)) {
        return;
    }
    // Build the dictionary-variable arguments from the bounds exactly as upstream's tests do.
    std::string all_dictionary_vars;
    std::vector<int32_t> dictionary_var_end_offsets;
    for (size_t i = 0; i + 1 < dictionary_var_bounds.size(); i += 2) {
        all_dictionary_vars.append(
                message.data() + dictionary_var_bounds[i],
                message.data() + dictionary_var_bounds[i + 1]
        );
        dictionary_var_end_offsets.push_back(static_cast<int32_t>(all_dictionary_vars.length()));
    }
    std::string const decoded = clp::ffi::decode_message(
            logtype,
            encoded_vars.data(),
            encoded_vars.size(),
            all_dictionary_vars,
            dictionary_var_end_offsets.data(),
            dictionary_var_end_offsets.size()
    );
    (void)decoded;
    (void)clp::ffi::wildcard_query_matches_any_encoded_var<clp::ir::VariablePlaceholder::Float>(
            query, logtype, encoded_vars.data(), encoded_vars.size()
    );
    (void)clp::ffi::wildcard_query_matches_any_encoded_var<clp::ir::VariablePlaceholder::Integer>(
            query, logtype, encoded_vars.data(), encoded_vars.size()
    );

    std::vector<clp::ffi::search::Subquery<encoded_variable_t>> subqueries;
    clp::ffi::search::generate_subqueries(query, subqueries);
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    std::string_view const input{reinterpret_cast<char const*>(data), size};
    auto const sep = input.find('\0');
    std::string_view const message = std::string_view::npos == sep ? input : input.substr(0, sep);
    std::string const query = clp::string_utils::clean_up_wildcard_search_string(
            std::string_view::npos == sep ? std::string_view{} : input.substr(sep + 1)
    );
    try {
        round_trip<clp::ir::eight_byte_encoded_variable_t>(message, query);
        round_trip<clp::ir::four_byte_encoded_variable_t>(message, query);
    } catch (clp::TraceableException const&) {
        // Documented failure mode (e.g. ffi::search::QueryMethodFailed, EncodingException).
    }
    return 0;
}
