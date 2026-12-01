// Fuzzes clp_s::search::kql::parse_kql_expression, the KQL query parser `clp-s s <archive> <query>`
// runs on the user's query (clp-s.cpp: istringstream(query) -> parse_kql_expression), followed by
// the archive-independent AST passes the search pipeline applies to the parsed expression
// (ConstantProp/OrOfAndForm, as in EvaluateRangeIndexFilters/SchemaMatch, then NarrowTypes and
// ConvertToExists). The same bytes are also parsed as a projection column (parse_projection_column,
// what `clp-s s --projection` reads).
#include <cstddef>
#include <cstdint>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>

#include <spdlog/spdlog.h>

#include <clp_s/search/ast/ConstantProp.hpp>
#include <clp_s/search/ast/ConvertToExists.hpp>
#include <clp_s/search/ast/EmptyExpr.hpp>
#include <clp_s/search/ast/Expression.hpp>
#include <clp_s/search/ast/NarrowTypes.hpp>
#include <clp_s/search/ast/OrOfAndForm.hpp>
#include <clp_s/search/kql/kql.hpp>

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    // The parser reports syntax errors via SPDLOG_ERROR; silence it once (no input changes it).
    spdlog::set_level(spdlog::level::off);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    std::string const query{reinterpret_cast<char const*>(data), size};

    std::istringstream query_stream{query};
    auto expr = clp_s::search::kql::parse_kql_expression(query_stream);
    if (nullptr != expr && nullptr == std::dynamic_pointer_cast<clp_s::search::ast::EmptyExpr>(expr)) {
        auto copy = expr->copy();
        clp_s::search::ast::OrOfAndForm standard_form;
        copy = standard_form.run(copy);
        clp_s::search::ast::ConstantProp constant_prop;
        copy = constant_prop.run(copy);
        clp_s::search::ast::NarrowTypes narrow_types;
        copy = narrow_types.run(copy);
        clp_s::search::ast::ConvertToExists convert_to_exists;
        copy = convert_to_exists.run(copy);
    }

    (void)clp_s::search::kql::parse_projection_column(std::string_view{query});
    return 0;
}
