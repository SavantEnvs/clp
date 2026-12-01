// Fuzzes clp-s compression (`clp-s c`): JsonParser::ingest() + store() on one input file, with the
// options clp-s's command line uses by default (compression level 3, single-file archive). The input
// type is sniffed by upstream's InputConfig (JSON lines, KV-IR, zstd-wrapped input, or plain text
// logs), so this reaches the simdjson-driven JSON ingest, the KV-IR ingest and the archive writer.
// The produced single-file archive is then read back with ArchiveReader and decompressed to JSON
// (what `clp-s x` does), so the writer's output is checked by the reader.
//
// State: each input gets a fresh mkdtemp() scratch dir under $TMPDIR, removed afterwards.
#include <unistd.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <system_error>

#include <clp/BufferReader.hpp>
#include <clp/TraceableException.hpp>
#include <clp_s/ArchiveReader.hpp>
#include <clp_s/FileWriter.hpp>
#include <clp_s/InputConfig.hpp>
#include <clp_s/JsonParser.hpp>
#include <clp_s/TraceableException.hpp>
#include <spdlog/spdlog.h>

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    // clp-s logs every rejected record; the level is fixed for the whole run.
    spdlog::set_level(spdlog::level::off);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    char const* tmp = std::getenv("TMPDIR");
    std::string tmpl = std::string(nullptr != tmp && '\0' != tmp[0] ? tmp : "/tmp")
                       + "/clp-s-fuzz-XXXXXX";
    if (nullptr == mkdtemp(tmpl.data())) {
        return 0;
    }
    std::filesystem::path const scratch{tmpl};
    std::filesystem::path const input = scratch / "input";
    std::filesystem::path const archives = scratch / "archives";
    {
        std::ofstream out(input, std::ios::binary);
        out.write(reinterpret_cast<char const*>(data), static_cast<std::streamsize>(size));
    }
    std::filesystem::create_directory(archives);

    try {
        clp_s::JsonParserOption option{};
        option.input_paths_and_canonical_filenames.emplace_back(
                clp_s::Path{.source = clp_s::InputSource::Filesystem, .path = input.string()},
                input.string()
        );
        option.archives_dir = archives.string();
        option.target_encoded_size = 8ULL * 1024 * 1024 * 1024;
        option.max_document_size = 512ULL * 1024 * 1024;
        option.min_table_size = 1ULL * 1024 * 1024;
        option.compression_level = 3;
        option.timestamp_key = "timestamp";
        option.single_file_archive = true;
        bool ingested = false;
        {
            clp_s::JsonParser parser(option);
            ingested = parser.ingest();
            if (ingested) {
                (void)parser.store();
            }
        }
        if (ingested) {
            for (auto const& entry : std::filesystem::directory_iterator(archives)) {
                std::ifstream in(entry.path(), std::ios::binary);
                std::string const bytes{
                        std::istreambuf_iterator<char>(in),
                        std::istreambuf_iterator<char>()
                };
                auto reader = std::make_shared<clp::BufferReader>(bytes.data(), bytes.size());
                clp_s::ArchiveReader archive_reader(
                        reader,
                        entry.path().filename().string(),
                        clp_s::ArchiveReader::Options{.m_extract_mode = true}
                );
                archive_reader.read_dictionaries_and_metadata();
                archive_reader.open_packed_streams();
                clp_s::FileWriter writer;
                writer.open(
                        (scratch / "original").string(),
                        clp_s::FileWriter::OpenMode::CreateForWriting
                );
                archive_reader.store(writer);
                writer.close();
            }
        }
    } catch (clp_s::TraceableException const&) {
        // Documented failure mode of clp-s's readers/writers (OperationFailed).
    } catch (clp::TraceableException const&) {
        // Same, for the clp readers clp-s uses (zstd, IR deserializer).
    } catch (std::exception const&) {
        // clp-s's own entry point treats any std::exception as a handled error: clp-s.cpp:758 wraps compress() the same
        // way (SPDLOG_ERROR + exit 1). Sanitizer reports are not exceptions and still abort.
    }

    std::error_code ec;
    std::filesystem::remove_all(scratch, ec);
    return 0;
}
