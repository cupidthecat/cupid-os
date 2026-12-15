/**
 * @file cupidc_symbols.cc
 * @brief Manage symbol lookup, binding signatures and parser rollback.
 *
 * A transaction saves the first change to each symbol. A failed parse restores
 * those values and discards new definitions.
 */

#include "cupidc_callbacks.h"
#include "cupidc_types.h"
#include "cupidc_values.h"
#include "string.h"

/* Symbol Table */

/* A complete-source parse may reuse function and kernel-binding symbols from
 * an earlier successful unit. Keep their original values in the unused tail
 * of the existing symbol arena until the source commits. They stay outside
 * sym_count, so ordinary lookup cannot observe the snapshots. */

void cc_sym_init(cc_state_t *cc) {
    cc->sym_count = 0;
    cc_sym_reindex(cc);
    cc->expr.function_signature_handle = -1;
    cc->snapshots.active = 0;
    cc->signatures.active = 0;
    cc->current_return_type = TYPE_INT;
    cc->current_return_const_qualifiers = 0;
}

static uint32_t cc_sym_bucket(const char *name) {
    uint32_t hash = 5381u;
    while (*name)
        hash = hash * 33u + (uint8_t)*name++;
    return hash & 1023u;
}

static void cc_sym_index_next(cc_state_t *cc) {
    int index = cc->sym_indexed++;
    uint32_t bucket = cc_sym_bucket(cc->symbols[index].name);
    cc->sym_previous[index] = cc->sym_heads[bucket];
    cc->sym_heads[bucket] = index + 1;
}

void cc_sym_reindex(cc_state_t *cc) {
    memset(cc->sym_heads, 0, sizeof(cc->sym_heads));
    cc->sym_indexed = 0;
    while (cc->sym_indexed < cc->sym_count)
        cc_sym_index_next(cc);
}

/* Scope exits and failed parses rewind sym_count. Pop their bindings before
 * looking up another name or reusing a slot for a new declaration. */
static void cc_sym_pop_scope(cc_state_t *cc) {
    while (cc->sym_indexed > cc->sym_count) {
        int index = --cc->sym_indexed;
        uint32_t bucket = cc_sym_bucket(cc->symbols[index].name);
        cc->sym_heads[bucket] = cc->sym_previous[index];
    }
}

cc_symbol_t *cc_sym_find(cc_state_t *cc, const char *name) {
    cc_sym_pop_scope(cc);
    int link = cc->sym_heads[cc_sym_bucket(name)];
    while (link) {
        int index = link - 1;
        if (strcmp(cc->symbols[index].name, name) == 0)
            return &cc->symbols[index];
        link = cc->sym_previous[index];
    }
    return NULL;
}

cc_symbol_t *cc_sym_add(cc_state_t *cc, const char *name, cc_sym_kind_t kind, cc_type_t type) {
    int reserved_snapshots = cc->snapshots.active ? cc->snapshots.count : 0;
    if (cc->sym_count >= CC_MAX_SYMBOLS - reserved_snapshots) {
        cc_error(cc, "too many symbols");
        return NULL;
    }
    cc_sym_pop_scope(cc);
    cc_symbol_t *sym = &cc->symbols[cc->sym_count++];
    memset(sym, 0, sizeof(*sym));
    memset(sym->param_struct_indices, -1, sizeof(sym->param_struct_indices));
    sym->function_pointer_signature_handle = -1;
    int i = 0;
    while (name[i] && i < CC_MAX_IDENT - 1) {
        sym->name[i] = name[i];
        i++;
    }
    sym->name[i] = '\0';
    sym->kind = kind;
    sym->type = type;
    cc_sym_index_next(cc);
    return sym;
}

static int cc_kernel_binding_record_identity_is_valid(cc_state_t *cc, cc_type_t type,
                                                      int record_index) {
    if (type == TYPE_STRUCT_PTR)
        return record_index >= 0 && record_index < cc->struct_count;
    return record_index == -1;
}

int cc_validate_kernel_binding_signature(cc_state_t *cc,
                                         const cc_function_pointer_signature_t *signature) {
    int parameter_index;

    if (!signature) {
        cc_error(cc, "kernel binding signature is missing");
        return 0;
    }
    if (signature->return_type < TYPE_INT || signature->return_type > TYPE_USHORT_PTR ||
        signature->return_type == TYPE_STRUCT || signature->return_type == TYPE_FUNC_PTR) {
        cc_error(cc, "kernel binding result type is not supported");
        return 0;
    }
    if (!cc_kernel_binding_record_identity_is_valid(cc, signature->return_type,
                                                    signature->return_struct_index)) {
        cc_error(cc, "kernel binding result record identity is invalid");
        return 0;
    }
    if (signature->return_const_qualifiers !=
        cc_pointer_result_qualifiers(signature->return_type, signature->return_const_qualifiers)) {
        cc_error(cc, "kernel binding result qualifiers are invalid");
        return 0;
    }
    if (signature->param_count < 0 || signature->param_count > CC_MAX_PARAMS) {
        cc_error(cc, "too many kernel binding parameters");
        return 0;
    }
    if ((signature->has_param_types != 0 && signature->has_param_types != 1) ||
        (signature->is_variadic != 0 && signature->is_variadic != 1)) {
        cc_error(cc, "kernel binding prototype metadata is malformed");
        return 0;
    }
    if (!signature->has_param_types) {
        if (signature->param_count != 0 || signature->is_variadic) {
            cc_error(cc, "unprototyped kernel binding metadata is malformed");
            return 0;
        }
        return 1;
    }

    for (parameter_index = 0; parameter_index < signature->param_count; parameter_index++) {
        cc_type_t parameter_type = (cc_type_t)signature->param_types[parameter_index];
        int record_or_signature = signature->param_struct_indices[parameter_index];
        if (parameter_type < TYPE_INT || parameter_type > TYPE_USHORT_PTR ||
            cc_cdecl_slot_size(parameter_type) == 0) {
            cc_error(cc, "kernel binding parameter type is not supported");
            return 0;
        }
        if (parameter_type == TYPE_FUNC_PTR) {
            if (!cc_validate_function_pointer_parameter_signature(cc, record_or_signature, 1))
                return 0;
        } else if (!cc_kernel_binding_record_identity_is_valid(cc, parameter_type,
                                                               record_or_signature)) {
            cc_error(cc, "kernel binding parameter record identity is invalid");
            return 0;
        }
    }
    return 1;
}

int cc_register_kernel_binding_legacy(cc_state_t *cc, const char *name, uint32_t address,
                                      int parameter_count, cc_type_t return_type) {
    cc_symbol_t *symbol;
    if (!cc || !name || !name[0]) {
        if (cc)
            cc_error(cc, "kernel binding name is missing");
        return 0;
    }
    if (parameter_count < 0 || parameter_count > CC_MAX_PARAMS) {
        cc_error(cc, "too many legacy kernel binding parameters");
        return 0;
    }
    if (return_type < TYPE_INT || return_type > TYPE_USHORT_PTR || return_type == TYPE_STRUCT ||
        return_type == TYPE_FUNC_PTR || return_type == TYPE_STRUCT_PTR) {
        cc_error(cc, "legacy kernel binding result type is not supported");
        return 0;
    }
    if (cc_sym_find(cc, name)) {
        cc_error(cc, "duplicate kernel binding");
        return 0;
    }
    symbol = cc_sym_add(cc, name, SYM_KERNEL, return_type);
    if (!symbol)
        return 0;
    symbol->address = address;
    symbol->param_count = parameter_count;
    symbol->is_defined = 1;
    return 1;
}

int cc_register_kernel_binding(cc_state_t *cc, const char *name, uint32_t address,
                               const cc_function_pointer_signature_t *signature) {
    cc_symbol_t *symbol;
    if (!cc || !name || !name[0]) {
        if (cc)
            cc_error(cc, "kernel binding name is missing");
        return 0;
    }
    if (!cc_validate_kernel_binding_signature(cc, signature))
        return 0;
    if (cc_sym_find(cc, name)) {
        cc_error(cc, "duplicate kernel binding");
        return 0;
    }
    symbol = cc_sym_add(cc, name, SYM_KERNEL, signature->return_type);
    if (!symbol)
        return 0;
    symbol->address = address;
    symbol->struct_index = signature->return_struct_index;
    symbol->return_const_qualifiers = signature->return_const_qualifiers;
    symbol->param_count = signature->param_count;
    memcpy(symbol->param_types, signature->param_types, sizeof(symbol->param_types));
    memcpy(symbol->param_struct_indices, signature->param_struct_indices,
           sizeof(symbol->param_struct_indices));
    symbol->has_param_types = signature->has_param_types;
    symbol->is_variadic = signature->is_variadic;
    symbol->is_defined = 1;
    return 1;
}

int cc_begin_program_symbol_transaction(cc_state_t *cc, int symbol_checkpoint) {
    if (cc->snapshots.active) {
        cc_error(cc, "nested program-symbol transaction");
        return 0;
    }
    cc->snapshots.active = 1;
    memset(cc->snapshots.saved, 0, sizeof(cc->snapshots.saved));
    cc->snapshots.checkpoint = symbol_checkpoint;
    cc->snapshots.count = 0;
    return 1;
}

int cc_snapshot_program_symbol(cc_state_t *cc, cc_symbol_t *symbol) {
    int symbol_index;
    uint32_t mask;
    int snapshot_slot;

    if (!cc->snapshots.active || !symbol)
        return 1;
    symbol_index = (int)(symbol - cc->symbols);
    if (symbol_index < 0 || symbol_index >= cc->sym_count) {
        cc_error(cc, "program-symbol transaction target is invalid");
        return 0;
    }
    if (symbol_index >= cc->snapshots.checkpoint)
        return 1;
    mask = 1u << (symbol_index & 31);
    if (cc->snapshots.saved[symbol_index / 32] & mask)
        return 1;
    if (cc->sym_count >= CC_MAX_SYMBOLS - cc->snapshots.count) {
        cc_error(cc, "too many symbols for program rollback");
        return 0;
    }
    cc_sym_pop_scope(cc);
    snapshot_slot = CC_MAX_SYMBOLS - 1 - cc->snapshots.count;
    cc->symbols[snapshot_slot] = *symbol;
    cc->snapshots.indices[cc->snapshots.count] = symbol_index;
    cc->snapshots.saved[symbol_index / 32] |= mask;
    cc->snapshots.count++;
    return 1;
}

void cc_finish_program_symbol_transaction(cc_state_t *cc, int rollback) {
    int snapshot_index;

    if (!cc->snapshots.active)
        return;
    if (rollback) {
        for (snapshot_index = cc->snapshots.count - 1; snapshot_index >= 0; snapshot_index--) {
            int snapshot_slot = CC_MAX_SYMBOLS - 1 - snapshot_index;
            cc->symbols[cc->snapshots.indices[snapshot_index]] = cc->symbols[snapshot_slot];
        }
    }
    cc->snapshots.count = 0;
    cc->snapshots.checkpoint = 0;
    cc->snapshots.active = 0;
}

static void cc_restore_signature_journal_entry(cc_state_t *cc,
                                               const cc_signature_rollback_entry_t *entry) {
    cc_symbol_t *target = &cc->symbols[entry->symbol_index];
    target->param_count = 0;
    memset(target->param_types, 0, sizeof(target->param_types));
    if (entry->kind == CC_SIGNATURE_ROLLBACK_PRESCAN_UNKNOWN) {
        memset(target->param_struct_indices, -1, sizeof(target->param_struct_indices));
        target->type = entry->prior_type;
        target->struct_index = entry->prior_struct_index;
        target->return_const_qualifiers = entry->prior_return_const_qualifiers;
        target->has_param_types = 0;
        target->function_signature_is_provisional = 0;
        target->is_variadic = 0;
    } else {
        memset(target->param_struct_indices, -1, sizeof(target->param_struct_indices));
        target->has_param_types = 0;
        target->is_variadic = 0;
    }
}

int cc_begin_function_signature_transaction(cc_state_t *cc) {
    if (cc->signatures.active) {
        cc_error(cc, "nested function-signature transaction");
        return 0;
    }
    cc->signatures.active = 1;
    memset(cc->signatures.saved, 0, sizeof(cc->signatures.saved));
    cc->signatures.count = 0;
    return 1;
}

int cc_journal_function_signature(cc_state_t *cc, cc_symbol_t *target,
                                  cc_signature_rollback_kind_t kind) {
    int symbol_index;
    uint32_t mask;

    if (!cc->signatures.active)
        return 1;
    symbol_index = (int)(target - cc->symbols);
    if (symbol_index < 0 || symbol_index >= cc->sym_count) {
        cc_error(cc, "function-signature transaction target is invalid");
        return 0;
    }
    mask = 1u << (symbol_index & 31);
    if (cc->signatures.saved[symbol_index / 32] & mask)
        return 1;
    if (cc->signatures.count >= CC_MAX_SYMBOLS) {
        cc_error(cc, "too many inferred function signatures");
        return 0;
    }
    cc_signature_rollback_entry_t *entry = &cc->signatures.entries[cc->signatures.count];
    entry->symbol_index = symbol_index;
    entry->kind = kind;
    entry->prior_type = target->type;
    entry->prior_struct_index = target->struct_index;
    entry->prior_return_const_qualifiers = target->return_const_qualifiers;
    cc->signatures.saved[symbol_index / 32] |= mask;
    cc->signatures.count++;
    return 1;
}

void cc_finish_function_signature_transaction(cc_state_t *cc, int rollback) {
    int journal_index;

    if (!cc->signatures.active)
        return;
    if (rollback) {
        for (journal_index = cc->signatures.count - 1; journal_index >= 0; journal_index--) {
            cc_restore_signature_journal_entry(cc, &cc->signatures.entries[journal_index]);
        }
    }
    cc->signatures.count = 0;
    cc->signatures.active = 0;
}

int cc_copy_function_pointer_typedef_signature(cc_state_t *cc, int typedef_index,
                                               cc_symbol_t *symbol) {
    if (!symbol || typedef_index < 0 || typedef_index >= cc->typedef_count ||
        !cc->typedef_function_pointer_signature_valid[typedef_index])
        return 0;
    symbol->function_pointer_return_type = cc->typedef_function_pointer_return_types[typedef_index];
    symbol->struct_index = cc->typedef_function_pointer_return_struct_indices[typedef_index];
    symbol->return_const_qualifiers =
        cc->typedef_function_pointer_return_const_qualifiers[typedef_index];
    symbol->param_count = cc->typedef_function_pointer_param_counts[typedef_index];
    memcpy(symbol->param_types, cc->typedef_function_pointer_param_types[typedef_index],
           sizeof(symbol->param_types));
    memcpy(symbol->param_struct_indices,
           cc->typedef_function_pointer_param_struct_indices[typedef_index],
           sizeof(symbol->param_struct_indices));
    symbol->has_param_types = cc->typedef_function_pointer_has_param_types[typedef_index];
    symbol->is_variadic = cc->typedef_function_pointer_is_variadic[typedef_index];
    return 1;
}

int cc_get_function_pointer_signature(cc_state_t *cc, int signature_handle,
                                      cc_function_pointer_signature_t *signature) {
    int raw_index;
    if (!signature)
        return 0;
    if (signature_handle >= 0 && signature_handle < CC_RAW_FUNCTION_POINTER_SIGNATURE_BASE) {
        if (signature_handle >= cc->typedef_count ||
            !cc->typedef_function_pointer_signature_valid[signature_handle])
            return 0;
        signature->return_type = cc->typedef_function_pointer_return_types[signature_handle];
        signature->return_struct_index =
            cc->typedef_function_pointer_return_struct_indices[signature_handle];
        signature->return_const_qualifiers =
            cc->typedef_function_pointer_return_const_qualifiers[signature_handle];
        signature->param_count = cc->typedef_function_pointer_param_counts[signature_handle];
        memcpy(signature->param_types, cc->typedef_function_pointer_param_types[signature_handle],
               sizeof(signature->param_types));
        memcpy(signature->param_struct_indices,
               cc->typedef_function_pointer_param_struct_indices[signature_handle],
               sizeof(signature->param_struct_indices));
        signature->has_param_types = cc->typedef_function_pointer_has_param_types[signature_handle];
        signature->is_variadic = cc->typedef_function_pointer_is_variadic[signature_handle];
        return 1;
    }
    raw_index = signature_handle - CC_RAW_FUNCTION_POINTER_SIGNATURE_BASE;
    if (raw_index < 0 || raw_index >= cc->raw_function_pointer_signature_count)
        return 0;
    *signature = cc->raw_function_pointer_signatures[raw_index];
    return 1;
}

int cc_copy_function_pointer_signature_handle(cc_state_t *cc, int signature_handle,
                                              cc_symbol_t *symbol) {
    cc_function_pointer_signature_t signature;
    if (!symbol || !cc_get_function_pointer_signature(cc, signature_handle, &signature))
        return 0;
    symbol->function_pointer_return_type = signature.return_type;
    symbol->struct_index = signature.return_struct_index;
    symbol->return_const_qualifiers = signature.return_const_qualifiers;
    symbol->param_count = signature.param_count;
    memcpy(symbol->param_types, signature.param_types, sizeof(symbol->param_types));
    memcpy(symbol->param_struct_indices, signature.param_struct_indices,
           sizeof(symbol->param_struct_indices));
    symbol->has_param_types = signature.has_param_types;
    symbol->is_variadic = signature.is_variadic;
    return 1;
}

#define CC_FUNCTION_POINTER_SIGNATURE_HANDLE_COUNT                                                 \
    (CC_RAW_FUNCTION_POINTER_SIGNATURE_BASE + CC_MAX_RAW_FUNCTION_POINTER_SIGNATURES)
#define CC_FUNCTION_POINTER_SIGNATURE_MATCH_WORDS                                                  \
    ((CC_FUNCTION_POINTER_SIGNATURE_HANDLE_COUNT + 31) / 32)

typedef struct {
    uint32_t known[CC_FUNCTION_POINTER_SIGNATURE_HANDLE_COUNT]
                  [CC_FUNCTION_POINTER_SIGNATURE_MATCH_WORDS];
    uint32_t matching[CC_FUNCTION_POINTER_SIGNATURE_HANDLE_COUNT]
                     [CC_FUNCTION_POINTER_SIGNATURE_MATCH_WORDS];
} cc_function_pointer_signature_match_context_t;

static int
cc_function_pointer_signature_cached_result(cc_function_pointer_signature_match_context_t *context,
                                            int left_handle, int right_handle, int *result) {
    uint32_t mask = 1u << (right_handle & 31);
    int word = right_handle >> 5;
    if ((context->known[left_handle][word] & mask) == 0)
        return 0;
    *result = (context->matching[left_handle][word] & mask) != 0;
    return 1;
}

static void
cc_cache_function_pointer_signature_result(cc_function_pointer_signature_match_context_t *context,
                                           int left_handle, int right_handle, int result) {
    uint32_t right_mask = 1u << (right_handle & 31);
    uint32_t left_mask = 1u << (left_handle & 31);
    int right_word = right_handle >> 5;
    int left_word = left_handle >> 5;
    context->known[left_handle][right_word] |= right_mask;
    context->known[right_handle][left_word] |= left_mask;
    if (result) {
        context->matching[left_handle][right_word] |= right_mask;
        context->matching[right_handle][left_word] |= left_mask;
    } else {
        context->matching[left_handle][right_word] &= ~right_mask;
        context->matching[right_handle][left_word] &= ~left_mask;
    }
}

static int cc_function_pointer_signature_handles_compare_depth(
    cc_state_t *cc, int left_handle, int right_handle, int depth, int allow_unprototyped,
    cc_function_pointer_signature_match_context_t *context) {
    cc_function_pointer_signature_t left;
    cc_function_pointer_signature_t right;
    int cached_result;
    int parameter_index;
    if (left_handle == right_handle && left_handle >= 0)
        return 1;
    if (depth > CC_MAX_FUNCTION_POINTER_SIGNATURE_DEPTH)
        return 0;
    if (!cc_get_function_pointer_signature(cc, left_handle, &left) ||
        !cc_get_function_pointer_signature(cc, right_handle, &right))
        return 0;
    if (cc_function_pointer_signature_cached_result(context, left_handle, right_handle,
                                                    &cached_result))
        return cached_result;
    /* Mark the pair compatible before descending. Parsed graphs are acyclic,
     * and this also gives future recursive typedef graphs a finite comparison. */
    cc_cache_function_pointer_signature_result(context, left_handle, right_handle, 1);
    if (left.return_type != right.return_type ||
        left.return_const_qualifiers != right.return_const_qualifiers ||
        (left.return_type == TYPE_STRUCT_PTR &&
         left.return_struct_index != right.return_struct_index))
        goto mismatch;
    if (!left.has_param_types || !right.has_param_types) {
        if (allow_unprototyped || left.has_param_types == right.has_param_types)
            return 1;
        goto mismatch;
    }
    if (left.param_count != right.param_count || left.is_variadic != right.is_variadic)
        goto mismatch;
    for (parameter_index = 0; parameter_index < left.param_count; parameter_index++) {
        if (left.param_types[parameter_index] != right.param_types[parameter_index])
            goto mismatch;
        if (left.param_types[parameter_index] == TYPE_STRUCT_PTR &&
            left.param_struct_indices[parameter_index] !=
                right.param_struct_indices[parameter_index])
            goto mismatch;
        if (left.param_types[parameter_index] == TYPE_FUNC_PTR &&
            !cc_function_pointer_signature_handles_compare_depth(
                cc, left.param_struct_indices[parameter_index],
                right.param_struct_indices[parameter_index], depth + 1, allow_unprototyped,
                context))
            goto mismatch;
    }
    return 1;

mismatch:
    cc_cache_function_pointer_signature_result(context, left_handle, right_handle, 0);
    return 0;
}

int cc_function_pointer_signature_handles_match(cc_state_t *cc, int left_handle, int right_handle) {
    cc_function_pointer_signature_match_context_t context;
    memset(&context, 0, sizeof(context));
    return cc_function_pointer_signature_handles_compare_depth(cc, left_handle, right_handle, 0, 1,
                                                               &context);
}

int cc_function_pointer_signature_handles_equal(cc_state_t *cc, int left_handle, int right_handle) {
    cc_function_pointer_signature_match_context_t context;
    memset(&context, 0, sizeof(context));
    return cc_function_pointer_signature_handles_compare_depth(cc, left_handle, right_handle, 0, 0,
                                                               &context);
}

static int cc_validate_function_pointer_signature_graph_depth(
    cc_state_t *cc, int signature_handle, int depth,
    int8_t greatest_depth[CC_FUNCTION_POINTER_SIGNATURE_HANDLE_COUNT]) {
    cc_function_pointer_signature_t signature;
    int parameter_index;
    if (depth > CC_MAX_FUNCTION_POINTER_SIGNATURE_DEPTH) {
        cc_error(cc, "function-pointer signature nesting is too deep");
        return 0;
    }
    if (!cc_get_function_pointer_signature(cc, signature_handle, &signature)) {
        cc_error(cc, "function-pointer parameter signature is not retained");
        return 0;
    }
    if (greatest_depth[signature_handle] >= depth)
        return 1;
    greatest_depth[signature_handle] = (int8_t)depth;
    if (!signature.has_param_types)
        return 1;
    for (parameter_index = 0; parameter_index < signature.param_count; parameter_index++) {
        if (signature.param_types[parameter_index] == TYPE_FUNC_PTR &&
            !cc_validate_function_pointer_signature_graph_depth(
                cc, signature.param_struct_indices[parameter_index], depth + 1, greatest_depth))
            return 0;
    }
    return 1;
}

int cc_validate_function_pointer_parameter_signature(cc_state_t *cc, int signature_handle,
                                                     int depth) {
    int8_t greatest_depth[CC_FUNCTION_POINTER_SIGNATURE_HANDLE_COUNT];
    memset(greatest_depth, -1, sizeof(greatest_depth));
    return cc_validate_function_pointer_signature_graph_depth(cc, signature_handle, depth,
                                                              greatest_depth);
}
