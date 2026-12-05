// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com
#ifndef QUXLANG_MANIPULATORS_TEMPLATE_SELECTION_HEADER_GUARD
#define QUXLANG_MANIPULATORS_TEMPLATE_SELECTION_HEADER_GUARD

#include <quxlang/data/compilation_result.hpp>
#include <quxlang/macros.hpp>
#include <quxlang/queries/symboid.hpp>
#include <quxlang/queries/symbol_type.hpp>
#include <quxlang/queries/templex_builtins.hpp>
#include <quxlang/queries/temploid_formal_ensig.hpp>
#include <rpnx/querygraph/querygraph.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace quxlang
{
    /**
     * Selects the highest-priority template instance produced by the supplied candidate initializer.
     * The initializer resolves arguments and applies each candidate's constraints. Equal priority and weak priority are ambiguous.
     */
    template < typename Coroutine, typename InitializeCandidate >
    QUXLANG_WORKAROUND_MSVC_NOINLINE auto co_select_template_instance(type_symbol initializee, std::size_t positional_count, std::size_t named_count, InitializeCandidate initialize_candidate)
        -> typename Coroutine::template cosubroutine< std::optional< instanciation_reference > >
    {
        std::optional< temploid_reference > explicit_selection;
        symbol_kind kind = co_await rpnx::querygraph::request< symbol_type_query >(initializee);
        if (typeis< temploid_reference >(initializee))
        {
            if (kind != symbol_kind::template_) throw compiler_bug("Template selection received a non-template overload");
            explicit_selection = as< temploid_reference >(initializee);
            initializee = explicit_selection->templexoid;
        }
        else if (kind != symbol_kind::templex) co_return std::nullopt;

        std::optional< instanciation_reference > selected;
        std::optional< std::pair< std::int64_t, std::int64_t > > selected_priority;
        bool ambiguous = false;
        auto consider_candidate = [&](std::size_t index, std::size_t count, declared_parameters const& declaration)
            -> typename Coroutine::template cosubroutine< void >
        {
            if (explicit_selection.has_value())
            {
                if (!explicit_selection->overload_id.has_value() && count != 1) co_return;
                if (explicit_selection->overload_id.value_or(0) != index) co_return;
            }
            if (positional_count != declaration.positional.size() || named_count != declaration.named.size()) co_return;
            temploid_reference candidate = explicit_selection.value_or(temploid_reference{.templexoid = initializee, .overload_id = static_cast< std::uint64_t >(index)});
            std::optional< temploid_ensig > formal = co_await rpnx::querygraph::request< temploid_formal_ensig_query >(candidate);
            if (!formal.has_value()) throw compiler_bug("Template candidate has no formal signature");
            std::optional< instanciation_reference > instance = co_await initialize_candidate(candidate, *formal, declaration);
            if (!instance.has_value()) co_return;
            std::pair< std::int64_t, std::int64_t > priority{formal->priority.value_or(0), formal->weak_priority.value_or(0)};
            if (!selected_priority.has_value() || priority > *selected_priority)
            {
                selected = std::move(instance);
                selected_priority = priority;
                ambiguous = false;
            }
            else if (priority == *selected_priority) ambiguous = true;
        };

        std::vector< builtin_template_info > builtins = co_await rpnx::querygraph::request< templex_builtins_query >(initializee);
        if (!builtins.empty())
        {
            for (std::size_t index = 0; index < builtins.size(); ++index)
                co_await consider_candidate(index, builtins.size(), builtins.at(index).template_args);
        }
        else
        {
            ast2_symboid const& symbol = co_await rpnx::querygraph::request< symboid_query >(initializee);
            if (!typeis< ast2_templex >(symbol)) throw compiler_bug("Templex symbol did not resolve to a template declaration");
            ast2_templex const& templex = as< ast2_templex >(symbol);
            for (std::size_t index = 0; index < templex.templates.size(); ++index)
                co_await consider_candidate(index, templex.templates.size(), templex.templates.at(index).m_template_args);
        }
        if (ambiguous) throw semantic_compilation_error("Ambiguous template instanciation");
        co_return selected;
    }
}

#endif // QUXLANG_MANIPULATORS_TEMPLATE_SELECTION_HEADER_GUARD
