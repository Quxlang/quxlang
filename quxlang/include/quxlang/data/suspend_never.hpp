// Copyright 2026 Ryan P. Nicholl, rnicholl@protonmail.com
#pragma once

#include <quxlang/manipulators/typeutils.hpp>

namespace quxlang
{
    /** Returns the payload type of a builtin immediate result specialization. */
    inline auto suspend_never_result_type(type_symbol const& type) -> std::optional< type_symbol >
    {
        instanciation_reference const* instance = type.cast_ptr< instanciation_reference >();
        if (instance == nullptr || instance->temploid.templexoid != type_symbol(builtin_symbol{"SUSPEND_NEVER"})) return std::nullopt;
        return parameter_instantiation_type(instance->params.named.at("T"));
    }
}
