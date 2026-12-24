// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com

#include <quxlang/data/compilation_result.hpp>
#include <quxlang/queries/specs/ensig_initialize_spec.hpp>

#include <quxlang/data/temploid_instanciation_parameter_set.hpp>
#include <quxlang/macros.hpp>
#include <quxlang/manipulators/typeutils.hpp>

#include <algorithm>
#include <limits>

rpnx::querygraph::coroutine< quxlang::ensig_initialize_spec > quxlang::ensig_initialize_impl(ensig_initialization input)
{
    auto const& ensig = input.ensig;
    auto const& preargs = input.params;

    // Reference construction must not bypass qualification matching by copying
    // the referent into a temporary through a materializing constructor.
    if (is_ref(input.type_of_this) && ensig.interface.named.contains("OTHER") && preargs.named.contains("OTHER"))
    {
        type_symbol const& source = parameter_instantiation_type(preargs.named.at("OTHER"));
        if (is_ref(source) && source.as< ptrref_type >().is_ibc != input.type_of_this.as< ptrref_type >().is_ibc)
        {
            co_return std::nullopt;
        }
    }

    auto positional_pack_index = [](intertype const& interface) -> std::optional< std::size_t >
    {
        std::optional< std::size_t > result;
        for (std::size_t i = 0; i < interface.positional.size(); i++)
        {
            if (!interface.positional.at(i).is_pack)
            {
                if (result.has_value())
                {
                    throw quxlang::semantic_compilation_error("A positional parameter cannot follow a positional variadic pack");
                }
                continue;
            }
            if (result.has_value())
            {
                throw quxlang::semantic_compilation_error("Only one positional variadic pack is supported");
            }
            result = i;
        }
        return result;
    };

    auto positional_formal_for = [](intertype const& interface, std::optional< std::size_t > pack_index, std::size_t argument_index) -> argif const&
    {
        if (pack_index.has_value() && argument_index >= *pack_index)
        {
            return interface.positional.at(*pack_index);
        }
        return interface.positional.at(argument_index);
    };

    auto merge_pseudotype_matches = [](temploid_instanciation_parameter_set& merged, pseudotype_match_result const& matches) -> bool
    {
        for (auto const& [name, type] : matches.matches)
        {
            auto const existing = merged.parameter_map.find(name);
            if (existing != merged.parameter_map.end())
            {
                if (existing->second != type)
                {
                    return false;
                }
                continue;
            }
            merged.parameter_map[name] = type;
        }
        return true;
    };

    auto parse_array_count = [](expression const& expr) -> std::optional< std::size_t >
    {
        if (!expr.template type_is< expression_numeric_literal >())
        {
            return std::nullopt;
        }

        std::size_t result = 0;
        auto const& value = expr.template get_as< expression_numeric_literal >().value;
        for (char ch : value)
        {
            if (ch < '0' || ch > '9')
            {
                return std::nullopt;
            }
            std::size_t const digit = static_cast< std::size_t >(ch - '0');
            if (result > (std::numeric_limits< std::size_t >::max() - digit) / 10)
            {
                return std::nullopt;
            }
            result = result * 10 + digit;
        }
        return result;
    };

    auto array_positional_constructor_count = [&](intertype const& interface) -> std::optional< std::size_t >
    {
        if (interface.positional.size() != 1 || !interface.positional.front().is_pack)
        {
            return std::nullopt;
        }
        auto const this_it = interface.named.find("THIS");
        if (this_it == interface.named.end())
        {
            return std::nullopt;
        }
        auto const& this_type = this_it->second.type;
        if (!this_type.template type_is< nvalue_slot >())
        {
            return std::nullopt;
        }
        type_symbol const& declared_target = this_type.template get_as< nvalue_slot >().target;
        type_symbol const& target = typeis< thistype >(declared_target) ? input.type_of_this : declared_target;
        if (!target.template type_is< array_type >())
        {
            return std::nullopt;
        }
        return parse_array_count(target.template get_as< array_type >().element_count);
    };

    auto const pack_index = positional_pack_index(ensig.interface);
    auto const fixed_positional_count = pack_index.value_or(ensig.interface.positional.size());
    auto const array_positional_count = array_positional_constructor_count(ensig.interface);
    if (array_positional_count.has_value() && preargs.positional.size() != *array_positional_count)
    {
        co_return std::nullopt;
    }
    if (!pack_index.has_value() && preargs.positional.size() > fixed_positional_count)
    {
        if constexpr (QUXLANG_DEBUG_MESSAGES_ENABLED)
        {
            co_yield rpnx::querygraph::debug_message("Positional size mismatch: {} vs {}", to_string(ensig.interface), to_string(preargs));
        }
        co_return std::nullopt;
    }

    instatype result;
    temploid_instanciation_parameter_set deduced_templates;

    auto substitute_formal_this_type = [&](auto&& self, type_symbol& type) -> void
    {
        if (typeis< thistype >(type))
        {
            type = input.type_of_this;
        }
        else if (typeis< ptrref_type >(type))
        {
            self(self, as< ptrref_type >(type).target);
        }
        else if (typeis< nvalue_slot >(type))
        {
            self(self, as< nvalue_slot >(type).target);
        }
        else if (typeis< dvalue_slot >(type))
        {
            self(self, as< dvalue_slot >(type).target);
        }
        else if (typeis< attached_type_reference >(type))
        {
            auto& attached = as< attached_type_reference >(type);
            self(self, attached.carrying_type);
            self(self, attached.attached_symbol);
        }
        else if (typeis< array_type >(type))
        {
            self(self, as< array_type >(type).element_type);
        }
        else if (typeis< procedure_type >(type))
        {
            auto& signature = as< procedure_type >(type).signature;
            for (auto& parameter : signature.params.positional)
            {
                self(self, parameter);
            }
            for (auto& [name, parameter] : signature.params.named)
            {
                self(self, parameter);
            }
            if (signature.return_type)
            {
                self(self, *signature.return_type);
            }
        }
    };

    auto co_initialize_parameter =
        [&](std::optional< std::string > const& formal_name, argif const& formal, parameter_instantiation const& actual)
        -> rpnx::querygraph::coroutine< ensig_initialize_spec >::cosubroutine< std::optional< parameter_instantiation > >
    {
        auto const actual_is_value = actual.template type_is< parameter_value_instantiation >();
        bool const requires_static_value = formal.template_parameter.has_value() && *formal.template_parameter == template_parameter_kind::value;
        if (requires_static_value != actual_is_value)
        {
            co_return std::nullopt;
        }

        type_symbol formal_type = formal.type;
        if (!typeis< void_type >(input.type_of_this))
        {
            substitute_formal_this_type(substitute_formal_this_type, formal_type);
        }

        type_symbol actual_type = parameter_instantiation_type(actual);
        if (is_omitted_argument_type(actual_type))
        {
            if (formal.is_omittable) co_return actual;
            co_return std::nullopt;
        }
        bool actual_pack = actual_type.type_is< composite_type >() && actual_type.get_as< composite_type >().is_pack_schema;
        bool named_pack = formal_name.has_value() && formal.is_pack;
        if (!formal.template_parameter.has_value() && named_pack != actual_pack) co_return std::nullopt;
        if (formal.is_execution_controller)
        {
            if (!is_ref(formal_type)) actual_type = remove_ref(std::move(actual_type));
            else if (!is_ref(actual_type)) actual_type = make_mref(std::move(actual_type));
        }
        if (formal.template_parameter.has_value())
        {
            if (*formal.template_parameter == template_parameter_kind::class_ && is_ref(actual_type))
            {
                co_return std::nullopt;
            }
        }
        else
        {
            bool const binds_complete_type = typeis< type_temploidic >(formal_type) || typeis< thistype >(formal_type);
            if (binds_complete_type || is_ref(actual_type) == is_ref(formal_type))
            {
                auto const& direct_match = co_await rpnx::querygraph::request< pseudotype_match_query >(pseudotype_match_input{
                    .pseudotype = formal_type,
                    .type = actual_type,
                });
                if (direct_match)
                {
                    if (!merge_pseudotype_matches(deduced_templates, *direct_match))
                    {
                        co_return std::nullopt;
                    }
                    co_return make_type_instantiation(std::move(actual_type));
                }
            }
            if (input.adaptations == allowed_adaptations::none)
            {
                co_return std::nullopt;
            }
            auto const& adapted = co_await rpnx::querygraph::request< ensig_argument_initialize_query >(argument_init_input{
                .from = std::move(actual_type),
                .to = formal_type,
                .adaptations = input.adaptations,
            });
            if (!adapted)
            {
                co_return std::nullopt;
            }
            actual_type = *adapted;
        }

        auto const& match_results = co_await rpnx::querygraph::request< pseudotype_match_query >(pseudotype_match_input{
            .pseudotype = std::move(formal_type),
            .type = actual_type,
        });
        if (!match_results || !merge_pseudotype_matches(deduced_templates, *match_results))
        {
            co_return std::nullopt;
        }

        if (actual_is_value)
        {
            co_return parameter_value_instantiation{
                .type = std::move(actual_type),
                .value = as< parameter_value_instantiation >(actual).value,
            };
        }
        co_return make_type_instantiation(std::move(actual_type));
    };

    auto co_defaulted_parameter =
        [&](argif const& formal) -> rpnx::querygraph::coroutine< ensig_initialize_spec >::cosubroutine< parameter_instantiation >
    {
        bool const requires_static_value = formal.template_parameter.has_value() && *formal.template_parameter == template_parameter_kind::value;
        if (requires_static_value)
        {
            throw quxlang::semantic_compilation_error("Defaulted static-value parameters are not supported");
        }
        type_symbol formal_type = formal.type;
        if (!typeis< void_type >(input.type_of_this))
        {
            substitute_formal_this_type(substitute_formal_this_type, formal_type);
        }
        if (formal.is_execution_controller && is_ref(formal_type))
        {
            auto& controller = formal_type.as< ptrref_type >();
            if (controller.qual == qualifier::auto_) controller.qual = qualifier::mut;
            if (!controller.is_ibc.has_value()) controller.is_ibc = false;
        }
        co_return make_type_instantiation(std::move(formal_type));
    };

    for (auto const& [name, argument] : preargs.named)
    {
        auto it = ensig.interface.named.find(name);
        if (it == ensig.interface.named.end())
        {
            if (!ensig.interface.accepts_named_rest || name == "RETURN" || name == "THIS" || name == "CONTROLLER")
            {
                co_return std::nullopt;
            }
            result.named[name] = argument;
            continue;
        }

        auto initialized = co_await co_initialize_parameter(name, it->second, argument);
        if (!initialized.has_value())
        {
            co_return std::nullopt;
        }
        result.named[name] = std::move(*initialized);
    }

    for (auto const& [name, formal] : ensig.interface.named)
    {
        if (result.named.contains(name))
        {
            continue;
        }
        if (formal.is_omittable)
        {
            if (!formal.is_execution_controller)
                result.named[name] = make_type_instantiation(builtin_symbol{"__OMITTED"});
            continue;
        }
        if (!formal.is_defaulted || (formal.is_execution_controller && input.lookup_kind == function_lookup_kind::invocation))
        {
            co_return std::nullopt;
        }
        result.named[name] = co_await co_defaulted_parameter(formal);
    }

    result.positional.reserve(std::max(preargs.positional.size(), fixed_positional_count));
    for (std::size_t i = 0; i < preargs.positional.size(); i++)
    {
        auto const& formal = positional_formal_for(ensig.interface, pack_index, i);
        auto initialized = co_await co_initialize_parameter(std::nullopt, formal, preargs.positional.at(i));
        if (!initialized.has_value())
        {
            co_return std::nullopt;
        }
        result.positional.push_back(std::move(*initialized));
    }

    for (std::size_t i = preargs.positional.size(); i < fixed_positional_count; i++)
    {
        auto const& formal = ensig.interface.positional.at(i);
        if (formal.is_omittable)
        {
            result.positional.push_back(make_type_instantiation(builtin_symbol{"__OMITTED"}));
        }
        else if (formal.is_defaulted && !pack_index.has_value())
        {
            result.positional.push_back(co_await co_defaulted_parameter(formal));
        }
        else
        {
            co_return std::nullopt;
        }
    }

    if constexpr (QUXLANG_DEBUG_MESSAGES_ENABLED)
    {
        co_yield rpnx::querygraph::debug_message("Ensig init with {} with {} yields {}", to_string(input.ensig.interface), to_string(input.params), to_string(result));
    }

    co_return result;
}
