// Copyright 2023-2025 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_PARSERS_TRY_PARSE_FUNCTION_DECLARATION_HEADER_GUARD
#define QUXLANG_PARSERS_TRY_PARSE_FUNCTION_DECLARATION_HEADER_GUARD

#include "quxlang/data/compilation_result.hpp"

#include <algorithm>
#include <optional>

#include <quxlang/ast2/ast2_function_delegate.hpp>
#include <quxlang/parsers/parse_code_align.hpp>
#include <quxlang/parsers/parse_function_args.hpp>
#include <quxlang/parsers/parse_function_block.hpp>
#include <quxlang/parsers/keyword.hpp>
#include <quxlang/parsers/try_parse_function_delegates.hpp>
#include <quxlang/parsers/try_parse_function_return_type.hpp>
#include <quxlang/parsers/parse_expression.hpp>
#include <quxlang/parsers/parse_whitespace_and_comments.hpp>

namespace quxlang::parsers
{
    function_block parse_function_block(parsing_context& ctx);

    /** Parses one VIRTUAL suffix and its optional slot constraints. */
    inline auto try_parse_function_virtual_specifier(parsing_context& ctx) -> std::optional< ast2_virtual_specifier >
    {
        parse_iterator& pos = ctx.iter_pos;
        parse_iterator const end = ctx.iter_end;
        skip_whitespace_and_comments(pos, end);
        parse_iterator const begin = pos;
        if (!skip_keyword_if_is(pos, end, "VIRTUAL"))
        {
            return std::nullopt;
        }

        ast2_virtual_specifier result;
        skip_whitespace_and_comments(pos, end);
        if (skip_symbol_if_is(pos, end, "("))
        {
            skip_whitespace_and_comments(pos, end);
            if (skip_symbol_if_is(pos, end, ")"))
            {
                throw syntax_compilation_error("VIRTUAL() requires at least one option");
            }

            while (true)
            {
                std::optional< std::string_view > option = skip_keyword_if_one_of(pos, end, {"OVERRIDE", "FINAL", "PURE"});
                if (!option.has_value())
                {
                    throw syntax_compilation_error("Expected OVERRIDE, FINAL, or PURE in VIRTUAL options");
                }
                if (*option == "OVERRIDE")
                {
                    if (result.is_override)
                    {
                        throw syntax_compilation_error("Duplicate OVERRIDE in VIRTUAL options");
                    }
                    result.is_override = true;
                }
                else if (*option == "FINAL")
                {
                    if (result.is_final)
                    {
                        throw syntax_compilation_error("Duplicate FINAL in VIRTUAL options");
                    }
                    result.is_final = true;
                }
                else
                {
                    if (result.is_pure)
                    {
                        throw syntax_compilation_error("Duplicate PURE in VIRTUAL options");
                    }
                    result.is_pure = true;
                }

                skip_whitespace_and_comments(pos, end);
                if (skip_symbol_if_is(pos, end, ")"))
                {
                    break;
                }
                if (!skip_symbol_if_is(pos, end, ","))
                {
                    throw syntax_compilation_error("Expected ',' or ')' in VIRTUAL options");
                }
                skip_whitespace_and_comments(pos, end);
            }
        }
        if (result.is_final && result.is_pure)
        {
            throw syntax_compilation_error("VIRTUAL FINAL and PURE cannot be combined");
        }
        result.location = ctx.get_location_optional(begin, pos);
        return result;
    }

    /** Parses a function declaration and its execution suffix. */
    inline std::optional< ast2_function_declaration > try_parse_function_declaration(parsing_context& ctx)
    {
        auto& pos = ctx.iter_pos;
        auto end = ctx.iter_end;
        auto begin = pos;

        std::optional< ast2_function_declaration > out;

        if (!skip_keyword_if_is(pos, end, "FUNCTION"))
        {
            return out;
        }
        out = ast2_function_declaration{};
        out->header.call_parameters = parse_function_args(ctx);

        bool has_this_parameter = false;
        bool has_execution_suffix = false;
        std::optional< function_code_align_statement > code_alignment;
        while (true)
        {
            if (try_parse_overload_priority(ctx, out->header.priority, out->header.weak_priority))
            {
                continue;
            }
            if (std::optional< ast2_function_parameter > this_parameter = try_parse_function_this_parameter(ctx); this_parameter.has_value())
            {
                if (has_this_parameter)
                {
                    throw syntax_compilation_error("A function cannot declare more than one THIS qualifier");
                }
                has_this_parameter = true;
                out->header.call_parameters.insert(out->header.call_parameters.begin(), std::move(*this_parameter));
                continue;
            }

            if (std::optional< ast2_virtual_specifier > virtual_specifier = try_parse_function_virtual_specifier(ctx); virtual_specifier.has_value())
            {
                if (out->header.virtual_specifier.has_value())
                {
                    throw syntax_compilation_error("A function cannot declare more than one VIRTUAL specifier");
                }
                if (out->header.is_nonvirtual)
                {
                    throw syntax_compilation_error("VIRTUAL and NONVIRTUAL cannot be combined");
                }
                out->header.virtual_specifier = std::move(*virtual_specifier);
                continue;
            }

            skip_whitespace_and_comments(pos, end);
            if (try_parse_function_code_alignment(ctx, code_alignment))
            {
                continue;
            }
            if (try_parse_function_execution_suffix(ctx, out->header, has_execution_suffix))
            {
                has_execution_suffix = true;
                continue;
            }
            if (skip_keyword_if_is(pos, end, "CANCELLABLE"))
            {
                if (out->header.cancellation_mode != coroutine_cancellation_mode::none)
                {
                    throw syntax_compilation_error("A coroutine cannot declare CANCELLABLE more than once");
                }
                out->header.cancellation_mode = parse_coroutine_cancellation_mode(ctx);
                continue;
            }
            if (skip_keyword_if_is(pos, end, "NOEXCEPT"))
            {
                if (out->header.is_noexcept || out->header.noexcept_if.has_value())
                {
                    throw syntax_compilation_error("A function cannot declare NOEXCEPT more than once");
                }
                out->header.is_noexcept = true;
                continue;
            }
            if (skip_keyword_if_is(pos, end, "NOEXCEPT_IF"))
            {
                if (out->header.is_noexcept || out->header.noexcept_if.has_value())
                {
                    throw syntax_compilation_error("A function cannot declare more than one exception specification");
                }
                skip_whitespace_and_comments(pos, end);
                if (!skip_symbol_if_is(pos, end, "("))
                {
                    throw syntax_compilation_error("Expected '(' after NOEXCEPT_IF");
                }
                out->header.noexcept_if = parse_expression(ctx);
                skip_whitespace_and_comments(pos, end);
                if (!skip_symbol_if_is(pos, end, ")"))
                {
                    throw syntax_compilation_error("Expected ')' after NOEXCEPT_IF expression");
                }
                continue;
            }
            if (skip_keyword_if_is(pos, end, "NONVIRTUAL"))
            {
                if (out->header.is_nonvirtual)
                {
                    throw syntax_compilation_error("A function cannot declare NONVIRTUAL more than once");
                }
                if (out->header.virtual_specifier.has_value())
                {
                    throw syntax_compilation_error("VIRTUAL and NONVIRTUAL cannot be combined");
                }
                out->header.is_nonvirtual = true;
                continue;
            }
            break;
        }

        skip_whitespace_and_comments(pos, end);
        if (out->header.virtual_specifier.has_value())
        {
            if (out->header.execution_kind == function_execution_kind::normal)
            {
                throw syntax_compilation_error("Virtual functions require SYNC or ASYNC with a concrete controller type");
            }
            if (out->header.execution_kind == function_execution_kind::coroutine &&
                (!out->header.controller_parameter.has_value() || is_template(out->header.controller_parameter->type)))
                throw syntax_compilation_error("A virtual ASYNC function requires a concrete controller type");
        }
        if (out->header.cancellation_mode != coroutine_cancellation_mode::none &&
            out->header.execution_kind == function_execution_kind::ordinary)
        {
            throw syntax_compilation_error("CANCELLABLE requires a function that accepts an execution controller");
        }
        if (std::any_of(out->header.call_parameters.begin(), out->header.call_parameters.end(),
                        [](ast2_function_parameter const& parameter)
                        { return parameter.api_name == "CONTROLLER" || parameter.name == "CONTROLLER"; }))
        {
            throw syntax_compilation_error("CONTROLLER is reserved for the implicit execution controller");
        }
        if (out->header.execution_kind != function_execution_kind::ordinary)
        {
            if (!out->header.controller_parameter.has_value())
            {
                out->header.controller_parameter = ast2_function_parameter{
                    .api_name = "CONTROLLER",
                    .type = ptrref_type{.target = auto_temploidic{.name = "__controller"}, .ptr_class = pointer_class::ref,
                        .qual = qualifier::auto_, .is_ibc = std::nullopt},
                    .is_omittable = out->header.execution_kind == function_execution_kind::normal,
                };
            }
        }

        if (skip_keyword_if_is(pos, end, "ENABLE_IF"))
        {
            skip_whitespace_and_comments(pos, end);
            if (!skip_symbol_if_is(pos, end, "("))
            {
                throw syntax_compilation_error("Expected '(' after ENABLE_IF");
            }
            skip_whitespace_and_comments(pos, end);
            out->header.enable_if = parse_expression(ctx);
            skip_whitespace_and_comments(pos, end);
            if (!skip_symbol_if_is(pos, end, ")"))
            {
                throw syntax_compilation_error("Expected ')' after ENABLE_IF expression");
            }
            skip_whitespace_and_comments(pos, end);
        }

        out->definition.return_type = try_parse_function_return_type(ctx);
        if (out->header.execution_kind == function_execution_kind::coroutine && !out->definition.return_type.has_value())
        {
            out->definition.return_type = void_type{};
        }
        out->definition.delegates = parse_function_delegates(ctx);
        if (out->header.virtual_specifier.has_value() && out->header.virtual_specifier->is_pure)
        {
            if (code_alignment.has_value())
            {
                throw syntax_compilation_error("HINT_CODE_ALIGN requires a function body");
            }
            if (!out->definition.delegates.empty())
            {
                throw syntax_compilation_error("A VIRTUAL(PURE) function cannot declare constructor delegates");
            }
            skip_whitespace_and_comments(pos, end);
            if (!skip_symbol_if_is(pos, end, ";"))
            {
                throw syntax_compilation_error("A VIRTUAL(PURE) function declaration must end with ';'");
            }
        }
        else
        {
            out->definition.body = parse_function_block(ctx);
            if (code_alignment.has_value())
            {
                function_block& body = out->definition.body;
                body.statements.insert(body.statements.begin(), std::move(*code_alignment));
            }
        }
        out->location = ctx.get_location_optional(begin, pos);
        return out;
    }

    inline std::optional< ast2_test > try_parse_test(parsing_context& ctx)
    {
        auto& pos = ctx.iter_pos;
        auto end = ctx.iter_end;
        auto begin = pos;

        std::optional< ast2_test > out;

        ast2_test_mode mode;
        if (skip_keyword_if_is(pos, end, "STATIC_TEST"))
        {
            mode = ast2_test_mode::static_only;
        }
        else if (skip_keyword_if_is(pos, end, "UNIT_TEST"))
        {
            mode = ast2_test_mode::unit_only;
        }
        else if (skip_keyword_if_is(pos, end, "DUAL_TEST"))
        {
            mode = ast2_test_mode::dual;
        }
        else
        {
            return out;
        }

        out = ast2_test{.mode = mode};

        skip_whitespace_and_comments(pos, end);
        if (skip_keyword_if_is(pos, end, "EXPECT_FAIL"))
        {
            if (mode != ast2_test_mode::static_only)
            {
                throw syntax_compilation_error("Only STATIC_TEST supports expectation modifiers");
            }
            out->expected_mode = static_test_expected_mode::expect_fail;
        }
        else if (skip_keyword_if_is(pos, end, "EXPECT_COMPILATION_FAILURE"))
        {
            if (mode != ast2_test_mode::static_only)
            {
                throw syntax_compilation_error("Only STATIC_TEST supports expectation modifiers");
            }
            out->expected_mode = static_test_expected_mode::expect_compilation_failure;
        }

        skip_whitespace_and_comments(pos, end);
        while (true)
        {
            skip_whitespace_and_comments(pos, end);
            if (skip_keyword_if_is(pos, end, "SKIP_TEST_IF"))
            {
                if (out->skip.has_value())
                {
                    throw syntax_compilation_error("Duplicate test execution tag: SKIP_TEST_IF");
                }
                skip_whitespace_and_comments(pos, end);
                if (!skip_symbol_if_is(pos, end, "("))
                {
                    throw syntax_compilation_error("Expected '(' after SKIP_TEST_IF");
                }
                skip_whitespace_and_comments(pos, end);
                ast2_test_skip skip;
                skip.condition = parse_expression(ctx);
                skip_whitespace_and_comments(pos, end);
                if (!skip_symbol_if_is(pos, end, ","))
                {
                    throw syntax_compilation_error("Expected ',' before SKIP_TEST_IF reason");
                }
                skip_whitespace_and_comments(pos, end);
                std::optional< std::string > reason = try_parse_string_literal(pos, end);
                if (!reason.has_value())
                {
                    throw syntax_compilation_error("Expected SKIP_TEST_IF reason string");
                }
                skip.reason = std::move(*reason);
                skip_whitespace_and_comments(pos, end);
                if (!skip_symbol_if_is(pos, end, ")"))
                {
                    throw syntax_compilation_error("Expected ')' after SKIP_TEST_IF reason");
                }
                out->skip = std::move(skip);
                continue;
            }
            std::optional< expression >* condition = nullptr;
            bool conditional = false;
            std::string tag_name;
            if (skip_keyword_if_is(pos, end, "KNOWN_BROKEN"))
            {
                condition = &out->known_broken;
                tag_name = "KNOWN_BROKEN";
            }
            else if (skip_keyword_if_is(pos, end, "KNOWN_BROKEN_IF"))
            {
                condition = &out->known_broken;
                tag_name = "KNOWN_BROKEN_IF";
                conditional = true;
            }
            else if (skip_keyword_if_is(pos, end, "KNOWN_FAILING"))
            {
                condition = &out->known_failing;
                tag_name = "KNOWN_FAILING";
            }
            else if (skip_keyword_if_is(pos, end, "KNOWN_FAILING_IF"))
            {
                condition = &out->known_failing;
                tag_name = "KNOWN_FAILING_IF";
                conditional = true;
            }
            else
            {
                break;
            }
            if (condition->has_value())
            {
                throw syntax_compilation_error("Duplicate test execution tag: " + tag_name);
            }
            if (!conditional)
            {
                *condition = expression_value_keyword{.keyword = "TRUE"};
                continue;
            }
            skip_whitespace_and_comments(pos, end);
            if (!skip_symbol_if_is(pos, end, "("))
            {
                throw syntax_compilation_error("Expected '(' after " + tag_name);
            }
            skip_whitespace_and_comments(pos, end);
            *condition = parse_expression(ctx);
            skip_whitespace_and_comments(pos, end);
            if (!skip_symbol_if_is(pos, end, ")"))
            {
                throw syntax_compilation_error("Expected ')' after " + tag_name + " condition");
            }
        }

        out->definition.body = parse_function_block(ctx);
        out->location = ctx.get_location_optional(begin, pos);
        return out;
    }

} // namespace quxlang::parsers

#endif // TRY_PARSE_FUNCTION_DECLARATION_HPP
