// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_QUERIES_INDEXED_SOURCE_BUNDLE_HEADER_GUARD
#define QUXLANG_QUERIES_INDEXED_SOURCE_BUNDLE_HEADER_GUARD

#include <quxlang/vmir2/source_index.hpp>

#include <variant>

namespace quxlang
{
    /** Shares the copy-on-write index of source files by deterministic file ID. */
    struct indexed_source_bundle_query
    {
        static constexpr auto query_id = "indexed_source_bundle";
        using input_type = std::monostate;
        using output_type = rpnx::cow< vmir2::source_index >;
    };
} // namespace quxlang

#endif // QUXLANG_QUERIES_INDEXED_SOURCE_BUNDLE_HEADER_GUARD
