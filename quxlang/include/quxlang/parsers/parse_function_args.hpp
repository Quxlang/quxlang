// Copyright 2023-2025 Ryan P. Nicholl, rnicholl@protonmail.com

#ifndef QUXLANG_PARSERS_PARSE_FUNCTION_ARGS_HEADER_GUARD
#define QUXLANG_PARSERS_PARSE_FUNCTION_ARGS_HEADER_GUARD

#include "quxlang/data/compilation_result.hpp"
#include <quxlang/ast2/ast2_entity.hpp>
#include <quxlang/data/basic_types.hpp>
#include <quxlang/macros.hpp>
#include <quxlang/manipulators/typeutils.hpp>
#include <quxlang/parsers/function.hpp>
#include <quxlang/parsers/keyword.hpp>
#include <quxlang/parsers/parse_whitespace_and_comments.hpp>
#include <quxlang/parsers/try_parse_type_symbol.hpp>

namespace quxlang::parsers
{
    inline expression parse_expression(parsing_context& ctx);

    namespace detail
    {
        inline ast2_function_parameter parse_function_parameter(parsing_context& ctx, bool& seen_positional_pack)
        {
            auto& pos = ctx.iter_pos;
            auto end = ctx.iter_end;
            auto begin = pos;

            QUXLANG_DEBUG_NAMED_VALUE(remaining, std::string(pos, end));
            ast2_function_parameter arg;
            if (skip_symbol_if_is(pos, end, "@") && skip_keyword_if_is(pos, end, "KWARGS"))
            {
                arg.is_named_rest = true;
                arg.name = "KWARGS";
                if (skip_symbol_if_is(pos, end, ":"))
                {
                    arg.name = parse_identifier(pos, end);
                    if (arg.name->empty())
                    {
                        throw syntax_compilation_error("Expected KWARGS local alias");
                    }
                }
                skip_whitespace_and_comments(pos, end);
                if (!skip_symbol_if_is(pos, end, "..."))
                {
                    throw syntax_compilation_error("Expected '...' after KWARGS");
                }
                arg.location = ctx.get_location_optional(begin, pos);
                return arg;
            }
            pos = begin;
            if (skip_symbol_if_is(pos, end, "@..."))
            {
                throw syntax_compilation_error("Named variadic packs are not supported");
            }
            else if (skip_symbol_if_is(pos, end, "@"))
            {
                arg.api_name = parse_argument_name(pos, end);
                if (arg.api_name->empty())
                {
                    throw syntax_compilation_error("Expected identifier after '@' ");
                }

                if (skip_symbol_if_is(pos, end, ":"))
                {
                    arg.name = parse_identifier(pos, end);
                }

                if (!skip_whitespace(pos, end))
                {
                    throw syntax_compilation_error("Expected whitespace after external parameter name");
                }
            }
            else if (skip_symbol_if_is(pos, end, "%..."))
            {
                arg.is_pack = true;
                if (seen_positional_pack)
                {
                    throw syntax_compilation_error("Only one positional variadic pack is allowed");
                }
                seen_positional_pack = true;
                if (!skip_keyword_if_is(pos, end, "IGNORED"))
                {
                    arg.name = parse_identifier(pos, end);
                    if (arg.name->empty())
                    {
                        throw syntax_compilation_error("Expected identifier after '%...', use '%...IGNORED' to accept a variadic pack without a name");
                    }
                }
            }
            else if (skip_symbol_if_is(pos, end, "%"))
            {
                if (seen_positional_pack)
                {
                    throw syntax_compilation_error("A positional parameter cannot follow a positional variadic pack");
                }
                if (!skip_keyword_if_is(pos, end, "IGNORED"))
                {
                    arg.name = parse_identifier(pos, end);
                    if (arg.name->empty())
                    {
                        throw syntax_compilation_error("Expected identifier after '%', use '%IGNORED' to accept an argument without a name");
                    }
                }
            }
            else
            {
                throw syntax_compilation_error("Expected positional '%' or named '@' argument");
            }

            skip_whitespace_and_comments(pos, end);

            QUXLANG_DEBUG_NAMED_VALUE(remaining_after_name, std::string(pos, end));
            if (arg.api_name.has_value() && skip_symbol_if_is(pos, end, "..."))
            {
                arg.is_pack = true;
                arg.type = type_temploidic{};
            }
            else arg.type = parse_type_symbol(ctx);

            skip_whitespace_and_comments(pos, end);
            if (skip_keyword_if_is(pos, end, "DEFAULT"))
            {
                skip_whitespace_and_comments(pos, end);
                if (!skip_symbol_if_is(pos, end, "("))
                {
                    throw syntax_compilation_error("Expected '(' after DEFAULT");
                }

                arg.default_expr = parse_expression(ctx);

                skip_whitespace_and_comments(pos, end);
                if (!skip_symbol_if_is(pos, end, ")"))
                {
                    throw syntax_compilation_error("Expected ')' after default parameter expression");
                }
            }
            skip_whitespace_and_comments(pos, end);
            if (skip_keyword_if_is(pos, end, "OMITTABLE"))
            {
                if (arg.is_pack || arg.default_expr.has_value())
                {
                    throw syntax_compilation_error("OMITTABLE cannot be used with a pack or DEFAULT");
                }
                arg.is_omittable = true;
            }
            arg.location = ctx.get_location_optional(begin, pos);
            return arg;
        }

    } // namespace detail

    inline std::vector< ast2_function_parameter > parse_function_parameters(parsing_context& ctx)
    {
        auto& pos = ctx.iter_pos;
        auto end = ctx.iter_end;
        std::vector< ast2_function_parameter > result;
        bool seen_positional_pack = false;
        bool seen_omittable_positional = false;

        if (!skip_symbol_if_is(pos, end, "("))
        {
            throw syntax_compilation_error("Expected '('");
        }

        skip_whitespace_and_comments(pos, end);
        if (skip_symbol_if_is(pos, end, ")"))
        {
            return result;
        }

        while (true)
        {
            skip_whitespace_and_comments(pos, end);
            auto parameter = detail::parse_function_parameter(ctx, seen_positional_pack);
            if (!parameter.api_name.has_value() && !parameter.is_named_rest && !parameter.is_pack)
            {
                if (seen_omittable_positional && !parameter.is_omittable)
                {
                    throw syntax_compilation_error("Only trailing positional parameters may be OMITTABLE");
                }
                seen_omittable_positional = parameter.is_omittable;
            }
            result.push_back(std::move(parameter));
            skip_whitespace_and_comments(pos, end);
            if (skip_symbol_if_is(pos, end, ")"))
            {
                return result;
            }
            if (result.back().is_named_rest)
            {
                throw syntax_compilation_error("KWARGS must be the final parameter");
            }
            if (!skip_symbol_if_is(pos, end, ","))
            {
                throw syntax_compilation_error("Expected ',' or ')'");
            }
        }
    }

    inline std::vector< ast2_function_parameter > parse_function_args(parsing_context& ctx)
    {
        return parse_function_parameters(ctx);
    }

    /** Parses the execution suffix shared by function and interface declarations. */
    inline auto try_parse_function_execution_suffix(parsing_context& ctx, ast2_function_header& header, bool has_execution_suffix,
        bool concrete_interface = false) -> bool
    {
        auto& pos = ctx.iter_pos;
        auto const end = ctx.iter_end;
        skip_whitespace_and_comments(pos, end);
        auto execution = skip_keyword_if_one_of(pos, end, {"SYNC", "ASYNC", "AUTOASYNC"});
        if (!execution.has_value()) return false;
        if (has_execution_suffix)
        {
            throw syntax_compilation_error("A function cannot declare more than one execution suffix");
        }
        if (*execution == "AUTOASYNC")
        {
            if (concrete_interface)
                throw syntax_compilation_error("Interface and generic functions require SYNC or ASYNC with a concrete controller type");
            header.execution_kind = function_execution_kind::normal;
            return true;
        }
        if (*execution == "SYNC")
        {
            header.execution_kind = function_execution_kind::ordinary;
            return true;
        }

        header.execution_kind = function_execution_kind::coroutine;
        skip_whitespace_and_comments(pos, end);
        if (!skip_symbol_if_is(pos, end, "("))
        {
            if (concrete_interface)
                throw syntax_compilation_error("An ASYNC interface or generic function requires a concrete controller type");
            return true;
        }
        type_symbol controller = parse_type_symbol(ctx);
        skip_whitespace_and_comments(pos, end);
        bool const postfix_reference = skip_symbol_if_is(pos, end, "&");
        skip_whitespace_and_comments(pos, end);
        if (!skip_symbol_if_is(pos, end, ")"))
        {
            throw syntax_compilation_error("Expected ')' after ASYNC controller type");
        }

        if (controller.type_is< ptrref_type >() && controller.as< ptrref_type >().ptr_class == pointer_class::ref)
        {
            if (postfix_reference)
                throw syntax_compilation_error("An ASYNC controller cannot use both prefix and postfix reference syntax");
        }
        else if (postfix_reference)
        {
            controller = ptrref_type{.target = std::move(controller), .ptr_class = pointer_class::ref, .qual = qualifier::mut};
        }
        if (concrete_interface && is_template(controller))
            throw syntax_compilation_error("An ASYNC interface or generic function requires a concrete controller type");
        header.controller_parameter = ast2_function_parameter{.api_name = "CONTROLLER", .type = std::move(controller)};
        return true;
    }

    /** Parses a function qualifier shorthand as an explicit named THIS reference parameter targeting THISTYPE. */
    inline std::optional< ast2_function_parameter > try_parse_function_this_parameter(parsing_context& ctx)
    {
        auto& pos = ctx.iter_pos;
        auto end = ctx.iter_end;

        skip_whitespace_and_comments(pos, end);
        auto begin = pos;
        std::optional< std::string_view > keyword = skip_keyword_if_one_of(pos, end, {"MUT", "CONST", "WRITE", "TEMP"});
        if (!keyword.has_value())
        {
            return std::nullopt;
        }

        qualifier this_qualifier;
        if (*keyword == "MUT")
        {
            this_qualifier = qualifier::mut;
        }
        else if (*keyword == "CONST")
        {
            this_qualifier = qualifier::constant;
        }
        else if (*keyword == "WRITE")
        {
            this_qualifier = qualifier::write;
        }
        else if (*keyword == "TEMP")
        {
            this_qualifier = qualifier::temp;
        }
        else
        {
            throw syntax_compilation_error("unreachable");
        }

        ast2_function_parameter parameter{
            .api_name = "THIS",
            .type = ptrref_type{
                .target = thistype{},
                .ptr_class = pointer_class::ref,
                .qual = this_qualifier,
            },
        };
        parameter.location = ctx.get_location_optional(begin, pos);
        return parameter;
    }

} // namespace quxlang::parsers

#endif // PARSE_FUNCTION_ARGS_HPP
