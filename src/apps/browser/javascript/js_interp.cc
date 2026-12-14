/**
 * @file js_interp.cc
 * @brief Evaluate JavaScript syntax trees.
 *
 * The interpreter walks expressions and statements and dispatches function
 * calls.
 */

/* value stack helpers */
int js_push_slot() {
    if (jvs_top >= MAX_JS_VS) {
        js_set_err("js: value stack overflow");
        return -1;
    }
    int t = jvs_top;
    jvs_tag[t] = JS_VAL_UNDEF;
    jvs_num[t] = 0.0;
    jvs_str_off[t] = -1;
    jvs_str_len[t] = 0;
    jvs_obj_idx[t] = -1;
    jvs_dom_idx[t] = -1;
    jvs_native_id[t] = 0;
    jvs_top = t + 1;
    return t;
}

void js_push_undef() {
    js_push_slot();
}

void js_push_null() {
    int t = js_push_slot();
    if (t < 0)
        return;
    jvs_tag[t] = JS_VAL_NULL;
}

void js_push_num(double v) {
    int t = js_push_slot();
    if (t < 0)
        return;
    jvs_tag[t] = JS_VAL_NUM;
    jvs_num[t] = v;
}

void js_push_bool(int b) {
    int t = js_push_slot();
    if (t < 0)
        return;
    jvs_tag[t] = JS_VAL_BOOL;
    jvs_num[t] = b ? 1.0 : 0.0;
}

void js_push_str(int off, int len) {
    int t = js_push_slot();
    if (t < 0)
        return;
    jvs_tag[t] = JS_VAL_STR;
    jvs_str_off[t] = off;
    jvs_str_len[t] = len;
}

void js_pop() {
    if (jvs_top > 0)
        jvs_top = jvs_top - 1;
}

int js_copy_top_from(int src) {
    if (src < 0 || src >= jvs_top) {
        js_set_err("js: invalid value stack copy");
        return -1;
    }
    int t = js_push_slot();
    if (t < 0)
        return -1;
    jvs_tag[t] = jvs_tag[src];
    jvs_num[t] = jvs_num[src];
    jvs_str_off[t] = jvs_str_off[src];
    jvs_str_len[t] = jvs_str_len[src];
    jvs_obj_idx[t] = jvs_obj_idx[src];
    jvs_dom_idx[t] = jvs_dom_idx[src];
    jvs_native_id[t] = jvs_native_id[src];
    return 0;
}

/* scope / bindings */
int js_scope_enter(int parent) {
    if (jsc_top >= MAX_JS_SCOPES) {
        js_set_err("js: scope overflow");
        return -1;
    }
    int s = jsc_top;
    jsc_parent[s] = parent;
    jsc_top = s + 1;
    return s;
}

int js_binding_alloc(int scope, int name_off, int name_len) {
    if (jb_count >= MAX_JS_BINDINGS) {
        js_set_err("js: bindings overflow");
        return -1;
    }
    int b = jb_count;
    jb_name_off[b] = name_off;
    jb_name_len[b] = name_len;
    jb_scope[b] = scope;
    jb_tag[b] = JS_VAL_UNDEF;
    jb_num[b] = 0.0;
    jb_str_off[b] = -1;
    jb_str_len[b] = 0;
    jb_obj_idx[b] = -1;
    jb_dom_idx[b] = -1;
    jb_native_id[b] = 0;
    jb_count = b + 1;
    return b;
}

int js_str_eq(int off1, int len1, int off2, int len2) {
    if (len1 != len2)
        return 0;
    if (off1 < 0 || off2 < 0 || len1 < 0 || off1 > js_str_pool_pos || off2 > js_str_pool_pos ||
        len1 > js_str_pool_pos - off1 || len2 > js_str_pool_pos - off2) {
        return 0;
    }
    char *s1 = js_str_pool + off1;
    char *s2 = js_str_pool + off2;
    for (int i = 0; i < len1; i++)
        if (s1[i] != s2[i])
            return 0;
    return 1;
}

int js_str_eq_text(int off, int len, char *text) {
    if (off < 0 || len < 0 || off > js_str_pool_pos || len > js_str_pool_pos - off) {
        return 0;
    }
    for (int i = 0; i < len; i++) {
        if (js_str_pool[off + i] != text[i])
            return 0;
    }
    return text[len] == 0;
}

int js_array_index_from_key(int off, int len, unsigned int *out_index) {
    if (off < 0 || len <= 0 || off > js_str_pool_pos || len > js_str_pool_pos - off) {
        return 0;
    }
    if (len > 1 && js_str_pool[off] == '0')
        return 0;
    for (int i = 0; i < len; i++) {
        int c = (unsigned char)js_str_pool[off + i];
        if (c < '0' || c > '9')
            return 0;
    }
    /* Array indices end one below the largest unsigned 32-bit value. */
    if (len > 10)
        return 0;
    if (len == 10) {
        char *ecmascript_max = "4294967294";
        int ecmascript_compare = 0;
        for (int i = 0; i < 10 && ecmascript_compare == 0; i++) {
            if (js_str_pool[off + i] < ecmascript_max[i]) {
                ecmascript_compare = -1;
            } else if (js_str_pool[off + i] > ecmascript_max[i]) {
                ecmascript_compare = 1;
            }
        }
        if (ecmascript_compare > 0)
            return 0;
    }
    unsigned int value = 0u;
    for (int i = 0; i < len; i++) {
        unsigned int digit = (unsigned int)((unsigned char)js_str_pool[off + i] - '0');
        value = value * 10u + digit;
    }
    *out_index = value;
    return 1;
}

int js_lookup_binding_in_scope(int scope, int name_off, int name_len) {
    for (int b = jb_count - 1; b >= 0; b--) {
        if (jb_scope[b] == scope && js_str_eq(jb_name_off[b], jb_name_len[b], name_off, name_len)) {
            return b;
        }
    }
    return -1;
}

int js_lookup_binding(int scope, int name_off, int name_len) {
    int s = scope;
    while (s >= 0) {
        int binding = js_lookup_binding_in_scope(s, name_off, name_len);
        if (binding >= 0)
            return binding;
        s = jsc_parent[s];
    }
    return -1;
}

void js_binding_set_from_top(int b) {
    int t = jvs_top - 1;
    jb_tag[b] = jvs_tag[t];
    jb_num[b] = jvs_num[t];
    jb_str_off[b] = jvs_str_off[t];
    jb_str_len[b] = jvs_str_len[t];
    jb_obj_idx[b] = jvs_obj_idx[t];
    jb_dom_idx[b] = jvs_dom_idx[t];
    jb_native_id[b] = jvs_native_id[t];
}

void js_push_from_binding(int b) {
    int t = js_push_slot();
    if (t < 0)
        return;
    jvs_tag[t] = jb_tag[b];
    jvs_num[t] = jb_num[b];
    jvs_str_off[t] = jb_str_off[b];
    jvs_str_len[t] = jb_str_len[b];
    jvs_obj_idx[t] = jb_obj_idx[b];
    jvs_dom_idx[t] = jb_dom_idx[b];
    jvs_native_id[t] = jb_native_id[b];
}

/* console builtin */
void js_console_log_top_n(int argc) {
    /* args sit on the value stack at [top-argc .. top-1]. */
    char line[512];
    int p = 0;
    for (int i = 0; i < argc; i++) {
        int idx = jvs_top - argc + i;
        if (i > 0 && p < 511) {
            line[p] = ' ';
            p = p + 1;
        }
        char tmp[256];
        int tl = js_to_string_at(idx, tmp, 256);
        for (int k = 0; k < tl && p < 511; k++) {
            line[p] = tmp[k];
            p = p + 1;
        }
    }
    line[p] = 0;
    serial_printf("[js] %s\n", line);
    /* status bar mirror so the user sees it without serial */
    int s = 0;
    char *prefix = "[js] ";
    while (prefix[s] && s < 5) {
        status_msg[s] = prefix[s];
        s = s + 1;
    }
    int k = 0;
    while (k < p && s < 255) {
        status_msg[s] = line[k];
        s = s + 1;
        k = k + 1;
    }
    status_msg[s] = 0;
}

/* expression eval - CupidC defers cross-resolve for recursive calls. */

int js_alloc_object(int kind) {
    if (jobj_count >= MAX_JS_OBJS) {
        js_set_err("js: object pool full");
        return -1;
    }
    int o = jobj_count;
    jobj_kind[o] = kind;
    jobj_first_prop[o] = -1;
    jobj_arr_len[o] = 0;
    jobj_count = o + 1;
    return o;
}

void js_push_obj(int obj_idx) {
    int t = js_push_slot();
    if (t < 0)
        return;
    jvs_tag[t] = JS_VAL_OBJ;
    jvs_obj_idx[t] = obj_idx;
}

void js_push_arr(int obj_idx) {
    int t = js_push_slot();
    if (t < 0)
        return;
    jvs_tag[t] = JS_VAL_ARR;
    jvs_obj_idx[t] = obj_idx;
}

/* Find property `key` on object `obj`. Returns property index or -1. */
int js_obj_find_prop(int obj, int key_off, int key_len) {
    int p = jobj_first_prop[obj];
    while (p >= 0) {
        if (js_str_eq(jp_key_off[p], jp_key_len[p], key_off, key_len))
            return p;
        p = jp_next[p];
    }
    return -1;
}

int js_obj_set_prop_from_top(int obj, int key_off, int key_len) {
    int p = js_obj_find_prop(obj, key_off, key_len);
    if (p < 0) {
        if (jp_count >= MAX_JS_PROPS) {
            js_set_err("js: prop pool full");
            return -1;
        }
        p = jp_count;
        jp_key_off[p] = key_off;
        jp_key_len[p] = key_len;
        jp_next[p] = jobj_first_prop[obj];
        jobj_first_prop[obj] = p;
        jp_count = p + 1;
    }
    int t = jvs_top - 1;
    jp_tag[p] = jvs_tag[t];
    jp_num[p] = jvs_num[t];
    jp_str_off[p] = jvs_str_off[t];
    jp_str_len[p] = jvs_str_len[t];
    jp_obj_idx[p] = jvs_obj_idx[t];
    jp_dom_idx[p] = jvs_dom_idx[t];
    jp_native_id[p] = jvs_native_id[t];
    return p;
}

void js_push_from_prop(int p) {
    int t = js_push_slot();
    if (t < 0)
        return;
    jvs_tag[t] = jp_tag[p];
    jvs_num[t] = jp_num[p];
    jvs_str_off[t] = jp_str_off[p];
    jvs_str_len[t] = jp_str_len[p];
    jvs_obj_idx[t] = jp_obj_idx[p];
    jvs_dom_idx[t] = jp_dom_idx[p];
    jvs_native_id[t] = jp_native_id[p];
}

/* For [obj][index]: convert TOS to a string key; returns interned offset. */
int js_index_top_to_key(int *out_off, int *out_len) {
    int t = jvs_top - 1;
    if (jvs_tag[t] == JS_VAL_STR) {
        *out_off = jvs_str_off[t];
        *out_len = jvs_str_len[t];
        return 0;
    }
    char buf[64];
    int n;
    if (jvs_tag[t] == JS_VAL_NUM && jvs_num[t] >= 2147483648.0 && jvs_num[t] <= 4294967295.0 &&
        fmod(jvs_num[t], 1.0) == 0.0) {
        n = js_format_large_uint_key(jvs_num[t], buf);
    } else if (jvs_tag[t] == JS_VAL_NUM && jvs_num[t] <= -2147483648.0 &&
               jvs_num[t] >= -4294967295.0 && fmod(jvs_num[t], 1.0) == 0.0) {
        buf[0] = '-';
        n = 1 + js_format_large_uint_key(-jvs_num[t], buf + 1);
    } else {
        n = js_to_string_at(t, buf, 64);
    }
    int off = js_str_intern(buf, n);
    if (off < 0) {
        js_set_err("js: string pool full");
        *out_off = -1;
        *out_len = 0;
        return -1;
    }
    *out_off = off;
    *out_len = n;
    return 0;
}

int js_alloc_function(int param_first, int body, int captured_scope) {
    if (jfn_count >= MAX_JS_FUNCS) {
        js_set_err("js: function pool full");
        return -1;
    }
    int f = jfn_count;
    jfn_param_first[f] = param_first;
    jfn_body[f] = body;
    jfn_captured_scope[f] = captured_scope;
    jfn_native_id[f] = -1;
    jfn_count = f + 1;
    return f;
}

void js_push_func(int fn_idx) {
    int t = js_push_slot();
    if (t < 0)
        return;
    jvs_tag[t] = JS_VAL_FUNC;
    jvs_obj_idx[t] = fn_idx;
}

void js_call_user_function(int fn_idx, int argc) {
    /* args sit at [jvs_top-argc .. jvs_top-1]. Build a fresh scope
     * frame parented to the function's captured scope (closure), bind
     * each param, run the body, restore caller scope.*/
    int saved_scope = jsc_cur;
    int new_scope = js_scope_enter(jfn_captured_scope[fn_idx]);
    if (new_scope < 0) {
        jvs_top = jvs_top - argc;
        return;
    }
    jsc_cur = new_scope;
    /* bind params */
    int p = jfn_param_first[fn_idx];
    int i = 0;
    while (p >= 0) {
        int o = jn_a[p];
        int l = jn_b[p];
        int b = js_binding_alloc(new_scope, o, l);
        if (i < argc && b >= 0) {
            int src = jvs_top - argc + i;
            jb_tag[b] = jvs_tag[src];
            jb_num[b] = jvs_num[src];
            jb_str_off[b] = jvs_str_off[src];
            jb_str_len[b] = jvs_str_len[src];
            jb_obj_idx[b] = jvs_obj_idx[src];
            jb_dom_idx[b] = jvs_dom_idx[src];
            jb_native_id[b] = jvs_native_id[src];
        }
        p = jn_next[p];
        i = i + 1;
    }
    /* drop args */
    jvs_top = jvs_top - argc;
    if (js_last_error[0] != 0) {
        jsc_cur = saved_scope;
        return;
    }
    /* execute body */
    int saved_signal = js_ctrl_signal;
    js_ctrl_signal = 0;
    int saved_vs_top = jvs_top;
    js_eval_stmt(jfn_body[fn_idx]);
    if (js_last_error[0] != 0) {
        jvs_top = saved_vs_top;
        js_ctrl_signal = saved_signal;
        jsc_cur = saved_scope;
        return;
    }
    /* if RETURN signaled, top of stack already holds the return value. */
    if (js_ctrl_signal != 3) {
        /* fell off end - push undefined */
        if (jvs_top == saved_vs_top)
            js_push_undef();
        else {
            /* stray values on stack from expr stmts - drop them */
            while (jvs_top > saved_vs_top + 1)
                js_pop();
        }
    }
    if (js_last_error[0] != 0 || jvs_top != saved_vs_top + 1) {
        if (js_last_error[0] == 0) {
            js_set_err("js: function result stack imbalance");
        }
        jvs_top = saved_vs_top;
    }
    js_ctrl_signal = saved_signal;
    jsc_cur = saved_scope;
}

void js_eval_call(int node) {
    int expr_stack_base = jvs_top;
    int callee = jn_a[node];
    /* Special-case console.log syntactically: there is no console
     * global at runtime, so the regular MEMBER path can't find it.*/
    int handled_console_log = 0;
    if (callee >= 0 && jn_kind[callee] == JS_NODE_MEMBER) {
        int obj = jn_a[callee];
        int koff = jn_b[callee];
        int klen = jn_c[callee];
        if (obj >= 0 && jn_kind[obj] == JS_NODE_IDENT) {
            int ioff = jn_a[obj];
            int ilen = jn_b[obj];
            if (ilen == 7 && klen == 3 && js_str_eq_text(ioff, ilen, "console") &&
                js_str_eq_text(koff, klen, "log")) {
                handled_console_log = 1;
            }
        }
    }
    /* If the callee is a MEMBER expression on a value, capture the
     * receiver before evaluating - the property lookup eats the
     * object off the stack.*/
    int has_this = 0;
    int this_tag = JS_VAL_UNDEF;
    int this_dom_idx = -1;
    int this_obj_idx = -1;
    if (!handled_console_log && callee >= 0 && jn_kind[callee] == JS_NODE_MEMBER) {
        js_eval_expr(jn_a[callee]);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
            return;
        }
        int rt = jvs_top - 1;
        this_tag = jvs_tag[rt];
        this_dom_idx = jvs_dom_idx[rt];
        this_obj_idx = jvs_obj_idx[rt];
        has_this = 1;
        int koff = jn_b[callee];
        int klen = jn_c[callee];
        if (this_tag == JS_VAL_DOMNODE) {
            jvs_top = rt;
            jsd_dom_member_get(this_dom_idx, koff, klen);
        } else if (this_tag == JS_VAL_OBJ || this_tag == JS_VAL_ARR) {
            int p = js_obj_find_prop(this_obj_idx, koff, klen);
            jvs_top = rt;
            if (p >= 0)
                js_push_from_prop(p);
            else
                js_push_undef();
        } else {
            jvs_top = rt;
            js_push_undef();
        }
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
            return;
        }
    } else if (!handled_console_log) {
        js_eval_expr(callee);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
            return;
        }
    }
    int callee_top = jvs_top - 1;
    int saved_before_args = jvs_top;
    int argc = 0;
    int arg = jn_b[node];
    while (arg >= 0) {
        js_eval_expr(arg);
        if (js_last_error[0] != 0 || jvs_top != saved_before_args + argc + 1) {
            jvs_top = expr_stack_base;
            return;
        }
        arg = jn_next[arg];
        argc = argc + 1;
    }
    if (handled_console_log) {
        js_console_log_top_n(argc);
        jvs_top = expr_stack_base;
        js_push_undef();
        if (js_last_error[0] != 0)
            jvs_top = expr_stack_base;
        return;
    }
    int ctag = jvs_tag[callee_top];
    if (ctag == JS_VAL_FUNC) {
        int fn_idx = jvs_obj_idx[callee_top];
        for (int k = 0; k < argc; k++) {
            int dst = callee_top + k;
            int src = callee_top + 1 + k;
            jvs_tag[dst] = jvs_tag[src];
            jvs_num[dst] = jvs_num[src];
            jvs_str_off[dst] = jvs_str_off[src];
            jvs_str_len[dst] = jvs_str_len[src];
            jvs_obj_idx[dst] = jvs_obj_idx[src];
            jvs_dom_idx[dst] = jvs_dom_idx[src];
            jvs_native_id[dst] = jvs_native_id[src];
        }
        jvs_top = callee_top + argc;
        js_call_user_function(fn_idx, argc);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
        }
        return;
    }
    if (ctag == JS_VAL_NATIVE) {
        int native_id = jvs_native_id[callee_top];
        /* Make args contiguous at top. */
        for (int k = 0; k < argc; k++) {
            int dst = callee_top + k;
            int src = callee_top + 1 + k;
            jvs_tag[dst] = jvs_tag[src];
            jvs_num[dst] = jvs_num[src];
            jvs_str_off[dst] = jvs_str_off[src];
            jvs_str_len[dst] = jvs_str_len[src];
            jvs_obj_idx[dst] = jvs_obj_idx[src];
            jvs_dom_idx[dst] = jvs_dom_idx[src];
            jvs_native_id[dst] = jvs_native_id[src];
        }
        jvs_top = callee_top + argc;
        if (has_this) {
            jsd_this_tag = this_tag;
            jsd_this_dom_idx = this_dom_idx;
            jsd_this_obj_idx = this_obj_idx;
        } else {
            jsd_this_tag = JS_VAL_UNDEF;
            jsd_this_dom_idx = -1;
            jsd_this_obj_idx = -1;
        }
        js_native_call(native_id, argc);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
        }
        return;
    }
    jvs_top = expr_stack_base;
    js_set_err("js: callee is not a function");
}

typedef struct js_target_ref {
    int kind;
    int binding;
    int name_off;
    int name_len;
    int value_tag;
    int obj_idx;
    int dom_idx;
    int key_off;
    int key_len;
} js_target_ref_t;

int js_resolve_target(int target_node, js_target_ref_t *ref) {
    ref->kind = -1;
    ref->binding = -1;
    ref->name_off = -1;
    ref->name_len = 0;
    ref->value_tag = JS_VAL_UNDEF;
    ref->obj_idx = -1;
    ref->dom_idx = -1;
    ref->key_off = -1;
    ref->key_len = 0;
    if (target_node < 0) {
        js_set_err("js: assignment target unsupported");
        return 0;
    }

    int kind = jn_kind[target_node];
    ref->kind = kind;
    if (kind == JS_NODE_IDENT) {
        ref->name_off = jn_a[target_node];
        ref->name_len = jn_b[target_node];
        ref->binding = js_lookup_binding(jsc_cur, ref->name_off, ref->name_len);
        return 1;
    }

    int stack_base = jvs_top;
    if (kind == JS_NODE_MEMBER) {
        js_eval_expr(jn_a[target_node]);
        if (js_last_error[0] != 0) {
            jvs_top = stack_base;
            return 0;
        }
        if (jvs_top <= stack_base) {
            js_set_err("js: assignment target evaluation failed");
            return 0;
        }
        int value = jvs_top - 1;
        ref->value_tag = jvs_tag[value];
        ref->obj_idx = jvs_obj_idx[value];
        ref->dom_idx = jvs_dom_idx[value];
        ref->key_off = jn_b[target_node];
        ref->key_len = jn_c[target_node];
        jvs_top = stack_base;
        return 1;
    }

    if (kind == JS_NODE_INDEX) {
        js_eval_expr(jn_a[target_node]);
        if (js_last_error[0] != 0) {
            jvs_top = stack_base;
            return 0;
        }
        if (jvs_top <= stack_base) {
            js_set_err("js: assignment target evaluation failed");
            return 0;
        }
        int object_value = jvs_top - 1;
        ref->value_tag = jvs_tag[object_value];
        ref->obj_idx = jvs_obj_idx[object_value];
        ref->dom_idx = jvs_dom_idx[object_value];
        js_eval_expr(jn_b[target_node]);
        if (js_last_error[0] != 0) {
            jvs_top = stack_base;
            return 0;
        }
        if (jvs_top <= object_value + 1) {
            jvs_top = stack_base;
            js_set_err("js: assignment key evaluation failed");
            return 0;
        }
        if (js_index_top_to_key(&ref->key_off, &ref->key_len) != 0) {
            jvs_top = stack_base;
            return 0;
        }
        jvs_top = stack_base;
        return 1;
    }

    js_set_err("js: assignment target unsupported");
    return 0;
}

void js_load_target(js_target_ref_t *ref) {
    if (ref->kind == JS_NODE_IDENT) {
        if (ref->binding >= 0)
            js_push_from_binding(ref->binding);
        else
            js_push_undef();
        return;
    }

    if (ref->value_tag == JS_VAL_ARR && ref->key_len == 6 &&
        js_str_eq_text(ref->key_off, ref->key_len, "length")) {
        js_push_num((double)jobj_arr_len[ref->obj_idx]);
        return;
    }
    if (ref->kind == JS_NODE_MEMBER && ref->value_tag == JS_VAL_DOMNODE) {
        jsd_dom_member_get(ref->dom_idx, ref->key_off, ref->key_len);
        return;
    }
    if (ref->kind == JS_NODE_MEMBER && ref->value_tag == JS_VAL_STYLE) {
        jsd_style_get(ref->dom_idx, ref->key_off, ref->key_len);
        return;
    }
    if (ref->value_tag == JS_VAL_OBJ || ref->value_tag == JS_VAL_ARR) {
        int property = js_obj_find_prop(ref->obj_idx, ref->key_off, ref->key_len);
        if (property >= 0)
            js_push_from_prop(property);
        else
            js_push_undef();
        return;
    }
    js_push_undef();
}

void js_store_target(js_target_ref_t *ref) {
    int value = jvs_top - 1;
    if (value < 0)
        return;

    if (ref->kind == JS_NODE_IDENT) {
        int binding = ref->binding;
        if (binding < 0) {
            /* The right side may have created the unresolved name first. */
            binding = js_lookup_binding(jsc_cur, ref->name_off, ref->name_len);
            if (binding < 0) {
                /* Sloppy-mode assignment creates a root binding. */
                binding = js_binding_alloc(0, ref->name_off, ref->name_len);
            }
            ref->binding = binding;
        }
        if (binding >= 0)
            js_binding_set_from_top(binding);
        js_pop();
        return;
    }

    if (ref->kind == JS_NODE_MEMBER) {
        serial_printf("[c2] member-set: tag=%d dom=%d klen=%d\n", ref->value_tag, ref->dom_idx,
                      ref->key_len);
    }
    if (ref->value_tag == JS_VAL_ARR && ref->key_len == 6 &&
        js_str_eq_text(ref->key_off, ref->key_len, "length")) {
        js_set_err("js: array length assignment unsupported");
        js_pop();
        return;
    }
    if (ref->kind == JS_NODE_MEMBER && ref->value_tag == JS_VAL_STYLE) {
        char value_text[256];
        int value_len = js_to_string_at(value, value_text, 256);
        jsd_style_set(ref->dom_idx, ref->key_off, ref->key_len, value_text, value_len);
    } else if (ref->kind == JS_NODE_MEMBER && ref->value_tag == JS_VAL_DOMNODE) {
        jsd_dom_member_set(ref->dom_idx, ref->key_off, ref->key_len);
    } else if (ref->value_tag == JS_VAL_OBJ || ref->value_tag == JS_VAL_ARR) {
        unsigned int array_index = 0u;
        int array_index_status = 0;
        if (ref->value_tag == JS_VAL_ARR) {
            array_index_status = js_array_index_from_key(ref->key_off, ref->key_len, &array_index);
        }
        int property = js_obj_set_prop_from_top(ref->obj_idx, ref->key_off, ref->key_len);
        if (property >= 0 && array_index_status > 0) {
            if (array_index >= jobj_arr_len[ref->obj_idx]) {
                jobj_arr_len[ref->obj_idx] = array_index + 1u;
            }
        }
    }
    js_pop();
}

void js_eval_assign(int node) {
    int op = jn_a[node];
    int lhs = jn_b[node];
    int rhs = jn_c[node];
    int stack_base = jvs_top;
    js_target_ref_t target;
    if (!js_resolve_target(lhs, &target)) {
        jvs_top = stack_base;
        return;
    }
    if (op == JS_TOK_ASSIGN) {
        js_eval_expr(rhs);
        if (js_last_error[0] != 0 || jvs_top != stack_base + 1) {
            if (js_last_error[0] == 0) {
                js_set_err("js: assignment value stack imbalance");
            }
            jvs_top = stack_base;
            return;
        }
        /* duplicate top so assignment leaves the value on the stack */
        if (js_copy_top_from(jvs_top - 1) != 0) {
            jvs_top = stack_base;
            return;
        }
        js_store_target(&target);
        return;
    }
    /* Resolve the reference once, then load and store through that record. */
    js_load_target(&target);
    if (js_last_error[0] != 0 || jvs_top != stack_base + 1) {
        if (js_last_error[0] == 0) {
            js_set_err("js: assignment load stack imbalance");
        }
        jvs_top = stack_base;
        return;
    }
    js_eval_expr(rhs);
    if (js_last_error[0] != 0 || jvs_top != stack_base + 2) {
        if (js_last_error[0] == 0) {
            js_set_err("js: assignment value stack imbalance");
        }
        jvs_top = stack_base;
        return;
    }
    int a = jvs_top - 2;
    int b = jvs_top - 1;
    if (op == JS_TOK_PLUS_EQ && (jvs_tag[a] == JS_VAL_STR || jvs_tag[b] == JS_VAL_STR)) {
        js_concat_at(a, b);
        if (js_last_error[0] != 0) {
            jvs_top = stack_base;
            return;
        }
        if (js_copy_top_from(jvs_top - 1) != 0) {
            jvs_top = stack_base;
            return;
        }
        js_store_target(&target);
        return;
    }
    double na = js_to_number_at(a);
    double nb = js_to_number_at(b);
    double r = na;
    if (op == JS_TOK_PLUS_EQ)
        r = na + nb;
    else if (op == JS_TOK_MINUS_EQ)
        r = na - nb;
    else if (op == JS_TOK_STAR_EQ)
        r = na * nb;
    else if (op == JS_TOK_SLASH_EQ)
        r = na / nb;
    else if (op == JS_TOK_PERCENT_EQ)
        r = fmod(na, nb);
    jvs_top = a;
    js_push_num(r);
    if (js_copy_top_from(jvs_top - 1) != 0) {
        jvs_top = stack_base;
        return;
    }
    js_store_target(&target);
}

void js_eval_bin(int node) {
    int op = jn_a[node];
    int l = jn_b[node];
    int r = jn_c[node];
    int expr_stack_base = jvs_top;
    /* Short-circuit operators evaluate one side first. */
    if (op == JS_TOK_AND_AND) {
        js_eval_expr(l);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
            return;
        }
        if (!js_to_bool_at(jvs_top - 1))
            return;
        jvs_top = expr_stack_base;
        js_eval_expr(r);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
        }
        return;
    }
    if (op == JS_TOK_OR_OR) {
        js_eval_expr(l);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
            return;
        }
        if (js_to_bool_at(jvs_top - 1))
            return;
        jvs_top = expr_stack_base;
        js_eval_expr(r);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
        }
        return;
    }
    js_eval_expr(l);
    if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
        jvs_top = expr_stack_base;
        return;
    }
    js_eval_expr(r);
    if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 2) {
        jvs_top = expr_stack_base;
        return;
    }
    int a = jvs_top - 2;
    int b = jvs_top - 1;
    /* + with any string -> string concat */
    if (op == JS_TOK_PLUS && (jvs_tag[a] == JS_VAL_STR || jvs_tag[b] == JS_VAL_STR)) {
        js_concat_at(a, b);
        if (js_last_error[0] != 0)
            jvs_top = expr_stack_base;
        return;
    }
    if (op == JS_TOK_EQ_EQ || op == JS_TOK_EQ) {
        int eq = (op == JS_TOK_EQ_EQ) ? js_strict_eq_at(a, b) : js_eq_at(a, b);
        jvs_top = a;
        js_push_bool(eq);
        return;
    }
    if (op == JS_TOK_NEQ_EQ || op == JS_TOK_NEQ) {
        int eq = (op == JS_TOK_NEQ_EQ) ? js_strict_eq_at(a, b) : js_eq_at(a, b);
        jvs_top = a;
        js_push_bool(!eq);
        return;
    }
    if ((op == JS_TOK_LT || op == JS_TOK_GT || op == JS_TOK_LE || op == JS_TOK_GE) &&
        jvs_tag[a] == JS_VAL_STR && jvs_tag[b] == JS_VAL_STR) {
        int string_order = js_string_compare_at(a, b);
        int string_result = 0;
        if (op == JS_TOK_LT)
            string_result = string_order < 0;
        else if (op == JS_TOK_GT)
            string_result = string_order > 0;
        else if (op == JS_TOK_LE)
            string_result = string_order <= 0;
        else if (op == JS_TOK_GE)
            string_result = string_order >= 0;
        jvs_top = a;
        js_push_bool(string_result);
        return;
    }
    double na = js_to_number_at(a);
    double nb = js_to_number_at(b);
    double v = 0.0;
    int as_bool = 0;
    int bv = 0;
    if (op == JS_TOK_PLUS)
        v = na + nb;
    else if (op == JS_TOK_MINUS)
        v = na - nb;
    else if (op == JS_TOK_STAR)
        v = na * nb;
    else if (op == JS_TOK_SLASH)
        v = na / nb;
    else if (op == JS_TOK_PERCENT)
        v = fmod(na, nb);
    else if (op == JS_TOK_LT) {
        as_bool = 1;
        bv = na < nb;
    } else if (op == JS_TOK_GT) {
        as_bool = 1;
        bv = na > nb;
    } else if (op == JS_TOK_LE) {
        as_bool = 1;
        bv = na <= nb;
    } else if (op == JS_TOK_GE) {
        as_bool = 1;
        bv = na >= nb;
    }
    jvs_top = a;
    if (as_bool)
        js_push_bool(bv);
    else
        js_push_num(v);
}

void js_eval_unary(int node) {
    int op = jn_a[node];
    int operand = jn_b[node];
    int expr_stack_base = jvs_top;
    js_eval_expr(operand);
    if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
        jvs_top = expr_stack_base;
        return;
    }
    int t = jvs_top - 1;
    if (op == JS_TOK_NOT) {
        int b = !js_to_bool_at(t);
        jvs_top = t;
        js_push_bool(b);
        return;
    }
    if (op == JS_TOK_MINUS) {
        double v = -js_to_number_at(t);
        jvs_top = t;
        js_push_num(v);
        return;
    }
    if (op == JS_TOK_PLUS) {
        double v = js_to_number_at(t);
        jvs_top = t;
        js_push_num(v);
        return;
    }
    if (op == JS_TOK_KW_TYPEOF) {
        char *s = "undefined";
        int tag = jvs_tag[t];
        if (tag == JS_VAL_NUM)
            s = "number";
        else if (tag == JS_VAL_STR)
            s = "string";
        else if (tag == JS_VAL_BOOL)
            s = "boolean";
        else if (tag == JS_VAL_NULL)
            s = "object";
        else if (tag == JS_VAL_FUNC || tag == JS_VAL_NATIVE)
            s = "function";
        else if (tag == JS_VAL_OBJ || tag == JS_VAL_ARR || tag == JS_VAL_DOMNODE)
            s = "object";
        int sl = 0;
        while (s[sl])
            sl = sl + 1;
        int off = js_str_intern(s, sl);
        if (off < 0) {
            jvs_top = expr_stack_base;
            return;
        }
        jvs_top = t;
        js_push_str(off, sl);
        return;
    }
}

void js_eval_inc(int node, int post) {
    int op = jn_a[node];
    int operand = jn_b[node];
    int expr_stack_base = jvs_top;
    if (jn_kind[operand] != JS_NODE_IDENT) {
        js_set_err("js: ++/-- target must be identifier");
        return;
    }
    int o = jn_a[operand];
    int l = jn_b[operand];
    int b = js_lookup_binding(jsc_cur, o, l);
    if (b < 0) {
        js_set_err("js: undefined variable in ++/--");
        return;
    }
    double cur =
        (jb_tag[b] == JS_VAL_NUM) ? jb_num[b] : (jb_tag[b] == JS_VAL_BOOL ? jb_num[b] : 0.0);
    double next = (op == JS_TOK_PLUS_PLUS) ? cur + 1.0 : cur - 1.0;
    if (post)
        js_push_num(cur);
    else
        js_push_num(next);
    if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
        jvs_top = expr_stack_base;
        return;
    }
    jb_tag[b] = JS_VAL_NUM;
    jb_num[b] = next;
}

void js_eval_expr(int node) {
    if (node < 0) {
        js_push_undef();
        return;
    }
    if (js_last_error[0] != 0)
        return;
    int expr_stack_base = jvs_top;
    /* Every expression produces one value. Refuse before evaluating any
     * side effects when the caller cannot accept that result. */
    if (expr_stack_base >= MAX_JS_VS) {
        js_set_err("js: value stack overflow");
        return;
    }
    int k = jn_kind[node];
    if (k == JS_NODE_NUM) {
        js_push_num(jn_num[node]);
        return;
    }
    if (k == JS_NODE_STR) {
        js_push_str(jn_a[node], jn_b[node]);
        return;
    }
    if (k == JS_NODE_BOOL) {
        js_push_bool(jn_a[node]);
        return;
    }
    if (k == JS_NODE_NULL) {
        js_push_null();
        return;
    }
    if (k == JS_NODE_UNDEF) {
        js_push_undef();
        return;
    }
    if (k == JS_NODE_IDENT) {
        int o = jn_a[node];
        int l = jn_b[node];
        int b = js_lookup_binding(jsc_cur, o, l);
        if (b < 0) {
            js_push_undef();
            return;
        }
        js_push_from_binding(b);
        return;
    }
    if (k == JS_NODE_BIN) {
        js_eval_bin(node);
        return;
    }
    if (k == JS_NODE_UNARY) {
        js_eval_unary(node);
        return;
    }
    if (k == JS_NODE_ASSIGN) {
        js_eval_assign(node);
        return;
    }
    if (k == JS_NODE_PRE_INC) {
        js_eval_inc(node, 0);
        return;
    }
    if (k == JS_NODE_POST_INC) {
        js_eval_inc(node, 1);
        return;
    }
    if (k == JS_NODE_COND) {
        js_eval_expr(jn_a[node]);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
            return;
        }
        int b = js_to_bool_at(jvs_top - 1);
        jvs_top = expr_stack_base;
        if (b)
            js_eval_expr(jn_b[node]);
        else
            js_eval_expr(jn_c[node]);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
        }
        return;
    }
    if (k == JS_NODE_CALL) {
        js_eval_call(node);
        return;
    }
    if (k == JS_NODE_FUNC_EXPR) {
        int fn = js_alloc_function(jn_c[node], jn_d[node], jsc_cur);
        if (fn < 0)
            return;
        js_push_func(fn);
        return;
    }
    if (k == JS_NODE_ARR_LIT) {
        int o = js_alloc_object(1);
        if (o < 0)
            return;
        int e = jn_a[node];
        int i = 0;
        char keybuf[16];
        while (e >= 0) {
            js_eval_expr(e);
            if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
                jvs_top = expr_stack_base;
                return;
            }
            int kn = js_format_int(i, keybuf);
            int koff = js_str_intern(keybuf, kn);
            if (koff < 0) {
                js_set_err("js: string pool full");
                jvs_top = expr_stack_base;
                return;
            }
            js_obj_set_prop_from_top(o, koff, kn);
            if (js_last_error[0] != 0) {
                jvs_top = expr_stack_base;
                return;
            }
            jvs_top = expr_stack_base;
            i = i + 1;
            e = jn_next[e];
        }
        jobj_arr_len[o] = i;
        js_push_arr(o);
        return;
    }
    if (k == JS_NODE_OBJ_LIT) {
        int o = js_alloc_object(0);
        if (o < 0)
            return;
        int prop = jn_a[node];
        while (prop >= 0) {
            int koff = jn_a[prop];
            int klen = jn_b[prop];
            int val = jn_c[prop];
            js_eval_expr(val);
            if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
                jvs_top = expr_stack_base;
                return;
            }
            js_obj_set_prop_from_top(o, koff, klen);
            if (js_last_error[0] != 0) {
                jvs_top = expr_stack_base;
                return;
            }
            jvs_top = expr_stack_base;
            prop = jn_next[prop];
        }
        js_push_obj(o);
        return;
    }
    if (k == JS_NODE_MEMBER) {
        js_eval_expr(jn_a[node]);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
            return;
        }
        int t = jvs_top - 1;
        int koff = jn_b[node];
        int klen = jn_c[node];
        int tag = jvs_tag[t];
        /* arrays expose .length */
        if (tag == JS_VAL_ARR && klen == 6 && js_str_eq_text(koff, klen, "length")) {
            double n = (double)jobj_arr_len[jvs_obj_idx[t]];
            jvs_top = t;
            js_push_num(n);
            return;
        }
        if (tag == JS_VAL_DOMNODE) {
            int dom_idx = jvs_dom_idx[t];
            jvs_top = t;
            jsd_dom_member_get(dom_idx, koff, klen);
            return;
        }
        if (tag == JS_VAL_STYLE) {
            int dom_idx = jvs_dom_idx[t];
            jvs_top = t;
            jsd_style_get(dom_idx, koff, klen);
            return;
        }
        if (tag == JS_VAL_OBJ || tag == JS_VAL_ARR) {
            int p = js_obj_find_prop(jvs_obj_idx[t], koff, klen);
            jvs_top = t;
            if (p >= 0)
                js_push_from_prop(p);
            else
                js_push_undef();
            return;
        }
        jvs_top = t;
        js_push_undef();
        return;
    }
    if (k == JS_NODE_INDEX) {
        js_eval_expr(jn_a[node]);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
            return;
        }
        int obj_top = jvs_top - 1;
        int object_tag = jvs_tag[obj_top];
        js_eval_expr(jn_b[node]);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 2) {
            jvs_top = expr_stack_base;
            return;
        }
        int koff;
        int klen;
        if (js_index_top_to_key(&koff, &klen) != 0) {
            jvs_top = expr_stack_base;
            return;
        }
        int tag = object_tag;
        int oi = jvs_obj_idx[obj_top];
        jvs_top = obj_top;
        if (tag == JS_VAL_OBJ || tag == JS_VAL_ARR) {
            if (tag == JS_VAL_ARR && klen == 6 && js_str_eq_text(koff, klen, "length")) {
                js_push_num((double)jobj_arr_len[oi]);
                return;
            }
            int p = js_obj_find_prop(oi, koff, klen);
            if (p >= 0)
                js_push_from_prop(p);
            else
                js_push_undef();
            return;
        }
        js_push_undef();
        return;
    }
    js_set_err("js: unsupported expression");
    jvs_top = expr_stack_base;
}

/* statements */
void js_exec_block(int block_node) {
    if (block_node < 0)
        return;
    int s = jn_a[block_node];
    while (s >= 0 && js_ctrl_signal == 0 && js_last_error[0] == 0) {
        js_eval_stmt(s);
        s = jn_next[s];
    }
}

void js_eval_stmt(int node) {
    if (node < 0)
        return;
    if (js_last_error[0] != 0)
        return;
    int k = jn_kind[node];
    if (k == JS_NODE_BLOCK) {
        js_exec_block(node);
        return;
    }
    if (k == JS_NODE_EXPR_STMT) {
        int expr_stack_base = jvs_top;
        js_eval_expr(jn_a[node]);
        jvs_top = expr_stack_base;
        return;
    }
    if (k == JS_NODE_VAR_DECL) {
        int d = jn_a[node];
        while (d >= 0) {
            int o = jn_a[d];
            int l = jn_b[d];
            int init = jn_c[d];
            int b = js_lookup_binding_in_scope(jsc_cur, o, l);
            if (b < 0)
                b = js_binding_alloc(jsc_cur, o, l);
            if (b < 0)
                return;
            if (init >= 0 && b >= 0) {
                int expr_stack_base = jvs_top;
                js_eval_expr(init);
                if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
                    jvs_top = expr_stack_base;
                    return;
                }
                js_binding_set_from_top(b);
                jvs_top = expr_stack_base;
            }
            d = jn_next[d];
        }
        return;
    }
    if (k == JS_NODE_IF) {
        int expr_stack_base = jvs_top;
        js_eval_expr(jn_a[node]);
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
            return;
        }
        int b = js_to_bool_at(jvs_top - 1);
        jvs_top = expr_stack_base;
        if (b)
            js_eval_stmt(jn_b[node]);
        else if (jn_c[node] >= 0)
            js_eval_stmt(jn_c[node]);
        return;
    }
    if (k == JS_NODE_WHILE) {
        int guard = 0;
        while (guard < 100000) {
            int expr_stack_base = jvs_top;
            js_eval_expr(jn_a[node]);
            if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
                jvs_top = expr_stack_base;
                return;
            }
            int b = js_to_bool_at(jvs_top - 1);
            jvs_top = expr_stack_base;
            if (!b)
                break;
            js_eval_stmt(jn_b[node]);
            if (js_ctrl_signal == 1) {
                js_ctrl_signal = 0;
                break;
            }
            if (js_ctrl_signal == 2) {
                js_ctrl_signal = 0;
            }
            if (js_ctrl_signal == 3)
                break;
            if (js_last_error[0] != 0)
                break;
            guard = guard + 1;
        }
        if (guard >= 100000)
            js_set_err("js: while loop iteration cap reached");
        return;
    }
    if (k == JS_NODE_FOR) {
        if (jn_a[node] >= 0)
            js_eval_stmt(jn_a[node]);
        if (js_last_error[0] != 0)
            return;
        int guard = 0;
        while (guard < 100000) {
            int b = 1;
            if (jn_b[node] >= 0) {
                int expr_stack_base = jvs_top;
                js_eval_expr(jn_b[node]);
                if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
                    jvs_top = expr_stack_base;
                    return;
                }
                b = js_to_bool_at(jvs_top - 1);
                jvs_top = expr_stack_base;
            }
            if (!b)
                break;
            js_eval_stmt(jn_d[node]);
            if (js_ctrl_signal == 1) {
                js_ctrl_signal = 0;
                break;
            }
            if (js_ctrl_signal == 2) {
                js_ctrl_signal = 0;
            }
            if (js_ctrl_signal == 3)
                break;
            if (js_last_error[0] != 0)
                break;
            if (jn_c[node] >= 0) {
                int expr_stack_base = jvs_top;
                js_eval_expr(jn_c[node]);
                jvs_top = expr_stack_base;
                if (js_last_error[0] != 0)
                    return;
            }
            guard = guard + 1;
        }
        if (guard >= 100000)
            js_set_err("js: for loop iteration cap reached");
        return;
    }
    if (k == JS_NODE_BREAK) {
        js_ctrl_signal = 1;
        return;
    }
    if (k == JS_NODE_CONTINUE) {
        js_ctrl_signal = 2;
        return;
    }
    if (k == JS_NODE_RETURN) {
        int expr_stack_base = jvs_top;
        if (jn_a[node] >= 0)
            js_eval_expr(jn_a[node]);
        else
            js_push_undef();
        if (js_last_error[0] != 0 || jvs_top != expr_stack_base + 1) {
            jvs_top = expr_stack_base;
            return;
        }
        js_ctrl_signal = 3;
        return;
    }
    if (k == JS_NODE_FUNC_DECL) {
        int fn = js_alloc_function(jn_c[node], jn_d[node], jsc_cur);
        if (fn < 0)
            return;
        int o = jn_a[node];
        int l = jn_b[node];
        if (o >= 0 && l > 0) {
            int b = js_lookup_binding_in_scope(jsc_cur, o, l);
            if (b < 0)
                b = js_binding_alloc(jsc_cur, o, l);
            if (b >= 0) {
                jb_tag[b] = JS_VAL_FUNC;
                jb_num[b] = 0.0;
                jb_obj_idx[b] = fn;
            }
        }
        return;
    }
}

void js_exec_program(int root) {
    if (root < 0)
        return;
    /* Allocate (or re-use) the root scope. */
    if (jsc_top == 0)
        jsc_cur = js_scope_enter(-1);
    int s = jn_a[root];
    while (s >= 0 && js_last_error[0] == 0) {
        js_eval_stmt(s);
        if (js_ctrl_signal == 3)
            break; /* top-level return is rare but safe */
        s = jn_next[s];
    }
}
