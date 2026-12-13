/**
 * @file cupidc_bindings.h
 * @brief Declare how CupidC exposes kernel functions to programs.
 *
 * Each registration starts with a pointer of the native function type.
 * The macros copy its 32-bit address and stop at the first failed binding.
 * Only the two kernel binding modules use these helpers.
 */

#ifndef CUPIDC_BINDINGS_H
#define CUPIDC_BINDINGS_H

#include "cupidc.h"
#include "string.h"

int cc_register_desktop_bindings(cc_state_t *cc);
int cc_bind_typed(cc_state_t *cc, const char *name, uint32_t address,
                  int count, cc_type_t result, int variadic, const cc_type_t *params);

/* The legacy path publishes only a result and an advisory parameter count.
 * Keep it for declarations whose full ABI has not been reviewed. */
#define BIND_LEGACY_RESULT(name_str, func_ptr, nparams, ret_type)                                  \
    do {                                                                                           \
        uint32_t binding_address;                                                                  \
        memcpy(&binding_address, &(func_ptr), sizeof(binding_address));                            \
        if (!cc_register_kernel_binding_legacy(cc, (name_str), binding_address, (nparams),         \
                                               (ret_type)))                                        \
            return 0;                                                                              \
    } while (0)
#define BIND_LEGACY_VOID(name_str, func_ptr, nparams)                                              \
    BIND_LEGACY_RESULT((name_str), (func_ptr), (nparams), TYPE_VOID)

/* Existing unreviewed registrations keep their short spelling while routing
 * through the explicitly named legacy result-only seam above. */
#define BIND_T(name_str, func_ptr, nparams, ret_type)                                              \
    BIND_LEGACY_RESULT((name_str), (func_ptr), (nparams), (ret_type))
#define BIND(name_str, func_ptr, nparams) BIND_LEGACY_VOID((name_str), (func_ptr), (nparams))

#define BIND_SIGNATURE(name_str, func_ptr, nparams, ret_type, variadic, ...)                       \
    do {                                                                                           \
        cc_type_t binding_parameter_types[] = {__VA_ARGS__};                                       \
        uint32_t binding_address;                                                                  \
        memcpy(&binding_address, &(func_ptr), sizeof(binding_address));                            \
        if (!cc_bind_typed(cc, (name_str), binding_address, (nparams), (ret_type),                 \
                           (variadic), binding_parameter_types))                                   \
            return 0;                                                                              \
    } while (0)
#define BIND_FIXED(name_str, func_ptr, nparams, ret_type, ...)                                     \
    BIND_SIGNATURE((name_str), (func_ptr), (nparams), (ret_type), 0, __VA_ARGS__)
#define BIND_VARIADIC(name_str, func_ptr, nparams, ret_type, ...)                                  \
    BIND_SIGNATURE((name_str), (func_ptr), (nparams), (ret_type), 1, __VA_ARGS__)
#define BIND_RETAINED(name_str, func_ptr, nparams, ret_type, signature)                            \
    do {                                                                                           \
        uint32_t binding_address;                                                                  \
        memcpy(&binding_address, &(func_ptr), sizeof(binding_address));                            \
        if (!cc_register_kernel_binding(cc, (name_str), binding_address, &(signature)))            \
            return 0;                                                                              \
    } while (0)

#endif
