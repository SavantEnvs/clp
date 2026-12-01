# syntax=docker/dockerfile:1.7
# Commit image for y-scope/clp (components/core). Builds the fuzz harnesses over the clp string_utils,
# clp-s KQL parser (ANTLR runtime + simdjson compiled below), clp-s JSON ingest and archive reader,
# regex_utils and clp-s timestamp_parser libraries, plus the upstream Catch2 unit tests for them.
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
ARG SOURCE_DATE_EPOCH
ARG SANITIZER_FLAGS
ARG COVERAGE_FLAGS=
ARG MAYHEM_JOBS=

USER root
RUN [ -n "$SOURCE_DATE_EPOCH" ] && repro-sources-list.sh || true ; \
    apt-get update && apt-get install -yq --no-install-recommends \
        libboost-dev catch2 curl ca-certificates libzstd-dev libarchive-dev \
 && rm -rf /var/lib/apt/lists/*

# Header-only dependencies upstream's `task deps:core` downloads (versions/sha256 from
# taskfiles/deps/main.yaml), cached under /opt/toolchains/deps (SPEC §6.2 item 19).
# fmt and spdlog are used header-only (FMT_HEADER_ONLY, SPDLOG_HEADER_ONLY + SPDLOG_FMT_EXTERNAL),
# so nothing here needs compiling.
ARG FASTFLOAT_VER=8.2.10
ARG FASTFLOAT_SHA256=76f958dd97b1cf4d8862d1f0986a47d4bdfa8845252bae15ef0f40de3b95961f
ARG DATE_VER=3.0.1
ARG DATE_SHA256=7a390f200f0ccd207e8cff6757e04817c1a0aec3e327b006b7eb451c57ee3538
ARG FMT_VER=11.2.0
ARG FMT_SHA256=bc23066d87ab3168f27cef3e97d545fa63314f5c79df5ea444d41d56f962c6af
ARG YSTDLIB_VER=9ed78cd
ARG YSTDLIB_SHA256=65990dc2bcc4a355c2181bfe31a7800f492309d1bcd340f52a34e85047e61bc8
ARG NLOHMANN_VER=3.11.3
ARG NLOHMANN_SHA256=0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406
ARG MSGPACK_VER=7.0.0
ARG MSGPACK_SHA256=7504b7af7e7b9002ce529d4f941e1b7fb1fb435768780ce7da4abaac79bb156f
ARG SPDLOG_VER=1.15.3
ARG SPDLOG_SHA256=15a04e69c222eb6c01094b5c7ff8a249b36bb22788d72519646fb85feb267e67
RUN set -e; fetch() { \
      d="/opt/toolchains/deps/$1"; mkdir -p "$d/src"; \
      curl -fsSL --retry 5 --retry-delay 3 --retry-all-errors -o /tmp/dep.tgz "$2"; echo "$3  /tmp/dep.tgz" | sha256sum -c -; \
      tar -xzf /tmp/dep.tgz --strip-components=1 -C "$d/src"; rm -f /tmp/dep.tgz; mkdir -p "$d/include"; }; \
    fetch fast_float-${FASTFLOAT_VER} https://github.com/fastfloat/fast_float/archive/refs/tags/v${FASTFLOAT_VER}.tar.gz ${FASTFLOAT_SHA256}; \
    cp -r /opt/toolchains/deps/fast_float-${FASTFLOAT_VER}/src/include/fast_float /opt/toolchains/deps/fast_float-${FASTFLOAT_VER}/include/; \
    fetch date-${DATE_VER} https://github.com/HowardHinnant/date/archive/refs/tags/v${DATE_VER}.tar.gz ${DATE_SHA256}; \
    cp -r /opt/toolchains/deps/date-${DATE_VER}/src/include/date /opt/toolchains/deps/date-${DATE_VER}/include/; \
    fetch fmt-${FMT_VER} https://github.com/fmtlib/fmt/archive/refs/tags/${FMT_VER}.tar.gz ${FMT_SHA256}; \
    cp -r /opt/toolchains/deps/fmt-${FMT_VER}/src/include/fmt /opt/toolchains/deps/fmt-${FMT_VER}/include/; \
    fetch ystdlib-${YSTDLIB_VER} https://github.com/y-scope/ystdlib-cpp/archive/${YSTDLIB_VER}.tar.gz ${YSTDLIB_SHA256}; \
    mkdir -p /opt/toolchains/deps/ystdlib-${YSTDLIB_VER}/include/ystdlib; \
    cp -r /opt/toolchains/deps/ystdlib-${YSTDLIB_VER}/src/src/ystdlib/error_handling /opt/toolchains/deps/ystdlib-${YSTDLIB_VER}/include/ystdlib/; \
    fetch nlohmann_json-${NLOHMANN_VER} https://github.com/nlohmann/json/archive/refs/tags/v${NLOHMANN_VER}.tar.gz ${NLOHMANN_SHA256}; \
    cp -r /opt/toolchains/deps/nlohmann_json-${NLOHMANN_VER}/src/include/nlohmann /opt/toolchains/deps/nlohmann_json-${NLOHMANN_VER}/include/; \
    fetch msgpack-cxx-${MSGPACK_VER} https://github.com/msgpack/msgpack-c/releases/download/cpp-${MSGPACK_VER}/msgpack-cxx-${MSGPACK_VER}.tar.gz ${MSGPACK_SHA256}; \
    cp -r /opt/toolchains/deps/msgpack-cxx-${MSGPACK_VER}/src/include/. /opt/toolchains/deps/msgpack-cxx-${MSGPACK_VER}/include/; \
    fetch spdlog-${SPDLOG_VER} https://github.com/gabime/spdlog/archive/refs/tags/v${SPDLOG_VER}.tar.gz ${SPDLOG_SHA256}; \
    cp -r /opt/toolchains/deps/spdlog-${SPDLOG_VER}/src/include/spdlog /opt/toolchains/deps/spdlog-${SPDLOG_VER}/include/; \
    chmod -R a+rX,go-w /opt/toolchains/deps

# Compiled dependencies for the KQL target (clp_s::search::kql + clp_s::search::ast), same pins as
# taskfiles/deps/main.yaml: the ANTLR 4.13.2 C++ runtime (static, tests off so nothing is fetched) and
# simdjson 4.6.4 (its amalgamated singleheader/simdjson.cpp). Uninstrumented, -g -gdwarf-3.
ARG ANTLR_VER=4.13.2
ARG ANTLR_SHA256=9f18272a9b32b622835a3365f850dd1063d60f5045fb1e12ce475ae6e18a35bb
ARG SIMDJSON_VER=4.6.4
ARG SIMDJSON_SHA256=b091107844fe928158c5c2265c20360fff312889ddf7ebc4528a0f0f8f2ff9cd
RUN set -e; \
    d=/opt/toolchains/deps/antlr4-runtime-${ANTLR_VER}; mkdir -p "$d/src"; \
    curl -fsSL --retry 5 --retry-delay 3 --retry-all-errors -o /tmp/antlr.tgz https://github.com/antlr/antlr4/archive/refs/tags/${ANTLR_VER}.tar.gz; \
    echo "${ANTLR_SHA256}  /tmp/antlr.tgz" | sha256sum -c -; \
    tar -xzf /tmp/antlr.tgz --strip-components=3 -C "$d/src" antlr4-${ANTLR_VER}/runtime/Cpp; rm -f /tmp/antlr.tgz; \
    CC=clang CXX=clang++ cmake -S "$d/src" -B /tmp/antlr-build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_CXX_FLAGS="-g -gdwarf-3" -DANTLR4_INSTALL=ON -DANTLR_BUILD_CPP_TESTS=OFF \
      -DANTLR_BUILD_SHARED=OFF -DANTLR_BUILD_STATIC=ON -DCMAKE_INSTALL_PREFIX="$d"; \
    cmake --build /tmp/antlr-build -j"$(nproc)"; cmake --install /tmp/antlr-build; rm -rf /tmp/antlr-build; \
    d=/opt/toolchains/deps/simdjson-${SIMDJSON_VER}; mkdir -p "$d/src" "$d/include" "$d/lib"; \
    curl -fsSL --retry 5 --retry-delay 3 --retry-all-errors -o /tmp/simdjson.tgz https://github.com/simdjson/simdjson/archive/refs/tags/v${SIMDJSON_VER}.tar.gz; \
    echo "${SIMDJSON_SHA256}  /tmp/simdjson.tgz" | sha256sum -c -; \
    tar -xzf /tmp/simdjson.tgz --strip-components=1 -C "$d/src"; rm -f /tmp/simdjson.tgz; \
    cp "$d/src/singleheader/simdjson.h" "$d/include/"; \
    clang++ -std=c++20 -O2 -g -gdwarf-3 -I"$d/include" -c "$d/src/singleheader/simdjson.cpp" -o /tmp/simdjson.o; \
    ar rcs "$d/lib/libsimdjson.a" /tmp/simdjson.o; rm -f /tmp/simdjson.o; \
    chmod -R a+rX,go-w /opt/toolchains/deps

# clp-s JSON ingest / archive reader targets: Boost 1.87 (upstream's pin; ArchiveWriter needs
# boost/uuid/time_generator_v7.hpp, new in 1.86) with Boost.URL compiled, and log-surgeon b7fceed, whose
# core is a Rust crate (needs rustc >= the new_range_api stabilization; Debian's 1.85 is too old), so a
# pinned Rust toolchain is installed only to build it and then removed. abseil 20250512.0 is only
# fetched here; build.sh compiles it with $SANITIZER_FLAGS. zstd and libarchive come from apt.
ARG BOOST_VER=1.87.0
ARG BOOST_SHA256=d6c69e4459eb5d6ec208250291221e7ff4a2affde9af6e49c9303b89c687461f
ARG LOGSURGEON_VER=b7fceed
ARG LOGSURGEON_SHA256=da94979c62299e91ff5f292c0d360017e23c43686ca3a4710b8b082e1c376e4a
RUN set -e; \
    d=/opt/toolchains/deps/boost-${BOOST_VER}; mkdir -p "$d/src"; \
    curl -fsSL --retry 5 --retry-delay 3 --retry-all-errors -o /tmp/boost.tgz https://github.com/boostorg/boost/releases/download/boost-${BOOST_VER}/boost-${BOOST_VER}-b2-nodocs.tar.gz; \
    echo "${BOOST_SHA256}  /tmp/boost.tgz" | sha256sum -c -; \
    tar -xzf /tmp/boost.tgz --strip-components=1 -C "$d/src"; rm -f /tmp/boost.tgz; \
    cd "$d/src"; ./bootstrap.sh --with-toolset=clang --with-libraries=url >/dev/null; \
    ./b2 -j"$(nproc)" toolset=clang link=static variant=release debug-symbols=on cxxflags="-g -gdwarf-3 -std=c++20" --prefix="$d" install >/dev/null; \
    rm -rf "$d/src/bin.v2" "$d/src/libs" "$d/src/doc"
RUN set -e; \
    d=/opt/toolchains/deps/log-surgeon-${LOGSURGEON_VER}; mkdir -p "$d/src"; \
    curl -fsSL --retry 5 --retry-delay 3 --retry-all-errors -o /tmp/ls.tgz https://github.com/y-scope/log-surgeon/archive/${LOGSURGEON_VER}.tar.gz; \
    echo "${LOGSURGEON_SHA256}  /tmp/ls.tgz" | sha256sum -c -; \
    tar -xzf /tmp/ls.tgz --strip-components=1 -C "$d/src"; rm -f /tmp/ls.tgz;
ARG ABSL_VER=20250512.0
ARG ABSL_SHA256=7262daa7c1711406248c10f41026d685e88223bc92817d16fb93c19adb57f669
RUN set -e; d=/opt/toolchains/deps/abseil-cpp-${ABSL_VER}; mkdir -p "$d/src"; \
    curl -fsSL --retry 5 --retry-delay 3 --retry-all-errors -o /tmp/absl.tgz https://github.com/abseil/abseil-cpp/releases/download/${ABSL_VER}/abseil-cpp-${ABSL_VER}.tar.gz; \
    echo "${ABSL_SHA256}  /tmp/absl.tgz" | sha256sum -c -; \
    tar -xzf /tmp/absl.tgz --strip-components=1 -C "$d/src"; rm -f /tmp/absl.tgz
ARG RUSTUP_VER=1.28.2
ARG RUSTUP_SHA256=20a06e644b0d9bd2fbdbfd52d42540bdde820ea7df86e92e533c073da0cdd43c
ARG RUST_VER=1.97.0
RUN set -e; d=/opt/toolchains/rust-${RUST_VER}; \
    curl -fsSL --retry 5 --retry-delay 3 --retry-all-errors -o /tmp/rustup-init https://static.rust-lang.org/rustup/archive/${RUSTUP_VER}/x86_64-unknown-linux-gnu/rustup-init; \
    echo "${RUSTUP_SHA256}  /tmp/rustup-init" | sha256sum -c -; chmod +x /tmp/rustup-init; \
    RUSTUP_HOME=$d/rustup CARGO_HOME=$d/cargo /tmp/rustup-init -y -q --no-modify-path --profile minimal --default-toolchain ${RUST_VER}; rm -f /tmp/rustup-init; \
    s=/opt/toolchains/deps/log-surgeon-${LOGSURGEON_VER}; \
    export RUSTUP_HOME=$d/rustup CARGO_HOME=/tmp/cargo RUSTUP_TOOLCHAIN=${RUST_VER} PATH=$d/cargo/bin:$PATH; \
    CC=clang CXX=clang++ cmake -S "$s/src" -B /tmp/ls-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_CXX_FLAGS="-g -gdwarf-3" -Dlog_surgeon_BUILD_TESTING=OFF -DCMAKE_INSTALL_PREFIX="$s"; \
    cmake --build /tmp/ls-build -j"$(nproc)" >/tmp/ls.log 2>&1 || { grep -m3 -A3 "^error" /tmp/ls.log; exit 1; }; cmake --install /tmp/ls-build; rm -rf /tmp/ls-build /tmp/cargo $d; \
    chmod -R a+rX,go-w /opt/toolchains/deps

# clp compress + search target (streaming_archive writer/reader + Grep): the sqlite3 amalgamation
# upstream pins (3360000, compiled from source by its CMake like here) for MetadataDB, and
# Boost.Filesystem 1.87 (reader::Archive, clp::Utils) built from the same Boost tarball as above.
ARG SQLITE_VER=3360000
ARG SQLITE_SHA256=999826fe4c871f18919fdb8ed7ec9dd8217180854dd1fe21eea96aed36186729
RUN set -e; d=/opt/toolchains/deps/sqlite3-${SQLITE_VER}; mkdir -p "$d"; \
    curl -fsSL --retry 5 --retry-delay 3 --retry-all-errors -o /tmp/sqlite.zip https://www.sqlite.org/2021/sqlite-amalgamation-${SQLITE_VER}.zip; \
    echo "${SQLITE_SHA256}  /tmp/sqlite.zip" | sha256sum -c -; \
    cd /tmp && cmake -E tar xf /tmp/sqlite.zip && mv /tmp/sqlite-amalgamation-${SQLITE_VER} "$d/src"; rm -f /tmp/sqlite.zip; \
    d=/opt/toolchains/deps/boost-${BOOST_VER}; mkdir -p /tmp/boost-src; \
    curl -fsSL --retry 5 --retry-delay 3 --retry-all-errors -o /tmp/boost.tgz https://github.com/boostorg/boost/releases/download/boost-${BOOST_VER}/boost-${BOOST_VER}-b2-nodocs.tar.gz; \
    echo "${BOOST_SHA256}  /tmp/boost.tgz" | sha256sum -c -; \
    tar -xzf /tmp/boost.tgz --strip-components=1 -C /tmp/boost-src; rm -f /tmp/boost.tgz; \
    cd /tmp/boost-src; ./bootstrap.sh --with-toolset=clang --with-libraries=filesystem >/dev/null; \
    ./b2 -j"$(nproc)" toolset=clang link=static variant=release debug-symbols=on cxxflags="-g -gdwarf-3 -std=c++20" --prefix="$d" install >/dev/null; \
    cd /; rm -rf /tmp/boost-src; chmod -R a+rX,go-w /opt/toolchains/deps

USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

RUN if [ -x /opt/mayhem/ccache/prefill ]; then /opt/mayhem/ccache/prefill bash mayhem/build.sh; \
    else bash mayhem/build.sh; fi

RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
