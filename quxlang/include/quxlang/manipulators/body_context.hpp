// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com
#ifndef QUXLANG_MANIPULATORS_BODY_CONTEXT_HEADER_GUARD
#define QUXLANG_MANIPULATORS_BODY_CONTEXT_HEADER_GUARD
#include <quxlang/macros.hpp>

#include <quxlang/queries/published_name_info.hpp>
#include <quxlang/manipulators/typeutils.hpp>
#include <rpnx/querygraph/querygraph.hpp>
#include <quxlang/manipulators/body_symbols.hpp>
#include <utility>

namespace quxlang
{
    /// Searches one procedure and leaves the context at the matching body or its enclosing procedure.
    template < typename Coroutine >
    QUXLANG_WORKAROUND_MSVC_NOINLINE auto co_find_in_procedure_body(type_symbol& context, std::uint64_t number, std::string const& name)
        -> typename Coroutine::template cosubroutine< published_name const* >
    {
        vm_procedure3_query::input_type owner(std::move(as< instanciation_reference >(as< submember >(context).of)));
        for (;;)
        {
            auto const& publication = co_await rpnx::querygraph::subquery_request< published_name_info >(owner, number);
            auto found = publication.names.find(name);
            if (found != publication.names.end())
            {
                context = body_symbol(std::move(owner.edit()), number);
                co_return &found->second;
            }
            if (!publication.parent)
            {
                context = std::move(owner.edit());
                co_return nullptr;
            }
            number = *publication.parent;
        }
    }

    /// Visits each publication once, starting with the innermost scope.
    template < typename Coroutine, typename Visitor >
    QUXLANG_WORKAROUND_MSVC_NOINLINE auto co_visit_body_publications(type_symbol context, Visitor visit) -> typename Coroutine::template cosubroutine< void >
    {
        std::optional< type_symbol > current = std::move(context);
        while (current)
        {
            auto number = body_number(*current);
            if (!number)
            {
                current = type_parent(*current);
                continue;
            }
            vm_procedure3_query::input_type owner(std::move(as< instanciation_reference >(as< submember >(*current).of)));
            do
            {
                auto const& publication = co_await rpnx::querygraph::subquery_request< published_name_info >(owner, *number);
                if (!visit(publication.names))
                {
                    co_return;
                }
                number = publication.parent;
            } while (number);
            current = owner.get().temploid;
        }
    }

    /// The memoized VM procedure retains the immutable declaration throughout dependent queries.
    template < typename Coroutine >
    QUXLANG_WORKAROUND_MSVC_NOINLINE auto co_find_body_name(type_symbol context, std::string const& name) -> typename Coroutine::template cosubroutine< published_name const* >
    {
        published_name const* result = nullptr;
        co_await co_visit_body_publications< Coroutine >(std::move(context), [&](auto const& names)
        {
            auto found = names.find(name);
            if (found == names.end())
            {
                return true;
            }
            result = &found->second;
            return false;
        });
        co_return result;
    }

    /// Reads one already-resolved declaration from its publication.
    template < typename Coroutine >
    QUXLANG_WORKAROUND_MSVC_NOINLINE auto co_read_body_name(submember const& symbol) -> typename Coroutine::template cosubroutine< published_name const* >
    {
        auto const& publication = co_await rpnx::querygraph::subquery_request< published_name_info >(
            as< instanciation_reference >(as< submember >(symbol.of).of), body_number(symbol.of).value());
        co_return &publication.names.at(symbol.name);
    }

    /// Locates an object's publication without copying its value during a scope search.
    inline auto find_published_static_object(published_name const& name) -> publish_static_var const*
    {
        if (typeis< publish_static_var >(name))
        {
            return &as< publish_static_var >(name);
        }
        if (typeis< publish_static >(name))
        {
            const auto& binding = as< publish_static >(name).binding;
            if (typeis< publish_static_var >(binding))
            {
                return &as< publish_static_var >(binding);
            }
        }
        return nullptr;
    }

    /// Resolves an object's latest value by storage identity, including shadowed pointer targets.
    template < typename Coroutine >
    QUXLANG_WORKAROUND_MSVC_NOINLINE auto co_find_body_static(type_symbol context, static_local_ref const& symbol) -> typename Coroutine::template cosubroutine< constexpr_static const* >
    {
        constexpr_static const* result = nullptr;
        co_await co_visit_body_publications< Coroutine >(std::move(context), [&](auto const& names)
        {
            for (auto const& [name, declaration] : names)
            {
                auto const* object = find_published_static_object(declaration);
                if (object && object->symbol == symbol)
                {
                    result = &object->object;
                    return false;
                }
            }
            return true;
        });
        if (!result)
        {
            throw semantic_compilation_error("Static object is unavailable: " + symbol.name);
        }
        co_return result;
    }
} // namespace quxlang
#endif
