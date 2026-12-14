/**
 * @file cupiddis_raw.cc
 * @brief Read and validate CupidDis raw-image maps.
 *
 * Reads map records and checks ranges, instruction starts, and control
 * transfers against the 16- or 32-bit image.
 */

#include "cupiddis_internal.h"

static void dis_zero_raw_map(ctool_dis_raw_map_t *map) {
    map->image_size = 0u;
    map->base_address = 0u;
    map->ranges = (const ctool_dis_raw_range_t *)0;
    map->range_count = 0u;
    map->edges = (const ctool_dis_raw_edge_t *)0;
    map->edge_count = 0u;
    map->edge_metadata_present = CTOOL_FALSE;
}

static int dis_map_parse_u32(const char *text, ctool_u32 size, ctool_u32 *value_out) {
    ctool_u32 base = 10u;
    ctool_u32 value = 0u;
    ctool_u32 index = 0u;
    if (text == (const char *)0 || size == 0u || value_out == (ctool_u32 *)0) {
        return 0;
    }
    if (size >= 2u && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16u;
        index = 2u;
        if (index == size) {
            return 0;
        }
    }
    while (index < size) {
        ctool_u32 digit;
        char character = text[index];
        if (character >= '0' && character <= '9') {
            digit = (ctool_u32)(character - '0');
        } else if (character >= 'a' && character <= 'f') {
            digit = 10u + (ctool_u32)(character - 'a');
        } else if (character >= 'A' && character <= 'F') {
            digit = 10u + (ctool_u32)(character - 'A');
        } else {
            return 0;
        }
        if (digit >= base || value > (4294967295u - digit) / base) {
            return 0;
        }
        value = value * base + digit;
        index++;
    }
    *value_out = value;
    return 1;
}

static int dis_map_span_equal(ctool_string_t span, const char *text) {
    ctool_u32 index = 0u;
    while (text[index] != '\0') {
        if (index >= span.size || span.data[index] != text[index]) {
            return 0;
        }
        index++;
    }
    return index == span.size ? 1 : 0;
}

static int dis_map_tokenize_line(const char *line, ctool_u32 line_size, ctool_string_t *tokens,
                                 ctool_u32 token_capacity, ctool_u32 *token_count_out) {
    ctool_u32 cursor = 0u;
    ctool_u32 count = 0u;
    while (cursor < line_size) {
        ctool_u32 start;
        while (cursor < line_size && (line[cursor] == ' ' || line[cursor] == '\t')) {
            cursor++;
        }
        if (cursor == line_size) {
            break;
        }
        if (count == token_capacity) {
            return 0;
        }
        start = cursor;
        while (cursor < line_size && line[cursor] != ' ' && line[cursor] != '\t') {
            cursor++;
        }
        tokens[count].data = line + start;
        tokens[count].size = cursor - start;
        count++;
    }
    *token_count_out = count;
    return 1;
}

static int dis_map_kind(ctool_string_t token, ctool_dis_raw_range_kind_t *kind_out) {
    if (dis_map_span_equal(token, "code16")) {
        *kind_out = CTOOL_DIS_RAW_RANGE_CODE16;
        return 1;
    }
    if (dis_map_span_equal(token, "code32")) {
        *kind_out = CTOOL_DIS_RAW_RANGE_CODE32;
        return 1;
    }
    if (dis_map_span_equal(token, "data")) {
        *kind_out = CTOOL_DIS_RAW_RANGE_DATA;
        return 1;
    }
    return 0;
}

static int dis_map_edge_kind(ctool_string_t token, ctool_dis_raw_edge_kind_t *kind_out) {
    if (dis_map_span_equal(token, "relative")) {
        *kind_out = CTOOL_DIS_RAW_EDGE_RELATIVE;
        return 1;
    }
    if (dis_map_span_equal(token, "far")) {
        *kind_out = CTOOL_DIS_RAW_EDGE_FAR;
        return 1;
    }
    if (dis_map_span_equal(token, "indirect")) {
        *kind_out = CTOOL_DIS_RAW_EDGE_INDIRECT;
        return 1;
    }
    return 0;
}

static int dis_map_edge_class(ctool_string_t token, ctool_dis_raw_edge_class_t *class_out) {
    if (dis_map_span_equal(token, "local")) {
        *class_out = CTOOL_DIS_RAW_EDGE_LOCAL;
        return 1;
    }
    if (dis_map_span_equal(token, "external")) {
        *class_out = CTOOL_DIS_RAW_EDGE_EXTERNAL;
        return 1;
    }
    if (dis_map_span_equal(token, "unprovable")) {
        *class_out = CTOOL_DIS_RAW_EDGE_UNPROVABLE;
        return 1;
    }
    return 0;
}

static int dis_map_u32_or_none(ctool_string_t token, ctool_u32 *value_out) {
    if (dis_map_span_equal(token, "-")) {
        *value_out = CTOOL_DIS_RAW_EDGE_NO_TARGET;
        return 1;
    }
    return dis_map_parse_u32(token.data, token.size, value_out);
}

static int dis_map_mode_or_unknown(ctool_string_t token, ctool_x86_mode_t *mode_out) {
    ctool_u32 value;
    if (dis_map_span_equal(token, "unknown")) {
        *mode_out = (ctool_x86_mode_t)0;
        return 1;
    }
    if (!dis_map_parse_u32(token.data, token.size, &value) || (value != 16u && value != 32u)) {
        return 0;
    }
    *mode_out = (ctool_x86_mode_t)value;
    return 1;
}

ctool_status_t ctool_dis_parse_raw_map(ctool_job_t *job, ctool_bytes_t input,
                                       ctool_dis_raw_map_t *map_out, const char **message_out) {
    const char *contents = (const char *)input.data;
    ctool_u32 contents_size = input.size;
    ctool_u32 cursor = 0u;
    ctool_bool have_schema = CTOOL_FALSE;
    ctool_bool schema_v2 = CTOOL_FALSE;
    ctool_bool have_size = CTOOL_FALSE;
    ctool_bool have_base = CTOOL_FALSE;
    ctool_bool have_edge_count = CTOOL_FALSE;
    ctool_u32 expected_size = 0u;
    ctool_u32 expected_edge_count = 0u;
    ctool_u32 base = 0u;
    ctool_dis_raw_range_t *ranges = (ctool_dis_raw_range_t *)0;
    ctool_u32 range_count = 0u;
    ctool_u32 range_capacity = 0u;
    ctool_dis_raw_edge_t *edges = (ctool_dis_raw_edge_t *)0;
    ctool_u32 edge_count = 0u;
    ctool_u32 edge_capacity = 0u;
    ctool_arena_t *arena;
    ctool_arena_mark_t mark;
    ctool_status_t status = CTOOL_ERR_INPUT;
    ctool_status_t rewind_status;
    if (map_out != (ctool_dis_raw_map_t *)0) {
        dis_zero_raw_map(map_out);
    }
    if (message_out != (const char **)0) {
        *message_out = "invalid raw range map request";
    }
    if (job == (ctool_job_t *)0 || map_out == (ctool_dis_raw_map_t *)0 ||
        message_out == (const char **)0 ||
        (input.data == (const ctool_u8 *)0 && input.size != 0u)) {
        return CTOOL_ERR_INVALID_ARGUMENT;
    }
    if (input.size > CTOOL_DIS_RAW_MAP_MAX_BYTES) {
        *message_out = "raw range map exceeds the host limit";
        return CTOOL_ERR_LIMIT;
    }
    arena = ctool_job_arena(job);
    mark = ctool_arena_mark(arena);
    /* Count record slots without interpreting grammar twice. Invalid lines are
     * diagnosed in source order by the parsing pass below. */
    while (cursor < contents_size) {
        ctool_u32 start = cursor;
        ctool_u32 length;
        ctool_string_t tokens[8];
        ctool_u32 count = 0u;
        while (cursor < contents_size && contents[cursor] != '\n') {
            cursor++;
        }
        length = cursor - start;
        if (length != 0u && contents[start + length - 1u] == '\r') {
            length--;
        }
        if (cursor < contents_size) {
            cursor++;
        }
        if (dis_map_tokenize_line(contents + start, length, tokens, 8u, &count) && count != 0u) {
            if (dis_map_span_equal(tokens[0], "range")) {
                range_capacity++;
            } else if (dis_map_span_equal(tokens[0], "edge")) {
                edge_capacity++;
            }
        }
    }
    if (range_capacity != 0u) {
        status = ctool_arena_alloc_zero(arena, range_capacity, (ctool_u32)sizeof(*ranges),
                                        (ctool_u32)sizeof(ctool_u32), (void **)&ranges);
        if (status != CTOOL_OK) {
            *message_out = "raw range map exceeds the host limit";
            goto done;
        }
    }
    if (edge_capacity != 0u) {
        status = ctool_arena_alloc_zero(arena, edge_capacity, (ctool_u32)sizeof(*edges),
                                        (ctool_u32)sizeof(ctool_u32), (void **)&edges);
        if (status != CTOOL_OK) {
            *message_out = "raw range map exceeds the host limit";
            goto done;
        }
    }
    cursor = 0u;
    status = CTOOL_ERR_INPUT;
    while (cursor < contents_size) {
        ctool_u32 line_start = cursor;
        ctool_u32 line_size;
        ctool_string_t tokens[8];
        ctool_u32 token_count = 0u;
        while (cursor < contents_size && contents[cursor] != '\n') {
            cursor++;
        }
        line_size = cursor - line_start;
        if (line_size != 0u && contents[line_start + line_size - 1u] == '\r') {
            line_size--;
        }
        if (cursor < contents_size) {
            cursor++;
        }
        if (!dis_map_tokenize_line(contents + line_start, line_size, tokens, 8u, &token_count) ||
            token_count == 0u) {
            *message_out = "raw range map contains an invalid line";
            goto done;
        }
        if (have_schema == CTOOL_FALSE) {
            if (token_count != 1u || (!dis_map_span_equal(tokens[0], "cupid.raw-map.v1") &&
                                      !dis_map_span_equal(tokens[0], "cupid.raw-map.v2"))) {
                *message_out = "raw range map has an unsupported schema";
                goto done;
            }
            schema_v2 =
                dis_map_span_equal(tokens[0], "cupid.raw-map.v2") ? CTOOL_TRUE : CTOOL_FALSE;
            have_schema = CTOOL_TRUE;
            continue;
        }
        if (dis_map_span_equal(tokens[0], "size")) {
            if (token_count != 2u || have_size == CTOOL_TRUE ||
                !dis_map_parse_u32(tokens[1].data, tokens[1].size, &expected_size) ||
                expected_size == 0u) {
                *message_out = "raw range map requires one nonzero size";
                goto done;
            }
            have_size = CTOOL_TRUE;
            continue;
        }
        if (dis_map_span_equal(tokens[0], "base")) {
            if (token_count != 2u || have_base == CTOOL_TRUE ||
                !dis_map_parse_u32(tokens[1].data, tokens[1].size, &base)) {
                *message_out = "raw range map requires one base address";
                goto done;
            }
            have_base = CTOOL_TRUE;
            continue;
        }
        if (dis_map_span_equal(tokens[0], "edges")) {
            if (schema_v2 == CTOOL_FALSE || token_count != 2u || have_edge_count == CTOOL_TRUE ||
                !dis_map_parse_u32(tokens[1].data, tokens[1].size, &expected_edge_count)) {
                *message_out = "raw range map v2 requires one edge count";
                goto done;
            }
            have_edge_count = CTOOL_TRUE;
            continue;
        }
        if (dis_map_span_equal(tokens[0], "range")) {
            ctool_dis_raw_range_t range;
            if (token_count != 3u ||
                !dis_map_parse_u32(tokens[1].data, tokens[1].size, &range.offset)) {
                *message_out = "raw range map contains an invalid range start";
                goto done;
            }
            if (!dis_map_kind(tokens[2], &range.kind)) {
                *message_out = "raw range kind must be code16, code32, or data";
                goto done;
            }
            if (range_count != 0u && range.offset <= ranges[range_count - 1u].offset) {
                *message_out = "raw range starts must increase";
                goto done;
            }
            if (range_count == 4294967295u) {
                *message_out = "raw range map has too many ranges";
                goto done;
            }
            if (range_count >= range_capacity) {
                *message_out = "raw range map has too many ranges";
                goto done;
            }
            ranges[range_count++] = range;
            continue;
        }
        if (dis_map_span_equal(tokens[0], "edge")) {
            ctool_dis_raw_edge_t edge;
            if (schema_v2 == CTOOL_FALSE || token_count != 8u ||
                !dis_map_parse_u32(tokens[1].data, tokens[1].size, &edge.source_offset)) {
                *message_out = "raw range map contains an invalid edge source";
                goto done;
            }
            if (!dis_map_edge_kind(tokens[2], &edge.kind)) {
                *message_out = "raw edge kind must be relative, far, or indirect";
                goto done;
            }
            if (!dis_map_edge_class(tokens[3], &edge.class_id)) {
                *message_out = "raw edge class must be local, external, or unprovable";
                goto done;
            }
            if (!dis_map_u32_or_none(tokens[4], &edge.target_offset) ||
                !dis_map_u32_or_none(tokens[5], &edge.target_address) ||
                !dis_map_mode_or_unknown(tokens[6], &edge.target_mode) ||
                !dis_map_u32_or_none(tokens[7], &edge.target_segment)) {
                *message_out = "raw range map contains an invalid edge target";
                goto done;
            }
            if ((edge.class_id == CTOOL_DIS_RAW_EDGE_LOCAL &&
                 (dis_map_span_equal(tokens[4], "-") || dis_map_span_equal(tokens[5], "-") ||
                  dis_map_span_equal(tokens[6], "unknown") ||
                  dis_map_span_equal(tokens[7], "-"))) ||
                (edge.class_id == CTOOL_DIS_RAW_EDGE_EXTERNAL &&
                 (!dis_map_span_equal(tokens[4], "-") || dis_map_span_equal(tokens[5], "-") ||
                  dis_map_span_equal(tokens[6], "unknown") ||
                  dis_map_span_equal(tokens[7], "-"))) ||
                (edge.class_id == CTOOL_DIS_RAW_EDGE_UNPROVABLE &&
                 (!dis_map_span_equal(tokens[4], "-") || !dis_map_span_equal(tokens[5], "-") ||
                  !dis_map_span_equal(tokens[6], "unknown") ||
                  !dis_map_span_equal(tokens[7], "-")))) {
                *message_out = "raw range map edge fields disagree with their class";
                goto done;
            }
            if (edge_count != 0u && edge.source_offset <= edges[edge_count - 1u].source_offset) {
                *message_out = "raw edge sources must increase without overlap";
                goto done;
            }
            if (edge_count == 4294967295u) {
                *message_out = "raw range map has too many edges";
                goto done;
            }
            if (edge_count >= edge_capacity) {
                *message_out = "raw range map has too many edges";
                goto done;
            }
            edges[edge_count++] = edge;
            continue;
        }
        *message_out = "raw range map contains an unknown record";
        goto done;
    }
    if (have_schema == CTOOL_FALSE) {
        *message_out = "raw range map has an unsupported schema";
        goto done;
    }
    if (have_size == CTOOL_FALSE) {
        *message_out = "raw range map requires one size";
        goto done;
    }
    if (have_base == CTOOL_FALSE) {
        *message_out = "raw range map requires one base address";
        goto done;
    }
    if (schema_v2 == CTOOL_TRUE && have_edge_count == CTOOL_FALSE) {
        *message_out = "raw range map v2 requires one edge count";
        goto done;
    }
    if (schema_v2 == CTOOL_FALSE && edge_count != 0u) {
        *message_out = "raw range map v1 cannot contain edge records";
        goto done;
    }
    if (schema_v2 == CTOOL_TRUE && edge_count != expected_edge_count) {
        *message_out = "raw range map edge count does not match its records";
        goto done;
    }
    if (range_count == 0u) {
        *message_out = "raw range map requires at least one range";
        goto done;
    }
    if (ranges[0].offset != 0u) {
        *message_out = "raw range map must start at offset zero";
        goto done;
    }
    if (ranges[range_count - 1u].offset >= expected_size) {
        *message_out = "raw range start is outside the mapped image";
        goto done;
    }
    {
        ctool_u32 edge_index;
        for (edge_index = 0u; edge_index < edge_count; edge_index++) {
            const ctool_dis_raw_edge_t *edge = &edges[edge_index];
            ctool_dis_raw_range_kind_t source_kind = CTOOL_DIS_RAW_RANGE_DATA;
            ctool_u32 range_index;
            if (edge->source_offset >= expected_size) {
                *message_out = "raw edge source is outside the mapped image";
                goto done;
            }
            for (range_index = 0u; range_index < range_count; range_index++) {
                if (ranges[range_index].offset > edge->source_offset) {
                    break;
                }
                source_kind = ranges[range_index].kind;
            }
            if (source_kind == CTOOL_DIS_RAW_RANGE_DATA) {
                *message_out = "raw edge source must be inside code";
                goto done;
            }
            if (edge->class_id == CTOOL_DIS_RAW_EDGE_LOCAL) {
                ctool_dis_raw_range_kind_t target_kind = CTOOL_DIS_RAW_RANGE_DATA;
                if (edge->kind == CTOOL_DIS_RAW_EDGE_INDIRECT ||
                    edge->target_offset == CTOOL_DIS_RAW_EDGE_NO_TARGET ||
                    (edge->target_mode != CTOOL_X86_MODE_16 &&
                     edge->target_mode != CTOOL_X86_MODE_32) ||
                    edge->target_offset >= expected_size ||
                    base > 4294967295u - edge->target_offset ||
                    base + edge->target_offset != edge->target_address) {
                    *message_out = "raw local edge target is inconsistent";
                    goto done;
                }
                for (range_index = 0u; range_index < range_count; range_index++) {
                    if (ranges[range_index].offset > edge->target_offset) {
                        break;
                    }
                    target_kind = ranges[range_index].kind;
                }
                if (target_kind == CTOOL_DIS_RAW_RANGE_DATA ||
                    (target_kind == CTOOL_DIS_RAW_RANGE_CODE16
                         ? CTOOL_X86_MODE_16
                         : CTOOL_X86_MODE_32) != edge->target_mode) {
                    *message_out = "raw local edge target mode disagrees with ranges";
                    goto done;
                }
                if ((edge->kind == CTOOL_DIS_RAW_EDGE_RELATIVE && edge->target_segment != 0u) ||
                    edge->target_segment == CTOOL_DIS_RAW_EDGE_NO_TARGET) {
                    *message_out = "raw local edge segment is inconsistent";
                    goto done;
                }
            } else if (edge->class_id == CTOOL_DIS_RAW_EDGE_EXTERNAL) {
                if (edge->kind == CTOOL_DIS_RAW_EDGE_INDIRECT ||
                    edge->target_offset != CTOOL_DIS_RAW_EDGE_NO_TARGET ||
                    (edge->target_mode != CTOOL_X86_MODE_16 &&
                     edge->target_mode != CTOOL_X86_MODE_32) ||
                    edge->target_segment == CTOOL_DIS_RAW_EDGE_NO_TARGET ||
                    (edge->kind == CTOOL_DIS_RAW_EDGE_RELATIVE && edge->target_segment != 0u)) {
                    *message_out = "raw external edge target is inconsistent";
                    goto done;
                }
                if (edge->target_address >= base && edge->target_address - base < expected_size) {
                    *message_out = "raw external edge target is inside the mapped image";
                    goto done;
                }
            } else if (edge->kind != CTOOL_DIS_RAW_EDGE_INDIRECT ||
                       edge->target_offset != CTOOL_DIS_RAW_EDGE_NO_TARGET ||
                       edge->target_address != CTOOL_DIS_RAW_EDGE_NO_TARGET ||
                       edge->target_mode != (ctool_x86_mode_t)0 ||
                       edge->target_segment != CTOOL_DIS_RAW_EDGE_NO_TARGET) {
                *message_out = "raw unprovable edge target must be unknown";
                goto done;
            }
        }
    }
    map_out->image_size = expected_size;
    map_out->base_address = base;
    map_out->ranges = ranges;
    map_out->range_count = range_count;
    map_out->edges = edges;
    map_out->edge_count = edge_count;
    map_out->edge_metadata_present = schema_v2;
    *message_out = (const char *)0;
    return CTOOL_OK;

done:
    rewind_status = ctool_arena_rewind(arena, mark);
    return rewind_status != CTOOL_OK ? rewind_status : status;
}

ctool_bool dis_x86_mode_valid(ctool_x86_mode_t mode) {
    return mode == CTOOL_X86_MODE_16 || mode == CTOOL_X86_MODE_32 ? CTOOL_TRUE : CTOOL_FALSE;
}

static ctool_bool dis_raw_range_kind_valid(ctool_dis_raw_range_kind_t kind) {
    return kind == CTOOL_DIS_RAW_RANGE_CODE16 || kind == CTOOL_DIS_RAW_RANGE_CODE32 ||
                   kind == CTOOL_DIS_RAW_RANGE_DATA
               ? CTOOL_TRUE
               : CTOOL_FALSE;
}

ctool_x86_mode_t dis_raw_range_mode(ctool_dis_raw_range_kind_t kind) {
    return kind == CTOOL_DIS_RAW_RANGE_CODE16 ? CTOOL_X86_MODE_16 : CTOOL_X86_MODE_32;
}

dis_raw_map_issue_t dis_raw_map_issue(ctool_u32 source_size,
                                             const ctool_dis_raw_range_t *ranges,
                                             ctool_u32 range_count) {
    ctool_u32 index;
    if (range_count == 0u) {
        return DIS_RAW_MAP_NO_RANGES;
    }
    if (ranges == (const ctool_dis_raw_range_t *)0) {
        return DIS_RAW_MAP_MISSING_STORAGE;
    }
    if (source_size == 0u) {
        return DIS_RAW_MAP_EMPTY_INPUT;
    }
    if (range_count > source_size) {
        return DIS_RAW_MAP_TOO_MANY_RANGES;
    }
    if (ranges[0].offset != 0u) {
        return DIS_RAW_MAP_NONZERO_START;
    }
    for (index = 0u; index < range_count; index++) {
        if (dis_raw_range_kind_valid(ranges[index].kind) == CTOOL_FALSE) {
            return DIS_RAW_MAP_INVALID_KIND;
        }
        if (ranges[index].offset >= source_size) {
            return DIS_RAW_MAP_OUTSIDE_INPUT;
        }
        if (index != 0u && ranges[index].offset <= ranges[index - 1u].offset) {
            return DIS_RAW_MAP_UNORDERED;
        }
    }
    return DIS_RAW_MAP_VALID;
}

const char *dis_raw_map_message(dis_raw_map_issue_t issue) {
    switch (issue) {
        case DIS_RAW_MAP_NO_RANGES:
            return "raw range map requires at least one range";
        case DIS_RAW_MAP_MISSING_STORAGE:
            return "raw range map storage is missing";
        case DIS_RAW_MAP_EMPTY_INPUT:
            return "raw range map requires nonempty input";
        case DIS_RAW_MAP_TOO_MANY_RANGES:
            return "raw range map has too many ranges";
        case DIS_RAW_MAP_NONZERO_START:
            return "raw range map must start at offset zero";
        case DIS_RAW_MAP_INVALID_KIND:
            return "raw range kind must be code16, code32, or data";
        case DIS_RAW_MAP_OUTSIDE_INPUT:
            return "raw range start is outside input";
        case DIS_RAW_MAP_UNORDERED:
            return "raw range starts must increase without overlap";
        case DIS_RAW_MAP_VALID:
        default:
            return "raw range map is invalid";
    }
}

static ctool_dis_raw_range_kind_t dis_request_raw_kind_at_offset(const ctool_dis_request_t *request,
                                                                 ctool_u32 offset) {
    ctool_u32 index;
    ctool_dis_raw_range_kind_t kind = CTOOL_DIS_RAW_RANGE_DATA;
    for (index = 0u; index < request->raw_range_count; index++) {
        if (request->raw_ranges[index].offset > offset) {
            break;
        }
        kind = request->raw_ranges[index].kind;
    }
    return kind;
}

static ctool_bool dis_raw_address_inside_image(const ctool_source_t *source, ctool_u32 base_address,
                                               ctool_u32 address) {
    return address >= base_address && address - base_address < source->contents.size ? CTOOL_TRUE
                                                                                     : CTOOL_FALSE;
}

const char *dis_raw_edge_issue(const ctool_source_t *source,
                                      const ctool_dis_request_t *request) {
    ctool_u32 index;
    if (request->raw_edge_metadata_present == CTOOL_FALSE) {
        if (request->raw_edges != (const ctool_dis_raw_edge_t *)0 ||
            request->raw_edge_count != 0u) {
            return "raw control-edge storage requires explicit metadata";
        }
        if ((request->policies & CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES) != 0u) {
            return "source control-edge checks require v2 raw metadata";
        }
        return (const char *)0;
    }
    if (request->raw_mode != CTOOL_DIS_RAW_RANGE_MAP) {
        return "raw control-edge metadata requires a range map";
    }
    if (request->raw_edge_count != 0u && request->raw_edges == (const ctool_dis_raw_edge_t *)0) {
        return "raw control-edge metadata storage is missing";
    }
    if (request->raw_edge_count > source->contents.size) {
        return "raw control-edge metadata has too many rows";
    }
    for (index = 0u; index < request->raw_edge_count; index++) {
        const ctool_dis_raw_edge_t *edge = &request->raw_edges[index];
        ctool_dis_raw_range_kind_t source_kind;
        if (edge->source_offset >= source->contents.size) {
            return "raw control-edge source is outside input";
        }
        if (index != 0u && edge->source_offset <= request->raw_edges[index - 1u].source_offset) {
            return "raw control-edge sources must increase without overlap";
        }
        source_kind = dis_request_raw_kind_at_offset(request, edge->source_offset);
        if (source_kind == CTOOL_DIS_RAW_RANGE_DATA) {
            return "raw control-edge source must be inside code";
        }
        if (edge->kind != CTOOL_DIS_RAW_EDGE_RELATIVE && edge->kind != CTOOL_DIS_RAW_EDGE_FAR &&
            edge->kind != CTOOL_DIS_RAW_EDGE_INDIRECT) {
            return "raw control-edge kind is invalid";
        }
        if (edge->class_id != CTOOL_DIS_RAW_EDGE_LOCAL &&
            edge->class_id != CTOOL_DIS_RAW_EDGE_EXTERNAL &&
            edge->class_id != CTOOL_DIS_RAW_EDGE_UNPROVABLE) {
            return "raw control-edge class is invalid";
        }
        if (edge->class_id == CTOOL_DIS_RAW_EDGE_LOCAL) {
            ctool_dis_raw_range_kind_t target_kind;
            if (edge->kind == CTOOL_DIS_RAW_EDGE_INDIRECT ||
                edge->target_offset == CTOOL_DIS_RAW_EDGE_NO_TARGET ||
                dis_x86_mode_valid(edge->target_mode) == CTOOL_FALSE ||
                edge->target_offset >= source->contents.size ||
                request->raw_base_address > DIS_U32_MAX - edge->target_offset ||
                request->raw_base_address + edge->target_offset != edge->target_address) {
                return "raw local control-edge target is inconsistent";
            }
            target_kind = dis_request_raw_kind_at_offset(request, edge->target_offset);
            if (target_kind == CTOOL_DIS_RAW_RANGE_DATA ||
                dis_raw_range_mode(target_kind) != edge->target_mode) {
                return "raw local control-edge mode disagrees with the range map";
            }
            if ((edge->kind == CTOOL_DIS_RAW_EDGE_RELATIVE && edge->target_segment != 0u) ||
                edge->target_segment == CTOOL_DIS_RAW_EDGE_NO_TARGET) {
                return "raw local control-edge segment is inconsistent";
            }
        } else if (edge->class_id == CTOOL_DIS_RAW_EDGE_EXTERNAL) {
            if (edge->kind == CTOOL_DIS_RAW_EDGE_INDIRECT ||
                edge->target_offset != CTOOL_DIS_RAW_EDGE_NO_TARGET ||
                dis_x86_mode_valid(edge->target_mode) == CTOOL_FALSE ||
                edge->target_segment == CTOOL_DIS_RAW_EDGE_NO_TARGET ||
                (edge->kind == CTOOL_DIS_RAW_EDGE_RELATIVE && edge->target_segment != 0u)) {
                return "raw external control-edge target is inconsistent";
            }
            if (dis_raw_address_inside_image(source, request->raw_base_address,
                                             edge->target_address) == CTOOL_TRUE) {
                return "raw external control-edge target is inside the image";
            }
        } else if (edge->kind != CTOOL_DIS_RAW_EDGE_INDIRECT ||
                   edge->target_offset != CTOOL_DIS_RAW_EDGE_NO_TARGET ||
                   edge->target_address != CTOOL_DIS_RAW_EDGE_NO_TARGET ||
                   edge->target_mode != (ctool_x86_mode_t)0 ||
                   edge->target_segment != CTOOL_DIS_RAW_EDGE_NO_TARGET) {
            return "raw unprovable control-edge target must stay unknown";
        }
    }
    return (const char *)0;
}

static ctool_dis_raw_range_kind_t dis_raw_kind_at_offset(const ctool_dis_report_t *report,
                                                         ctool_u32 offset) {
    ctool_u32 first;
    ctool_u32 last;
    if (report->mode != CTOOL_DIS_RAW_RANGE_MAP) {
        return report->mode == CTOOL_X86_MODE_16 ? CTOOL_DIS_RAW_RANGE_CODE16
                                                 : CTOOL_DIS_RAW_RANGE_CODE32;
    }
    first = 0u;
    last = report->raw_range_count;
    while (first < last) {
        ctool_u32 middle = first + (last - first) / 2u;
        if (report->raw_ranges[middle].offset <= offset) {
            first = middle + 1u;
        } else {
            last = middle;
        }
    }
    if (first != 0u) {
        return report->raw_ranges[first - 1u].kind;
    }
    return CTOOL_DIS_RAW_RANGE_DATA;
}

static ctool_bool dis_decoded_raw_edge(const ctool_x86_decoded_t *decoded,
                                       ctool_dis_raw_edge_kind_t *kind_out,
                                       const ctool_x86_operand_t **operand_out);
static ctool_u32 dis_raw_edge_index(const ctool_dis_report_t *report, ctool_u32 source_offset);
static void dis_validate_raw_edge_target(ctool_dis_report_t *report,
                                         const ctool_dis_raw_edge_t *edge,
                                         ctool_x86_mode_t source_mode, ctool_u32 actual_address,
                                         ctool_u16 actual_bits, const ctool_u8 *instruction_starts,
                                         ctool_bool *invalid_out);

static ctool_status_t dis_scan_raw_policy_region(ctool_job_t *job,
                                                 const ctool_x86_decoder_t *decoder,
                                                 ctool_dis_report_t *report, ctool_u32 first,
                                                 ctool_u32 last, ctool_x86_mode_t mode,
                                                 ctool_u8 *instruction_starts,
                                                 ctool_u8 *matched_edges) {
    ctool_bytes_t bytes;
    ctool_u32 offset = 0u;
    if (first == last) {
        return CTOOL_OK;
    }
    bytes = ctool_bytes(report->source->contents.data + first, last - first);
    while (offset < bytes.size) {
        ctool_x86_decoded_t decoded;
        ctool_status_t status =
            decoder == (const ctool_x86_decoder_t *)0
                ? ctool_x86_decode(job, mode, bytes, offset, &decoded)
                : ctool_x86_decode_indexed(job, decoder, mode, bytes, offset, &decoded);
        if (status != CTOOL_OK) {
            return status;
        }
        if (decoded.kind == CTOOL_X86_DECODE_KNOWN) {
            ctool_u32 source_offset = first + offset;
            if ((report->policies & CTOOL_DIS_POLICY_LOCAL_RELATIVE_TARGETS) != 0u) {
                ctool_u32 operand_index;
                for (operand_index = 0u;
                     operand_index < (ctool_u32)decoded.instruction.operand_count;
                     operand_index++) {
                    const ctool_x86_operand_t *operand =
                        &decoded.instruction.operands[operand_index];
                    ctool_u32 target;
                    ctool_u32 target_offset;
                    ctool_dis_raw_range_kind_t target_kind;
                    ctool_x86_mode_t target_mode;
                    if (operand->kind != CTOOL_X86_OPERAND_RELATIVE ||
                        operand->as.value.kind != CTOOL_X86_VALUE_CONSTANT) {
                        continue;
                    }
                    report->decode_summary.direct_relative_target_count++;
                    target = dis_relative_target(report->base_address + source_offset, &decoded,
                                                 operand);
                    if (decoded.instruction.operand_bits == 16u) {
                        target_offset = (target - (report->base_address & 0xffffu)) & 0xffffu;
                        if (target_offset >= report->source->contents.size) {
                            report->decode_summary.direct_relative_outside_image_count++;
                            continue;
                        }
                    } else {
                        if (target < report->base_address ||
                            target - report->base_address >= report->source->contents.size) {
                            report->decode_summary.direct_relative_outside_image_count++;
                            continue;
                        }
                        target_offset = target - report->base_address;
                    }
                    target_kind = dis_raw_kind_at_offset(report, target_offset);
                    if (target_kind == CTOOL_DIS_RAW_RANGE_DATA) {
                        report->decode_summary.direct_relative_data_count++;
                        continue;
                    }
                    target_mode = dis_raw_range_mode(target_kind);
                    if (target_mode != mode) {
                        report->decode_summary.direct_relative_wrong_mode_count++;
                        continue;
                    }
                    if (dis_instruction_start_get(instruction_starts, target_offset) ==
                        CTOOL_FALSE) {
                        report->decode_summary.direct_relative_mid_instruction_count++;
                    }
                }
            }
            if ((report->policies & CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES) != 0u) {
                ctool_dis_raw_edge_kind_t decoded_kind;
                const ctool_x86_operand_t *operand = (const ctool_x86_operand_t *)0;
                if (dis_decoded_raw_edge(&decoded, &decoded_kind, &operand) == CTOOL_TRUE) {
                    ctool_u32 edge_index = dis_raw_edge_index(report, source_offset);
                    if (edge_index == DIS_U32_MAX) {
                        report->decode_summary.source_control_edge_count++;
                        report->decode_summary.source_control_edge_invalid_count++;
                        report->decode_summary.source_control_edge_source_mismatch_count++;
                    } else {
                        const ctool_dis_raw_edge_t *edge = &report->raw_edges[edge_index];
                        ctool_bool invalid = CTOOL_FALSE;
                        dis_instruction_start_set(matched_edges, edge_index);
                        if (edge->kind != decoded_kind) {
                            report->decode_summary.source_control_edge_source_mismatch_count++;
                            invalid = CTOOL_TRUE;
                        } else if (decoded_kind == CTOOL_DIS_RAW_EDGE_INDIRECT) {
                            if (edge->class_id != CTOOL_DIS_RAW_EDGE_UNPROVABLE) {
                                report->decode_summary.source_control_edge_source_mismatch_count++;
                                invalid = CTOOL_TRUE;
                            }
                        } else if (decoded_kind == CTOOL_DIS_RAW_EDGE_RELATIVE) {
                            ctool_u32 target = dis_relative_target(
                                report->base_address + source_offset, &decoded, operand);
                            dis_validate_raw_edge_target(report, edge, mode, target,
                                                         decoded.instruction.operand_bits,
                                                         instruction_starts, &invalid);
                        } else {
                            const ctool_x86_far_pointer_t *far = &operand->as.far_pointer;
                            if (far->offset.kind != CTOOL_X86_VALUE_CONSTANT ||
                                far->segment.kind != CTOOL_X86_VALUE_CONSTANT ||
                                far->segment.bits != edge->target_segment) {
                                report->decode_summary.source_control_edge_target_mismatch_count++;
                                invalid = CTOOL_TRUE;
                            }
                            dis_validate_raw_edge_target(report, edge, mode, far->offset.bits,
                                                         decoded.instruction.operand_bits,
                                                         instruction_starts, &invalid);
                        }
                        if (invalid == CTOOL_TRUE) {
                            report->decode_summary.source_control_edge_invalid_count++;
                        }
                    }
                }
            }
        } else if (decoded.kind == CTOOL_X86_DECODE_TRUNCATED) {
            decoded.consumed = decoded.encoding.size;
        }
        if (decoded.consumed == 0u || decoded.consumed > bytes.size - offset) {
            return CTOOL_ERR_INTERNAL;
        }
        offset += (ctool_u32)decoded.consumed;
    }
    return CTOOL_OK;
}

static ctool_bool dis_decoded_raw_edge(const ctool_x86_decoded_t *decoded,
                                       ctool_dis_raw_edge_kind_t *kind_out,
                                       const ctool_x86_operand_t **operand_out) {
    ctool_u32 index;
    if (decoded->kind != CTOOL_X86_DECODE_KNOWN) {
        return CTOOL_FALSE;
    }
    for (index = 0u; index < (ctool_u32)decoded->instruction.operand_count; index++) {
        const ctool_x86_operand_t *operand = &decoded->instruction.operands[index];
        if (operand->kind == CTOOL_X86_OPERAND_RELATIVE &&
            operand->as.value.kind == CTOOL_X86_VALUE_CONSTANT) {
            *kind_out = CTOOL_DIS_RAW_EDGE_RELATIVE;
            *operand_out = operand;
            return CTOOL_TRUE;
        }
    }
    if (decoded->instruction.mnemonic != CTOOL_X86_MN_CALL &&
        decoded->instruction.mnemonic != CTOOL_X86_MN_JMP) {
        return CTOOL_FALSE;
    }
    if (decoded->instruction.operand_count == 0u) {
        return CTOOL_FALSE;
    }
    if (decoded->instruction.operands[0].kind == CTOOL_X86_OPERAND_FAR_POINTER) {
        *kind_out = CTOOL_DIS_RAW_EDGE_FAR;
        *operand_out = &decoded->instruction.operands[0];
        return CTOOL_TRUE;
    }
    if (decoded->instruction.operands[0].kind == CTOOL_X86_OPERAND_REGISTER ||
        decoded->instruction.operands[0].kind == CTOOL_X86_OPERAND_MEMORY) {
        *kind_out = CTOOL_DIS_RAW_EDGE_INDIRECT;
        *operand_out = &decoded->instruction.operands[0];
        return CTOOL_TRUE;
    }
    return CTOOL_FALSE;
}

static ctool_u32 dis_raw_edge_index(const ctool_dis_report_t *report, ctool_u32 source_offset) {
    ctool_u32 first = 0u;
    ctool_u32 last = report->raw_edge_count;
    while (first < last) {
        ctool_u32 middle = first + (last - first) / 2u;
        if (report->raw_edges[middle].source_offset < source_offset) {
            first = middle + 1u;
        } else {
            last = middle;
        }
    }
    if (first < report->raw_edge_count && report->raw_edges[first].source_offset == source_offset) {
        return first;
    }
    return DIS_U32_MAX;
}

static ctool_bool dis_raw_target_offset(const ctool_dis_report_t *report, ctool_u32 target_address,
                                        ctool_u16 operand_bits, ctool_u32 *offset_out) {
    ctool_u32 offset;
    if (operand_bits == 16u) {
        offset = (target_address - (report->base_address & 0xffffu)) & 0xffffu;
        if (offset >= report->source->contents.size) {
            return CTOOL_FALSE;
        }
    } else {
        if (target_address < report->base_address ||
            target_address - report->base_address >= report->source->contents.size) {
            return CTOOL_FALSE;
        }
        offset = target_address - report->base_address;
    }
    *offset_out = offset;
    return CTOOL_TRUE;
}

static void dis_validate_raw_edge_target(ctool_dis_report_t *report,
                                         const ctool_dis_raw_edge_t *edge,
                                         ctool_x86_mode_t source_mode, ctool_u32 actual_address,
                                         ctool_u16 actual_bits, const ctool_u8 *instruction_starts,
                                         ctool_bool *invalid_out) {
    ctool_bool target_mismatch =
        actual_bits == 16u
            ? ((actual_address & 0xffffu) != (edge->target_address & 0xffffu) ? CTOOL_TRUE
                                                                              : CTOOL_FALSE)
            : (actual_address != edge->target_address ? CTOOL_TRUE : CTOOL_FALSE);
    ctool_bool mode_mismatch = CTOOL_FALSE;
    if (edge->class_id == CTOOL_DIS_RAW_EDGE_LOCAL) {
        ctool_u32 actual_offset;
        if (dis_raw_target_offset(report, actual_address, actual_bits, &actual_offset) ==
                CTOOL_FALSE ||
            actual_offset != edge->target_offset ||
            dis_instruction_start_get(instruction_starts, edge->target_offset) == CTOOL_FALSE) {
            target_mismatch = CTOOL_TRUE;
        }
        if (dis_raw_target_offset(report, actual_address, actual_bits, &actual_offset) ==
                CTOOL_FALSE ||
            dis_raw_range_mode(dis_raw_kind_at_offset(report, actual_offset)) !=
                edge->target_mode) {
            mode_mismatch = CTOOL_TRUE;
        }
    } else {
        ctool_x86_mode_t actual_mode =
            edge->kind == CTOOL_DIS_RAW_EDGE_FAR ? (ctool_x86_mode_t)actual_bits : source_mode;
        if (actual_mode != edge->target_mode) {
            mode_mismatch = CTOOL_TRUE;
        }
    }
    if (target_mismatch == CTOOL_TRUE) {
        report->decode_summary.source_control_edge_target_mismatch_count++;
        *invalid_out = CTOOL_TRUE;
    }
    if (mode_mismatch == CTOOL_TRUE) {
        report->decode_summary.source_control_edge_target_mode_mismatch_count++;
        *invalid_out = CTOOL_TRUE;
    }
}

ctool_status_t dis_prepare_raw_policy_summaries(ctool_job_t *job,
                                                       const ctool_x86_decoder_t *decoder,
                                                       ctool_dis_report_t *report) {
    ctool_arena_t *arena = ctool_job_arena(job);
    ctool_arena_mark_t mark = ctool_arena_mark(arena);
    ctool_u32 start_bytes = report->source->contents.size / 8u;
    ctool_u32 matched_bytes = report->raw_edge_count / 8u;
    ctool_u8 *instruction_starts = (ctool_u8 *)0;
    ctool_u8 *matched_edges = (ctool_u8 *)0;
    ctool_u32 index;
    ctool_status_t status = CTOOL_OK;
    ctool_status_t rewind_status;
    if (report->source->contents.size % 8u != 0u) {
        start_bytes++;
    }
    if (report->raw_edge_count % 8u != 0u) {
        matched_bytes++;
    }
    if (start_bytes != 0u) {
        status = ctool_arena_alloc_zero(arena, start_bytes, (ctool_u32)sizeof(ctool_u8),
                                        (ctool_u32)sizeof(ctool_u8), (void **)&instruction_starts);
    }
    if (status == CTOOL_OK && matched_bytes != 0u &&
        (report->policies & CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES) != 0u) {
        status = ctool_arena_alloc_zero(arena, matched_bytes, (ctool_u32)sizeof(ctool_u8),
                                        (ctool_u32)sizeof(ctool_u8), (void **)&matched_edges);
    }
    if ((report->policies & CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES) != 0u) {
        report->decode_summary.source_control_edge_count = report->raw_edge_count;
        for (index = 0u; index < report->raw_edge_count; index++) {
            if (report->raw_edges[index].class_id == CTOOL_DIS_RAW_EDGE_LOCAL) {
                report->decode_summary.source_control_edge_local_count++;
            } else if (report->raw_edges[index].class_id == CTOOL_DIS_RAW_EDGE_EXTERNAL) {
                report->decode_summary.source_control_edge_external_count++;
            } else {
                report->decode_summary.source_control_edge_unprovable_count++;
            }
        }
    }
    if (status == CTOOL_OK && report->mode != CTOOL_DIS_RAW_RANGE_MAP) {
        status = dis_summarize_region(job, decoder, report->source->contents, report->mode,
                                      (dis_relocation_ownership_t *)0, &report->decode_summary,
                                      instruction_starts, 0u);
    }
    if (report->mode == CTOOL_DIS_RAW_RANGE_MAP) {
        for (index = 0u; status == CTOOL_OK && index < report->raw_range_count; index++) {
            ctool_u32 first = report->raw_ranges[index].offset;
            ctool_u32 last = index + 1u < report->raw_range_count
                                 ? report->raw_ranges[index + 1u].offset
                                 : report->source->contents.size;
            if (report->raw_ranges[index].kind == CTOOL_DIS_RAW_RANGE_DATA) {
                continue;
            }
            status = dis_summarize_region(
                job, decoder, ctool_bytes(report->source->contents.data + first, last - first),
                dis_raw_range_mode(report->raw_ranges[index].kind), (dis_relocation_ownership_t *)0,
                &report->decode_summary, instruction_starts, first);
        }
    }
    if (status == CTOOL_OK && report->mode != CTOOL_DIS_RAW_RANGE_MAP) {
        status = dis_scan_raw_policy_region(job, decoder, report, 0u, report->source->contents.size,
                                            report->mode, instruction_starts, matched_edges);
    }
    if (report->mode == CTOOL_DIS_RAW_RANGE_MAP) {
        for (index = 0u; status == CTOOL_OK && index < report->raw_range_count; index++) {
            ctool_u32 first = report->raw_ranges[index].offset;
            ctool_u32 last = index + 1u < report->raw_range_count
                                 ? report->raw_ranges[index + 1u].offset
                                 : report->source->contents.size;
            if (report->raw_ranges[index].kind == CTOOL_DIS_RAW_RANGE_DATA) {
                continue;
            }
            status = dis_scan_raw_policy_region(job, decoder, report, first, last,
                                                dis_raw_range_mode(report->raw_ranges[index].kind),
                                                instruction_starts, matched_edges);
        }
    }
    if ((report->policies & CTOOL_DIS_POLICY_SOURCE_CONTROL_EDGES) != 0u) {
        for (index = 0u; status == CTOOL_OK && index < report->raw_edge_count; index++) {
            if (dis_instruction_start_get(matched_edges, index) == CTOOL_FALSE) {
                report->decode_summary.source_control_edge_invalid_count++;
                report->decode_summary.source_control_edge_source_mismatch_count++;
            }
        }
    }
    rewind_status = ctool_arena_rewind(arena, mark);
    return status == CTOOL_OK ? rewind_status : status;
}
