// Fuzzes the clp (unstructured logs) compress + search round trip: `clp c` followed by `clg`.
//
// Input layout: the first line is the search string (what `clg <archives> <query>` takes), the
// second line is "<begin_ts> <end_ts>" (clg's --tge/--tle; a line that does not parse as two
// integers means "no time bound"), and the rest is the log file. The log file is compressed with
// upstream's clp::clp::FileCompressor into a streaming archive (MessageParser, timestamp pattern
// detection, dictionaries, segments, the sqlite MetadataDB and GlobalSQLiteMetadataDB), using the
// `clp c` defaults. Every archive produced is then opened with streaming_archive::reader::Archive and
// searched the way clg.cpp's search()/search_files() do: GrepCore::process_raw_query, segment
// narrowing, Grep::calculate_sub_queries_relevant_to_file and Grep::search_and_output (which reaches
// reader::File::find_message_in_time_range, the code of upstream fix bc3f428).
//
// Errors: clg.cpp and clp.cpp catch TraceableException around open/search and compression, so the
// same are caught here. State: each input gets a fresh mkdtemp() scratch dir under $TMPDIR, removed
// afterwards; the spdlog level is set once in LLVMFuzzerInitialize.
#include <unistd.h>

#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <boost/uuid/random_generator.hpp>
#include <spdlog/spdlog.h>

#include <clp/clp/FileCompressor.hpp>
#include <clp/clp/FileToCompress.hpp>
#include <clp/Defs.h>
#include <clp/GlobalSQLiteMetadataDB.hpp>
#include <clp/Grep.hpp>
#include <clp/GrepCore.hpp>
#include <clp/Query.hpp>
#include <clp/streaming_archive/Constants.hpp>
#include <clp/streaming_archive/reader/Archive.hpp>
#include <clp/streaming_archive/reader/File.hpp>
#include <clp/streaming_archive/reader/Message.hpp>
#include <clp/streaming_archive/writer/Archive.hpp>
#include <clp/TraceableException.hpp>

namespace {
std::string_view next_line(std::string_view& rest) {
    auto const pos = rest.find('\n');
    std::string_view line = rest.substr(0, pos);
    rest = (std::string_view::npos == pos) ? std::string_view{} : rest.substr(pos + 1);
    return line;
}

void sink(std::string const&, clp::streaming_archive::reader::Message const&, std::string const&, void*) {}

// clg.cpp search(): build the queries, then search_files() over the file iterator(s).
void search_archive(
        std::string const& archive_path,
        std::string const& search_string,
        clp::epochtime_t begin_ts,
        clp::epochtime_t end_ts
) {
    using clp::streaming_archive::reader::Archive;
    using clp::streaming_archive::reader::File;
    Archive archive;
    archive.open(archive_path);
    archive.refresh_dictionaries();

    auto const& logtype_dict{archive.get_logtype_dictionary()};
    auto const& var_dict{archive.get_var_dictionary()};
    auto result = clp::GrepCore::process_raw_query(
            logtype_dict,
            var_dict,
            search_string,
            begin_ts,
            end_ts,
            false
    );
    if (false == result.has_value()) {
        archive.close();
        return;
    }
    std::vector<clp::Query> queries;
    std::set<clp::segment_id_t> ids_of_segments_to_search;
    auto& query = result.value();
    bool const is_superseding = false == query.contains_sub_queries();
    if (false == is_superseding) {
        query.calculate_ids_of_matching_segments(
                [&logtype_dict](clp::logtype_dictionary_id_t id) -> std::set<clp::segment_id_t> const& {
                    return logtype_dict.get_entry(id).get_ids_of_segments_containing_entry();
                },
                [&var_dict](clp::variable_dictionary_id_t id) -> std::set<clp::segment_id_t> const& {
                    return var_dict.get_entry(id).get_ids_of_segments_containing_entry();
                }
        );
        for (auto& sub_query : query.get_sub_queries()) {
            auto const& ids = sub_query.get_ids_of_matching_segments();
            ids_of_segments_to_search.insert(ids.cbegin(), ids.cend());
        }
    }
    queries.push_back(query);

    auto search_files = [&](clp::streaming_archive::MetadataDB::FileIterator& it) {
        File compressed_file;
        for (; it.has_next(); it.next()) {
            if (clp::ErrorCode_Success == archive.open_file(compressed_file, it)) {
                clp::Grep::calculate_sub_queries_relevant_to_file(compressed_file, queries);
                for (auto const& q : queries) {
                    archive.reset_file_indices(compressed_file);
                    clp::Grep::search_and_output(q, SIZE_MAX, archive, compressed_file, sink, nullptr);
                }
            }
            archive.close_file(compressed_file);
        }
    };
    if (is_superseding) {
        auto it = archive.get_file_iterator(begin_ts, end_ts, "", false);
        search_files(*it);
    } else {
        auto it = archive.get_file_iterator(begin_ts, end_ts, "", clp::cInvalidSegmentId, false);
        search_files(*it);
        for (auto segment_id : ids_of_segments_to_search) {
            it->set_segment_id(segment_id);
            search_files(*it);
        }
    }
    archive.close();
}
}  // namespace

extern "C" int LLVMFuzzerInitialize(int*, char***) {
    // clp logs every rejected file/message; the level is fixed for the whole run.
    spdlog::set_level(spdlog::level::off);
    return 0;
}

extern "C" int LLVMFuzzerTestOneInput(uint8_t const* data, size_t size) {
    std::string_view rest{reinterpret_cast<char const*>(data), size};
    std::string const search_string{next_line(rest)};
    std::string const ts_line{next_line(rest)};
    clp::epochtime_t begin_ts = clp::cEpochTimeMin;
    clp::epochtime_t end_ts = clp::cEpochTimeMax;
    {
        char* end = nullptr;
        errno = 0;
        long long const b = std::strtoll(ts_line.c_str(), &end, 10);
        if (0 == errno && end != ts_line.c_str()) {
            char* end2 = nullptr;
            long long const e = std::strtoll(end, &end2, 10);
            if (0 == errno && end2 != end) {
                begin_ts = b;
                end_ts = e;
            }
        }
    }

    char const* tmp = std::getenv("TMPDIR");
    std::string tmpl = std::string(nullptr != tmp && '\0' != tmp[0] ? tmp : "/tmp")
                       + "/clp-fuzz-XXXXXX";
    if (nullptr == mkdtemp(tmpl.data())) {
        return 0;
    }
    std::filesystem::path const scratch{tmpl};
    std::filesystem::path const input = scratch / "input.log";
    std::filesystem::path const archives = scratch / "archives";
    {
        std::ofstream out(input, std::ios::binary);
        out.write(rest.data(), static_cast<std::streamsize>(rest.size()));
    }
    std::filesystem::create_directory(archives);

    bool compressed = false;
    try {
        // clp compression.cpp compress(), with CommandLineArguments' defaults.
        clp::GlobalSQLiteMetadataDB global_metadata_db{
                (archives / clp::streaming_archive::cMetadataDBFileName).string()
        };
        auto uuid_generator = boost::uuids::random_generator();
        clp::streaming_archive::writer::Archive::UserConfig config;
        config.id = uuid_generator();
        config.creator_id = uuid_generator();
        config.creation_num = 0;
        config.target_segment_uncompressed_size = 1L * 1024 * 1024 * 1024;
        config.compression_level = 3;
        config.output_dir = archives.string();
        config.global_metadata_db = &global_metadata_db;
        config.print_archive_stats_progress = false;
        size_t const target_data_size_of_dicts = 100L * 1024 * 1024;
        size_t const target_encoded_file_size = 512L * 1024 * 1024;

        clp::streaming_archive::writer::Archive archive_writer;
        archive_writer.open(config);
        clp::clp::FileCompressor file_compressor{uuid_generator};
        clp::clp::FileToCompress const file{input.string(), input.string(), 0};
        file_compressor.compress_file(
                target_data_size_of_dicts,
                config,
                target_encoded_file_size,
                file,
                archive_writer
        );
        archive_writer.close();
        compressed = true;
    } catch (clp::TraceableException const&) {
    }

    if (compressed) {
        std::error_code ec;
        for (auto const& entry : std::filesystem::directory_iterator(archives, ec)) {
            if (false == entry.is_directory()) {
                continue;
            }
            try {
                search_archive(entry.path().string(), search_string, begin_ts, end_ts);
            } catch (clp::TraceableException const&) {
            }
        }
    }

    std::error_code ec;
    std::filesystem::remove_all(scratch, ec);
    return 0;
}
