#!/usr/bin/env bash
# mayhem/build.sh — builds the clp fuzz harnesses (sanitized) and the upstream Catch2 unit tests for
# the same libraries (normal flags). Air-gapped: every dependency is apt or /opt/toolchains/deps.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
cd "$SRC"

DEPS=/opt/toolchains/deps
CORE="$SRC/components/core"
INC=(-I"$CORE/src/clp" -I"$CORE/src"
     -I"$DEPS/fast_float-8.2.10/include" -I"$DEPS/date-3.0.1/include"
     -I"$DEPS/fmt-11.2.0/include" -I"$DEPS/ystdlib-9ed78cd/include"
     -I"$DEPS/nlohmann_json-3.11.3/include" -I"$DEPS/msgpack-cxx-7.0.0/include"
     -I"$DEPS/spdlog-1.15.3/include")
# KQL target: ANTLR runtime + simdjson are compiled deps, built in the Dockerfile.
ANTLR="$DEPS/antlr4-runtime-4.13.2"; SIMDJSON="$DEPS/simdjson-4.6.4"
# antlr4-runtime.h #undefs EOF, which header-only fmt's format-inl.h needs; parse fmt first.
KQL_INC=(-include fmt/format.h -I"$ANTLR/include/antlr4-runtime" -I"$SIMDJSON/include" -I"$CORE/src/clp_s/search/kql/generated")
KQL_LIBS=("$ANTLR/lib/libantlr4-runtime.a" "$SIMDJSON/lib/libsimdjson.a")
DEFS=(-DFMT_HEADER_ONLY -DSPDLOG_HEADER_ONLY -DSPDLOG_FMT_EXTERNAL)
LIB_SRCS=(
  "$CORE/src/clp/string_utils/string_utils.cpp"
  "$CORE/src/clp/regex_utils/ErrorCode.cpp"
  "$CORE/src/clp/regex_utils/regex_translation_utils.cpp"
  "$CORE/src/clp_s/timestamp_parser/ErrorCode.cpp"
  "$CORE/src/clp_s/timestamp_parser/TimestampParser.cpp"
)
# clp_s::search::kql + clp_s::search::ast (upstream CMake libraries clp_s_search_kql/_ast).
KQL_SRCS=("$CORE/src/clp_s/search/kql/kql.cpp")
for s in KqlBaseVisitor KqlLexer KqlParser KqlVisitor; do KQL_SRCS+=("$CORE/src/clp_s/search/kql/generated/$s.cpp"); done
for s in AndExpr ColumnDescriptor ConstantProp ConvertToExists TimestampLiteral EmptyExpr Expression \
         FilterExpr NarrowSchemasExpr NarrowTypes OrExpr OrOfAndForm SearchUtils \
         SetTimestampLiteralPrecision ValueLiteral; do
  KQL_SRCS+=("$CORE/src/clp_s/search/ast/$s.cpp")
done
# CLP IR stream decoding (unstructured + key-value IR); upstream has no CMake library for these, its
# unit-test target lists the sources the same way.
for s in BufferReader ReaderInterface TimestampPattern utf8_utils \
         ffi/encoding_methods ffi/utils ffi/SchemaTree ffi/KeyValuePairLogEvent ffi/EncodedTextAstError \
         ffi/ir_stream/decoding_methods ffi/ir_stream/DeserializerImpl ffi/ir_stream/IrDeserializationError \
         ffi/ir_stream/IrSerializationError ffi/ir_stream/ir_unit_deserialization_methods \
         ffi/ir_stream/KvIrDeserializerImpl ffi/ir_stream/UnstructuredIrDeserializerImpl \
         ffi/ir_stream/utils ffi/ir_stream/search/ErrorCode \
         ir/EncodedTextAst ir/LogEventDeserializer ir/parsing ir/utils \
         ffi/search/CompositeWildcardToken ffi/search/ExactVariableToken ffi/search/query_methods \
         ffi/search/QueryWildcard ffi/search/Subquery ffi/search/WildcardToken; do
  LIB_SRCS+=("$CORE/src/clp/$s.cpp")
done

# clp-s JSON ingest + single-file archive reader targets: upstream CMake libraries clp_s_clp_dependencies,
# clp_s_io, clp_s_archive_writer, clp_s_archive_reader, clp_s_timestamp_pattern and clpp, source lists
# copied from components/core/src/clp_s/CMakeLists.txt and src/clpp/CMakeLists.txt. Built into a static
# archive so each harness pulls only the objects it needs; sources already in LIB_SRCS are skipped.
BOOST="$DEPS/boost-1.87.0"; LOGSURGEON="$DEPS/log-surgeon-b7fceed"
ABSL="$SRC/build/mayhem/abseil"   # built below, see the abseil note
CLPS_INC=(-I"$BOOST/include" -I"$ABSL/include" -I"$LOGSURGEON/include" -I"$SIMDJSON/include"
          -I"$DEPS/ystdlib-9ed78cd/src/src")
CLPS_DEFS=(-DUSE_ZSTD_COMPRESSION=1 -DCLP_BUILD_CLP_S_ENABLE_CURL=0 -DCLP_BUILD_CLP_S_ENABLE_LIBARCHIVE=1 -DCLP_BUILD_CLPP_DECOMPOSITION=0)
CLPS_SRCS=()
for s in clp/BoundedReader.cpp clp/BufferedReader.cpp clp/BufferReader.cpp clp/EncodedVariableInterpreter.cpp \
         clp/ffi/EncodedTextAstError.cpp clp/ffi/encoding_methods.cpp clp/ffi/ir_stream/decoding_methods.cpp clp/ffi/ir_stream/DeserializerImpl.cpp \
         clp/ffi/ir_stream/encoding_methods.cpp clp/ffi/ir_stream/IrDeserializationError.cpp clp/ffi/ir_stream/IrSerializationError.cpp clp/ffi/ir_stream/ir_unit_deserialization_methods.cpp \
         clp/ffi/ir_stream/KvIrDeserializerImpl.cpp clp/ffi/ir_stream/search/ErrorCode.cpp clp/ffi/ir_stream/search/QueryHandlerImpl.cpp clp/ffi/ir_stream/search/utils.cpp \
         clp/ffi/ir_stream/Serializer.cpp clp/ffi/ir_stream/UnstructuredIrDeserializerImpl.cpp clp/ffi/ir_stream/utils.cpp clp/ffi/KeyValuePairLogEvent.cpp \
         clp/ffi/SchemaTree.cpp clp/FileDescriptor.cpp clp/FileReader.cpp clp/FileWriter.cpp \
         clp/GrepCore.cpp clp/ir/parsing.cpp clp/networking/socket_utils.cpp clpp/ErrorCode.cpp \
         clpp/Interpretation.cpp clpp/LogShapeStats.cpp clpp/ParentRuleShapes.cpp clpp/ParsingSpec.cpp \
         clp/Query.cpp clp/QueryToken.cpp clp/ReaderInterface.cpp clp/ReadOnlyMemoryMappedFile.cpp \
         clp_s/ArchiveReaderAdaptor.cpp clp_s/ArchiveReader.cpp clp_s/ArchiveWriter.cpp clp_s/ColumnReader.cpp \
         clp_s/ColumnWriter.cpp clp_s/DictionaryEntry.cpp clp_s/DictionaryWriter.cpp clp_s/FileReader.cpp \
         clp_s/FileWriter.cpp clp_s/FloatFormatEncoding.cpp clp_s/InputConfig.cpp clp_s/JsonFileIterator.cpp \
         clp_s/JsonParser.cpp clp_s/PackedStreamReader.cpp clp_s/RangeIndexWriter.cpp clp_s/ReaderUtils.cpp \
         clp_s/Schema.cpp clp_s/SchemaMap.cpp clp_s/SchemaReader.cpp clp_s/SchemaTree.cpp \
         clp_s/SchemaWriter.cpp clp_s/search/Projection.cpp clp_s/TimestampDictionaryReader.cpp clp_s/TimestampDictionaryWriter.cpp \
         clp_s/TimestampEntry.cpp clp_s/TimestampPattern.cpp clp/streaming_archive/ArchiveMetadata.cpp clp/streaming_compression/zstd/Compressor.cpp \
         clp/streaming_compression/zstd/Decompressor.cpp clp/StringReader.cpp clp_s/Utils.cpp clp_s/ZstdCompressor.cpp \
         clp_s/ZstdDecompressor.cpp clp/Thread.cpp clp/utf8_utils.cpp clp/Utils.cpp \
         clp/WriterInterface.cpp clp/LibarchiveReader.cpp clp/LibarchiveFileReader.cpp; do
  case " ${LIB_SRCS[*]} " in *" $CORE/src/$s "*) continue ;; esac
  CLPS_SRCS+=("$CORE/src/$s")
done

# clp compress + search target (`clp c` + `clg`): the clp executable's source list from
# components/core/src/clp/clp/CMakeLists.txt without the MySQL global metadata DB (and its config/
# factory, which only the CLI front end uses) and the CLI front end itself, plus clg's Grep sources.
# The sqlite3 amalgamation upstream compiles in is a dependency here (uninstrumented, like the rest).
SQLITE="$DEPS/sqlite3-3360000/src"
# upstream default GENERIC_COMPRESSION_TYPE=zstd (components/core/CMakeLists.txt).
CLP_INC=(-DUSE_ZSTD_COMPRESSION=1 -I"$BOOST/include" -I"$ABSL/include" -I"$DEPS/ystdlib-9ed78cd/src/src" -I"$SRC/build/mayhem/sqlite-inc")
CLP_CORE_SRCS=()
for s in clp/BufferedReader.cpp clp/BufferReader.cpp clp/database_utils.cpp clp/dictionary_utils.cpp \
         clp/EncodedVariableInterpreter.cpp clp/ffi/encoding_methods.cpp clp/ffi/EncodedTextAstError.cpp \
         clp/ffi/ir_stream/decoding_methods.cpp clp/ffi/ir_stream/encoding_methods.cpp \
         clp/ffi/ir_stream/IrDeserializationError.cpp clp/ffi/ir_stream/IrSerializationError.cpp \
         clp/ffi/ir_stream/utils.cpp clp/FileDescriptor.cpp clp/FileReader.cpp clp/FileWriter.cpp \
         clp/GlobalSQLiteMetadataDB.cpp clp/ir/EncodedTextAst.cpp clp/ir/LogEventDeserializer.cpp \
         clp/ir/LogEventSerializer.cpp clp/ir/parsing.cpp clp/ir/utils.cpp clp/LibarchiveFileReader.cpp \
         clp/LibarchiveReader.cpp clp/LogTypeDictionaryEntry.cpp clp/LogTypeDictionaryWriter.cpp \
         clp/MessageParser.cpp clp/ParsedMessage.cpp clp/Query.cpp clp/ReaderInterface.cpp \
         clp/ReadOnlyMemoryMappedFile.cpp clp/SQLiteDB.cpp clp/SQLitePreparedStatement.cpp \
         clp/streaming_archive/ArchiveMetadata.cpp clp/streaming_archive/MetadataDB.cpp \
         clp/streaming_archive/reader/Archive.cpp clp/streaming_archive/reader/File.cpp \
         clp/streaming_archive/reader/Message.cpp clp/streaming_archive/reader/Segment.cpp \
         clp/streaming_archive/reader/SegmentManager.cpp clp/streaming_archive/writer/Archive.cpp \
         clp/streaming_archive/writer/File.cpp clp/streaming_archive/writer/Segment.cpp \
         clp/streaming_archive/writer/utils.cpp clp/streaming_compression/passthrough/Compressor.cpp \
         clp/streaming_compression/passthrough/Decompressor.cpp \
         clp/streaming_compression/zstd/Compressor.cpp clp/streaming_compression/zstd/Decompressor.cpp \
         clp/StringReader.cpp clp/TimestampPattern.cpp clp/utf8_utils.cpp clp/Utils.cpp \
         clp/VariableDictionaryEntry.cpp clp/VariableDictionaryWriter.cpp clp/WriterInterface.cpp \
         clp/Grep.cpp clp/GrepCore.cpp clp/QueryToken.cpp clp/clp/FileCompressor.cpp; do
  case " ${LIB_SRCS[*]} ${CLPS_SRCS[*]} " in *" $CORE/src/$s "*) continue ;; esac
  CLP_CORE_SRCS+=("$CORE/src/$s")
done

# build/ is gitignored upstream, so `git clean -ffdX` removes it.
OUT="$SRC/build/mayhem"
rm -rf "$OUT"; mkdir -p "$OUT/fuzz/clps" "$OUT/test"

# abseil (upstream's pin 20250512.0): built here, not in the image, with the same $SANITIZER_FLAGS as
# the code using it, because raw_hash_set's layout depends on ABSL_HAVE_ADDRESS_SANITIZER (generation
# bytes) and an uninstrumented libabsl mismatches ASan-compiled headers. No SanCov: it stays out of
# the coverage map like the other dependencies.
CC="$CC" CXX="$CXX" cmake -S "$DEPS/abseil-cpp-20250512.0/src" -B "$OUT/abseil-build" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_STANDARD=20 -DABSL_BUILD_TESTING=OFF -DABSL_PROPAGATE_CXX_STD=ON \
  -DCMAKE_CXX_FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS" -DCMAKE_INSTALL_PREFIX="$ABSL" >/dev/null
cmake --build "$OUT/abseil-build" -j"$MAYHEM_JOBS" >/dev/null
cmake --install "$OUT/abseil-build" >/dev/null
CLPS_LIBS=("$BOOST/lib/libboost_url.a" "$LOGSURGEON/lib/liblog_surgeon.a" "$SIMDJSON/lib/libsimdjson.a"
           -Wl,--start-group "$ABSL"/lib/libabsl_*.a -Wl,--end-group -l:libzstd.a -larchive -lpthread -ldl -lm)

# gnu++20: upstream CMake keeps CMAKE_CXX_EXTENSIONS on, and TimestampParser.cpp uses GNU typeof.
# cobj <outdir> <source> <flags...>: compile one object, print its path
cobj() { local dir="$1" src="$2"; shift 2; local o="$dir/$(basename "${src%.*}")_$(echo "$src" | cksum | cut -d' ' -f1).o"; "$CXX" "$@" -c "$src" -o "$o" >&2 && echo "$o"; }

# 1) Sanitized library objects (the fuzzed project code) + harnesses.
# SanCov on the library too ($SANITIZER_FLAGS carries no coverage flags); unconditional.
FUZZ_FLAGS=(-std=gnu++20 $SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS -O1 "${DEFS[@]}" "${INC[@]}")
LIB_OBJS=()
for s in "${LIB_SRCS[@]}"; do LIB_OBJS+=("$(cobj "$OUT/fuzz" "$s" "${FUZZ_FLAGS[@]}")"); done
KQL_OBJS=()
for s in "${KQL_SRCS[@]}"; do KQL_OBJS+=("$(cobj "$OUT/fuzz" "$s" "${FUZZ_FLAGS[@]}" "${KQL_INC[@]}")"); done
# Compiled in parallel (about 70 TUs); cobj prints each object path.
export CXX
mapfile -t CLPS_OBJS < <(printf '%s\n' "${CLPS_SRCS[@]}" "${KQL_SRCS[@]:5}" | \
  xargs -P "$MAYHEM_JOBS" -I{} bash -c 'd="$1" s="$2"; shift 2; o="$d/$(basename "${s%.*}")_$(echo "$s" | cksum | cut -d" " -f1).o"; "$CXX" "$@" -c "$s" -o "$o" >&2 && echo "$o"' _ "$OUT/fuzz/clps" {} "${FUZZ_FLAGS[@]}" "${CLPS_DEFS[@]}" "${CLPS_INC[@]}")
[ "${#CLPS_OBJS[@]}" -eq $(( ${#CLPS_SRCS[@]} + ${#KQL_SRCS[@]} - 5 )) ] || { echo "build.sh: clp-s object compile failed" >&2; exit 1; }
rm -f "$OUT/fuzz/libclps.a"; ar rcs "$OUT/fuzz/libclps.a" "${CLPS_OBJS[@]}"
# clp core (compress + search target), into its own archive; sqlite3 is a plain dependency object.
mkdir -p "$OUT/fuzz/clp" "$OUT/sqlite-inc"; ln -sfn "$SQLITE" "$OUT/sqlite-inc/sqlite3"
mapfile -t CLP_CORE_OBJS < <(printf '%s\n' "${CLP_CORE_SRCS[@]}" | \
  xargs -P "$MAYHEM_JOBS" -I{} bash -c 'd="$1" s="$2"; shift 2; o="$d/$(basename "${s%.*}")_$(echo "$s" | cksum | cut -d" " -f1).o"; "$CXX" "$@" -c "$s" -o "$o" >&2 && echo "$o"' _ "$OUT/fuzz/clp" {} "${FUZZ_FLAGS[@]}" "${CLP_INC[@]}")
[ "${#CLP_CORE_OBJS[@]}" -eq "${#CLP_CORE_SRCS[@]}" ] || { echo "build.sh: clp core object compile failed" >&2; exit 1; }
rm -f "$OUT/fuzz/libclpcore.a"; ar rcs "$OUT/fuzz/libclpcore.a" "${CLP_CORE_OBJS[@]}"
"$CC" -O2 $DEBUG_FLAGS -DSQLITE_THREADSAFE=1 -c "$SQLITE/sqlite3.c" -o "$OUT/fuzz/sqlite3.o"
LSAN_OBJ="$(cobj "$OUT/fuzz" "$SRC/mayhem/lsan_off.cc" $SANITIZER_FLAGS $DEBUG_FLAGS)"
"$CC" $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/fuzz/standalone_main.o"

for h in fuzz_wildcard_match fuzz_regex_to_wildcard fuzz_timestamp_parser fuzz_ir_stream fuzz_kv_ir_stream fuzz_clp_timestamp_pattern fuzz_ffi_encoding fuzz_kql fuzz_clp_s_json_ingest fuzz_clp_s_archive_reader fuzz_clp_compress_search; do
  extra=(); extra_inc=()
  if [ "$h" = fuzz_kql ]; then extra=("${KQL_OBJS[@]}" "${KQL_LIBS[@]}"); extra_inc=("${KQL_INC[@]}"); fi
  case "$h" in fuzz_clp_s_*) extra=("$OUT/fuzz/libclps.a" "${CLPS_LIBS[@]}"); extra_inc=("${CLPS_DEFS[@]}" "${CLPS_INC[@]}") ;; esac
  if [ "$h" = fuzz_clp_compress_search ]; then
    extra=(-Wl,--start-group "$OUT/fuzz/libclpcore.a" "$OUT/fuzz/libclps.a" -Wl,--end-group "$OUT/fuzz/sqlite3.o"
           "$BOOST/lib/libboost_filesystem.a" "${CLPS_LIBS[@]}")
    [ -f "$BOOST/lib/libboost_atomic.a" ] && extra+=("$BOOST/lib/libboost_atomic.a")
    extra_inc=("${CLP_INC[@]}")
  fi
  hobj="$(cobj "$OUT/fuzz" "$SRC/mayhem/harnesses/$h.cpp" "${FUZZ_FLAGS[@]}" "${extra_inc[@]}")"
  "$CXX" $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$hobj" "${extra[@]}" "${LIB_OBJS[@]}" "$LSAN_OBJ" -o "$SRC/$h"
  "$CXX" $SANITIZER_FLAGS -fsanitize=fuzzer-no-link $DEBUG_FLAGS "$OUT/fuzz/standalone_main.o" "$hobj" "${extra[@]}" "${LIB_OBJS[@]}" "$LSAN_OBJ" -o "$SRC/$h-standalone"
done

# 2) Upstream unit tests for these libraries, with normal flags (no sanitizers).
TEST_FLAGS=(-std=gnu++20 -O1 $COVERAGE_FLAGS "${DEFS[@]}" "${INC[@]}" "${KQL_INC[@]}" -I"$CORE/tests")
TEST_OBJS=()
for s in "${LIB_SRCS[@]}" "${KQL_SRCS[@]}" \
         "$CORE/src/clp_s/tests/test-kql.cpp" \
         "$CORE/tests/test-string_utils.cpp" \
         "$CORE/tests/test-regex_utils.cpp" \
         "$CORE/src/clp_s/timestamp_parser/test/test_TimestampParser.cpp" \
         "$CORE/tests/test-encoding_methods.cpp" \
         "$CORE/tests/test-query_methods.cpp" \
         "$CORE/tests/test-TimestampPattern.cpp"; do
  TEST_OBJS+=("$(cobj "$OUT/test" "$s" "${TEST_FLAGS[@]}")")
done
"$CXX" $COVERAGE_FLAGS "${TEST_OBJS[@]}" "${KQL_LIBS[@]}" -lCatch2Main -lCatch2 -o "$OUT/clp-unit-tests"
echo "build.sh: OK"
