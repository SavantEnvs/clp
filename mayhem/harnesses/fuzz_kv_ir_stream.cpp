// Fuzzes the key-value (structured) CLP IR stream decoder used by clp-s and the log-converter:
// make_deserializer() (magic number + msgpack/JSON metadata) then deserialize_next_ir_unit() until
// end-of-stream or an error, serializing every decoded KeyValuePairLogEvent to JSON as a consumer
// would. Input is the raw KV-IR stream.
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include <nlohmann/json.hpp>

#include <clp/BufferReader.hpp>
#include <clp/ffi/ir_stream/decoding_methods.hpp>
#include <clp/ffi/ir_stream/Deserializer.hpp>
#include <clp/ffi/ir_stream/IrUnitType.hpp>
#include <clp/ffi/KeyValuePairLogEvent.hpp>
#include <clp/ffi/SchemaTree.hpp>
#include <clp/time_types.hpp>
#include <clp/TraceableException.hpp>

namespace {
using clp::ffi::ir_stream::IRErrorCode;

class IrUnitHandler {
public:
    [[nodiscard]] auto
    handle_log_event(clp::ffi::KeyValuePairLogEvent&& log_event, [[maybe_unused]] size_t idx)
            -> IRErrorCode {
        auto json = log_event.serialize_to_json();
        if (false == json.has_error()) {
            auto const& [auto_gen, user_gen] = json.value();
            (void)auto_gen.dump(-1, ' ', false, nlohmann::json::error_handler_t::ignore);
            (void)user_gen.dump(-1, ' ', false, nlohmann::json::error_handler_t::ignore);
        }
        return IRErrorCode::IRErrorCode_Success;
    }

    [[nodiscard]] static auto handle_utc_offset_change(
            [[maybe_unused]] clp::UtcOffset utc_offset_old,
            [[maybe_unused]] clp::UtcOffset utc_offset_new
    ) -> IRErrorCode {
        return IRErrorCode::IRErrorCode_Success;
    }

    [[nodiscard]] static auto handle_schema_tree_node_insertion(
            [[maybe_unused]] bool is_auto_generated,
            [[maybe_unused]] clp::ffi::SchemaTree::NodeLocator schema_tree_node_locator,
            [[maybe_unused]] std::shared_ptr<clp::ffi::SchemaTree const> const& schema_tree
    ) -> IRErrorCode {
        return IRErrorCode::IRErrorCode_Success;
    }

    [[nodiscard]] static auto handle_end_of_stream() -> IRErrorCode {
        return IRErrorCode::IRErrorCode_Success;
    }
};
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    clp::BufferReader reader{reinterpret_cast<char const*>(data), size};
    try {
        auto deserializer_result = clp::ffi::ir_stream::make_deserializer(reader, IrUnitHandler{});
        if (deserializer_result.has_error()) {
            return 0;
        }
        auto& deserializer = deserializer_result.value();
        while (true) {
            auto const unit = deserializer.deserialize_next_ir_unit(reader);
            if (unit.has_error()
                || clp::ffi::ir_stream::IrUnitType::EndOfStream == unit.value())
            {
                break;
            }
        }
    } catch (clp::TraceableException const&) {
        // Documented failure mode of the readers/deserializers (OperationFailed).
    }
    return 0;
}
