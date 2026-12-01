// Fuzzes the clp-s single-file archive reader (what `clp-s x` / `clp-s s` open, and what the
// ffi/sfa ClpArchiveReader wraps): the input bytes are opened as a single-file archive through
// ArchiveReader's ReaderInterface constructor, its header, metadata, dictionaries and packed
// streams are read, and every table is decoded back to JSON (ArchiveReader::store, the
// out-of-order `clp-s x` path).
//
// State: none kept; decoded JSON goes to a per-input mkstemp() file under $TMPDIR, removed after.
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>

#include <clp/BufferReader.hpp>
#include <clp/TraceableException.hpp>
#include <clp_s/ArchiveReader.hpp>
#include <clp_s/FileWriter.hpp>
#include <clp_s/TraceableException.hpp>
#include <spdlog/spdlog.h>

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    spdlog::set_level(spdlog::level::off);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    char const* tmp = std::getenv("TMPDIR");
    std::string out_path = std::string(nullptr != tmp && '\0' != tmp[0] ? tmp : "/tmp")
                           + "/clp-s-sfa-XXXXXX";
    int const fd = mkstemp(out_path.data());
    if (fd < 0) {
        return 0;
    }
    close(fd);
    try {
        auto reader = std::make_shared<clp::BufferReader>(reinterpret_cast<char const*>(data), size);
        clp_s::ArchiveReader archive_reader(
                reader,
                "fuzz-archive",
                clp_s::ArchiveReader::Options{.m_extract_mode = true}
        );
        archive_reader.read_dictionaries_and_metadata();
        archive_reader.open_packed_streams();
        clp_s::FileWriter writer;
        writer.open(out_path, clp_s::FileWriter::OpenMode::CreateForWriting);
        archive_reader.store(writer);
        writer.close();
    } catch (clp_s::TraceableException const&) {
        // Documented failure mode of the archive readers (OperationFailed).
    } catch (clp::TraceableException const&) {
        // Same, for the clp readers underneath (BufferReader, zstd decompressor).
    } catch (std::exception const&) {
        // clp-s's own entry point treats any std::exception as a handled error: clp-s.cpp:780 wraps every `clp-s x` decompress_archive() the same
        // way (SPDLOG_ERROR + exit 1). Sanitizer reports are not exceptions and still abort.
    }
    unlink(out_path.c_str());
    return 0;
}
