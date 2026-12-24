// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com
#ifndef QUXLANG_LLVM_LOWERING_HEADER_GUARD
#define QUXLANG_LLVM_LOWERING_HEADER_GUARD
#include <quxlang/llvm-backend-types.hpp>
#include <quxlang/queries/output_llvm_input.hpp>
#include <rpnx/querygraph/querygraph.hpp>

namespace quxlang
{
    /** Assembles the backend input from frontend query results and lowers the unit while those results are alive. */
    template < rpnx::querygraph::query_handler_spec_c HandlerSpec >
    auto lower_llvm_unit(llvm_output_query_input const& input) -> typename rpnx::querygraph::coroutine< HandlerSpec >::template cosubroutine< rpnx::cow< llvm_backend::llvm_preoptimized_unit > >;
} // namespace quxlang
#endif
