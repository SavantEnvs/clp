// Fuzzes the unstructured CLP IR stream decoder (what clp/clp-s/log viewers read from a *.clp IR
// file): get_encoding_type() on the magic number, then LogEventDeserializer<four|eight byte>::create
// (preamble + metadata JSON) and deserialize_log_event() until the stream ends, decoding every
// message back to text. Input is the raw IR stream; the magic number selects the encoding width.
#include <cstddef>
#include <cstdint>
#include <exception>
#include <optional>
#include <string>

#include <clp/BufferReader.hpp>
#include <clp/ffi/ir_stream/decoding_methods.hpp>
#include <clp/ir/LogEventDeserializer.hpp>
#include <clp/ir/types.hpp>

namespace {
template <typename encoded_variable_t>
void deserialize_all(clp::ReaderInterface& reader) {
    auto deserializer_result = clp::ir::LogEventDeserializer<encoded_variable_t>::create(reader);
    if (deserializer_result.has_error()) {
        return;
    }
    auto& deserializer = deserializer_result.value();
    while (true) {
        auto event_result = deserializer.deserialize_log_event();
        if (event_result.has_error()) {
            return;
        }
        std::optional<std::string> const message
                = event_result.value().get_message().decode_and_unparse();
        (void)message;
    }
}
}  // namespace

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    clp::BufferReader reader{reinterpret_cast<char const*>(data), size};
    try {
        auto const encoding = clp::ffi::ir_stream::get_encoding_type(reader);
        if (false == encoding.has_value()) {
            return 0;
        }
        if (clp::ffi::ir_stream::EncodingType::FourByte == encoding.value()) {
            deserialize_all<clp::ir::four_byte_encoded_variable_t>(reader);
        } else {
            deserialize_all<clp::ir::eight_byte_encoded_variable_t>(reader);
        }
    } catch (clp::TraceableException const&) {
        // Documented failure mode of the readers/deserializers (OperationFailed).
    }
    return 0;
}
