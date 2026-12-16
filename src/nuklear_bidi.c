#include "nuklear.h"
#include "nuklear_internal.h"
#include "nuklear_bidi.h"
#include "nuklear_bidi_data.h"

NK_LIB unsigned int
nk_bidi_properties(nk_rune cp)
{
    int lo = 0, hi = (int)NK_LEN(nk_bidi_ranges);
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        const struct nk_bidi_range *range = &nk_bidi_ranges[mid];
        if (cp < range->first) hi = mid;
        else if (cp > range->last) lo = mid + 1;
        else return range->properties;
    }
    return NK_BC_L;
}

NK_LIB int
nk_bidi_decode(const char *text, int len, nk_rune *cp)
{
    int bytes = nk_utf_decode(text, cp, len);
    /* Consume malformed input without reading beyond the supplied span. */
    return bytes ? bytes : 1;
}

NK_LIB nk_bool
nk_bidi_has_rtl(const char *text, int len)
{
    int i;
    for (i = 0; i < len;) {
        nk_rune cp;
        unsigned int type;
        if ((nk_byte)text[i] < 128) {
            ++i;
            continue;
        }
        i += nk_bidi_decode(text + i, len - i, &cp);
        type = nk_bidi_properties(cp) & (NK_BIDI_MARK - 1);
        if (type == NK_BC_R || type == NK_BC_AL ||
            type == NK_BC_RLE || type == NK_BC_RLO || type == NK_BC_RLI)
            return nk_true;
    }
    return nk_false;
}

NK_LIB void
nk_bidi_line_init(struct nk_bidi_line *line, const struct nk_allocator *allocator)
{
#ifdef NK_INCLUDE_DEFAULT_ALLOCATOR
    static const struct nk_allocator fallback = {{0}, nk_malloc, nk_mfree};
    if (!allocator || !allocator->alloc || !allocator->free) allocator = &fallback;
#endif
    line->allocator = allocator;
    line->glyphs = line->local;
    line->capacity = (int)NK_LEN(line->local);
}

NK_LIB void
nk_bidi_line_free(struct nk_bidi_line *line)
{
    if (line->glyphs != line->local)
        line->allocator->free(line->allocator->userdata, line->glyphs);
}

NK_LIB nk_bool
nk_bidi_line_reserve(struct nk_bidi_line *line, int count)
{
    struct nk_bidi_glyph *glyphs;
    if (count <= line->capacity) return nk_true;
    if (!line->allocator || !line->allocator->alloc || !line->allocator->free ||
        (nk_size)count > (nk_size)-1 / sizeof(*glyphs))
        return nk_false;
    glyphs = (struct nk_bidi_glyph *)line->allocator->alloc(
        line->allocator->userdata, 0, (nk_size)count * sizeof(*glyphs));
    if (!glyphs) return nk_false;
    nk_bidi_line_free(line);
    line->glyphs = glyphs;
    line->capacity = count;
    return nk_true;
}

NK_INTERN const nk_rune *
nk_bidi_form(nk_rune cp)
{
    int lo = 0, hi = (int)NK_LEN(nk_bidi_forms);
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        const nk_rune *form = nk_bidi_forms[mid];
        if (form[0] == cp) return form;
        if (form[0] < cp) lo = mid + 1;
        else hi = mid;
    }
    return 0;
}

NK_INTERN nk_rune
nk_bidi_mirror(nk_rune cp)
{
    int lo = 0, hi = (int)NK_LEN(nk_bidi_mirrors);
    while (lo < hi) {
        int mid = lo + (hi - lo) / 2;
        const nk_rune *pair = nk_bidi_mirrors[mid];
        if (pair[0] == cp) return pair[1];
        if (pair[0] < cp) lo = mid + 1;
        else hi = mid;
    }
    return cp;
}

NK_INTERN nk_bool
nk_bidi_isolate(int type)
{
    return type == NK_BC_LRI || type == NK_BC_RLI || type == NK_BC_FSI;
}

/* Find the first strong character outside any nested isolates. */
NK_INTERN int
nk_bidi_direction(const struct nk_bidi_glyph *glyphs, int count, nk_bool in_isolate)
{
    int i, depth = 0;
    for (i = 0; i < count; ++i) {
        int type = glyphs[i].type;
        if (nk_bidi_isolate(type)) ++depth;
        else if (type == NK_BC_PDI) {
            if (depth) --depth;
            else if (in_isolate) break;
        } else if (!depth) {
            if (type == NK_BC_L) break;
            if (type == NK_BC_R || type == NK_BC_AL) return 1;
        }
    }
    return 0;
}

NK_INTERN void
nk_bidi_embeddings(struct nk_bidi_line *line)
{
    struct nk_bidi_embedding {int level, direction; nk_bool isolate;} stack[126];
    int i, top = 0;
    stack[0].level = line->base;
    stack[0].direction = 0;
    stack[0].isolate = nk_false;
    for (i = 0; i < line->count; ++i) {
        struct nk_bidi_glyph *glyph = &line->glyphs[i];
        int type = glyph->type;
        glyph->level = stack[top].level;
        if (type == NK_BC_LRE || type == NK_BC_RLE || type == NK_BC_LRO ||
            type == NK_BC_RLO || nk_bidi_isolate(type)) {
            int rtl = type == NK_BC_RLE || type == NK_BC_RLO || type == NK_BC_RLI;
            int next;
            if (type == NK_BC_FSI)
                rtl = nk_bidi_direction(glyph + 1, line->count - i - 1, nk_true);
            next = rtl ? (glyph->level + 1) | 1 : (glyph->level + 2) & ~1;
            if (next <= 125) {
                ++top;
                stack[top].level = next;
                stack[top].direction = type == NK_BC_LRO ? NK_BC_L : type == NK_BC_RLO ? NK_BC_R : 0;
                stack[top].isolate = nk_bidi_isolate(type);
            }
        } else if (type == NK_BC_PDF) {
            if (top && !stack[top].isolate) --top;
        } else if (type == NK_BC_PDI) {
            while (top && !stack[top].isolate) --top;
            if (top) --top;
            glyph->level = stack[top].level;
        } else {
            if (stack[top].direction) glyph->type = stack[top].direction;
            if (glyph->codepoint == 0x200c || glyph->codepoint == 0x200d || type == NK_BC_BN)
                glyph->hidden = nk_true;
            continue;
        }
        glyph->type = NK_BC_BN;
        glyph->hidden = nk_true;
    }
}

NK_INTERN int
nk_bidi_strong(int type)
{
    return type == NK_BC_EN || type == NK_BC_AN || type == NK_BC_AL ? NK_BC_R : type;
}

NK_INTERN nk_bool
nk_bidi_neutral(int type)
{
    return type == NK_BC_WS || type == NK_BC_ON || type == NK_BC_B ||
        type == NK_BC_S || type == NK_BC_BN;
}

NK_INTERN void
nk_bidi_resolve_weak(struct nk_bidi_glyph *glyphs, int count, int edge)
{
    int i, previous = edge, strong = edge;
    for (i = 0; i < count; ++i) {
        int type = glyphs[i].type;
        if (type == NK_BC_BN) continue;
        if (type == NK_BC_NSM) type = previous;
        if (type == NK_BC_EN && strong == NK_BC_AL) type = NK_BC_AN;
        if (type == NK_BC_L || type == NK_BC_R || type == NK_BC_AL) strong = type;
        glyphs[i].type = previous = type;
    }
    for (i = 0; i < count; ++i)
        if (glyphs[i].type == NK_BC_AL) glyphs[i].type = NK_BC_R;
    for (i = 1; i + 1 < count; ++i) {
        int left = glyphs[i - 1].type, type = glyphs[i].type, right = glyphs[i + 1].type;
        if (left == right && ((type == NK_BC_ES && left == NK_BC_EN) ||
            (type == NK_BC_CS && (left == NK_BC_EN || left == NK_BC_AN))))
            glyphs[i].type = left;
    }
    for (i = 0; i < count;) {
        int end, j;
        if (glyphs[i].type != NK_BC_ET) {++i; continue;}
        end = i + 1;
        while (end < count && glyphs[end].type == NK_BC_ET) ++end;
        if ((i && glyphs[i - 1].type == NK_BC_EN) ||
            (end < count && glyphs[end].type == NK_BC_EN))
            for (j = i; j < end; ++j) glyphs[j].type = NK_BC_EN;
        i = end;
    }
    strong = edge;
    for (i = 0; i < count; ++i) {
        int type = glyphs[i].type;
        if (type == NK_BC_ES || type == NK_BC_CS || type == NK_BC_ET) type = NK_BC_ON;
        if (type == NK_BC_L || type == NK_BC_R) strong = type;
        if (type == NK_BC_EN && strong == NK_BC_L) type = NK_BC_L;
        glyphs[i].type = type;
    }
}

NK_INTERN void
nk_bidi_resolve_brackets(struct nk_bidi_glyph *glyphs, int count, int edge)
{
    int brackets[63], used = 0, i;
    for (i = 0; i < count; ++i) {
        nk_rune cp = glyphs[i].codepoint;
        int n;
        if (cp == '(' || cp == '[' || cp == '{' || cp == '<' || cp == 0x3008 || cp == 0x300c) {
            if (used < (int)NK_LEN(brackets)) brackets[used++] = i;
            continue;
        }
        if (glyphs[i].type != NK_BC_ON || nk_bidi_mirror(cp) == cp) continue;
        for (n = used; n > 0; --n) {
            int start = brackets[n - 1], inside = 0, k;
            if (nk_bidi_mirror(glyphs[start].codepoint) != cp) continue;
            for (k = start + 1; k < i; ++k) {
                int type = nk_bidi_strong(glyphs[k].type);
                if (type == NK_BC_L || type == NK_BC_R) inside = type;
                if (type == edge) break;
            }
            if (inside) {
                int before = edge;
                for (k = 0; k < start; ++k) {
                    int type = nk_bidi_strong(glyphs[k].type);
                    if (type == NK_BC_L || type == NK_BC_R) before = type;
                }
                glyphs[start].type = glyphs[i].type = before == inside ? inside : edge;
            }
            used = n - 1;
            break;
        }
    }
}

NK_INTERN void
nk_bidi_resolve(struct nk_bidi_line *line)
{
    struct nk_bidi_glyph *glyphs = line->glyphs;
    int begin, i;
    nk_bidi_embeddings(line);
    for (begin = 0; begin < line->count;) {
        int end = begin + 1, level = glyphs[begin].level;
        int edge = level & 1 ? NK_BC_R : NK_BC_L;
        while (end < line->count && glyphs[end].level == level) ++end;
        nk_bidi_resolve_weak(glyphs + begin, end - begin, edge);
        nk_bidi_resolve_brackets(glyphs + begin, end - begin, edge);
        for (i = begin; i < end;) {
            int next, left, right, j;
            if (!nk_bidi_neutral(glyphs[i].type)) {++i; continue;}
            next = i + 1;
            while (next < end && nk_bidi_neutral(glyphs[next].type)) ++next;
            left = i > begin ? nk_bidi_strong(glyphs[i - 1].type) : edge;
            right = next < end ? nk_bidi_strong(glyphs[next].type) : edge;
            for (j = i; j < next; ++j) glyphs[j].type = left == right ? left : edge;
            i = next;
        }
        for (i = begin; i < end; ++i) {
            int type = glyphs[i].type;
            if (type == NK_BC_AN || type == NK_BC_EN)
                glyphs[i].level += (level & 1) ? 1 : 2;
            else if (type == ((level & 1) ? NK_BC_L : NK_BC_R))
                ++glyphs[i].level;
        }
        begin = end;
    }
    for (i = line->count - 1; i >= 0; --i) {
        unsigned int type = nk_bidi_properties(glyphs[i].codepoint) & (NK_BIDI_MARK - 1);
        if (type != NK_BC_WS && type != NK_BC_S && type != NK_BC_BN && !glyphs[i].hidden) break;
        glyphs[i].level = line->base;
    }
}

NK_INTERN nk_bool
nk_bidi_joins(nk_rune cp, nk_bool forward)
{
    const nk_rune *forms;
    if (cp == 0x200d || cp == 0x640) return nk_true;
    forms = nk_bidi_form(cp);
    return forms && forms[forward ? 3 : 2];
}

NK_INTERN void
nk_bidi_shape(struct nk_bidi_line *line)
{
    struct nk_bidi_glyph *glyphs = line->glyphs;
    int i;
    for (i = 0; i < line->count; ++i) {
        struct nk_bidi_glyph *glyph = &glyphs[i];
        const nk_rune *forms = nk_bidi_form(glyph->codepoint);
        int prev = i - 1, next = i + 1;
        nk_bool joins_prev, joins_next;
        nk_rune shaped;
        if (!forms) continue;
        while (prev >= 0 && glyphs[prev].mark) --prev;
        while (next < line->count && glyphs[next].mark) ++next;
        joins_prev = prev >= 0 && forms[2] && nk_bidi_joins(glyphs[prev].codepoint, nk_true);
        joins_next = next < line->count && forms[3] && nk_bidi_joins(glyphs[next].codepoint, nk_false);
        shaped = forms[1 + (joins_prev ? 1 : 0) + (joins_next ? 2 : 0)];
        if (shaped) glyph->shaped = shaped;
        if (glyph->codepoint == 0x644 && next < line->count) {
            nk_rune alef = glyphs[next].codepoint, ligature = 0;
            if (alef == 0x622) ligature = 0xfef5;
            if (alef == 0x623) ligature = 0xfef7;
            if (alef == 0x625) ligature = 0xfef9;
            if (alef == 0x627) ligature = 0xfefb;
            if (ligature) {
                glyph->shaped = ligature + (joins_prev ? 1 : 0);
                glyphs[next].hidden = glyphs[next].joined = nk_true;
            }
        }
    }
}

NK_LIB void
nk_bidi_layout(struct nk_bidi_line *line, const char *text, int bytes,
    const struct nk_user_font *font)
{
    struct nk_bidi_glyph *glyphs = line->glyphs;
    int i, count = 0, clusters = 0, highest, level, visual = 0;
    float last_base = 0;
    for (i = 0; i < bytes && count < line->capacity;) {
        unsigned int properties;
        struct nk_bidi_glyph *glyph = &glyphs[count++];
        nk_zero(glyph, sizeof(*glyph));
        i += nk_bidi_decode(text + i, bytes - i, &glyph->codepoint);
        if (glyph->codepoint == '\n') {--count; break;}
        properties = nk_bidi_properties(glyph->codepoint);
        glyph->type = (int)(properties & (NK_BIDI_MARK - 1));
        glyph->mark = (properties & NK_BIDI_MARK) != 0;
        glyph->shaped = glyph->codepoint;
        glyph->hidden = glyph->codepoint == '\r';
    }
    line->count = count;
    line->width = 0;
    highest = line->base = nk_bidi_direction(glyphs, count, nk_false);
    nk_bidi_resolve(line);
    nk_bidi_shape(line);

    /* Reorder clusters so combining marks and ligatures stay with their base. */
    for (i = 0; i < count; ++i) {
        if (!clusters || (!glyphs[i].mark && !glyphs[i].joined))
            glyphs[clusters++].cluster = i;
        glyphs[glyphs[clusters - 1].cluster].cluster_end = i + 1;
        highest = NK_MAX(highest, glyphs[i].level);
    }
    for (level = highest; level > 0; --level) {
        for (i = 0; i < clusters;) {
            int end, left, right;
            if (glyphs[glyphs[i].cluster].level < level) {++i; continue;}
            end = i + 1;
            while (end < clusters && glyphs[glyphs[end].cluster].level >= level) ++end;
            for (left = i, right = end - 1; left < right; ++left, --right) {
                int tmp = glyphs[left].cluster;
                glyphs[left].cluster = glyphs[right].cluster;
                glyphs[right].cluster = tmp;
            }
            i = end;
        }
    }
    for (i = 0; i < clusters; ++i) {
        int j = glyphs[i].cluster, end = glyphs[j].cluster_end;
        for (; j < end; ++j) {
            struct nk_bidi_glyph *glyph = &glyphs[j];
            char utf8[NK_UTF_SIZE];
            int len;
            if (glyph->level & 1) glyph->shaped = nk_bidi_mirror(glyph->shaped);
            if (!glyph->hidden && !glyph->mark) {
                len = nk_utf_encode(glyph->shaped, utf8, NK_UTF_SIZE);
                glyph->width = font->width(font->userdata, font->height, utf8, len);
            }
            glyph->x = glyph->mark ? last_base : line->width;
            if (!glyph->mark && !glyph->hidden) last_base = line->width;
            line->width += glyph->width;
            glyphs[visual++].visual = j;
        }
    }
}

NK_LIB float
nk_bidi_caret(const struct nk_bidi_line *line, int index)
{
    const struct nk_bidi_glyph *glyph;
    if (!line->count) return 0;
    index = NK_CLAMP(0, index, line->count);
    if (index == line->count) {
        glyph = &line->glyphs[index - 1];
        return glyph->x + ((glyph->level & 1) ? 0 : glyph->width);
    }
    glyph = &line->glyphs[index];
    return glyph->x + ((glyph->level & 1) ? glyph->width : 0);
}

NK_LIB int
nk_bidi_hit(const struct nk_bidi_line *line, float x)
{
    int i, best = 0;
    float distance = 1e30f;
    for (i = 0; i <= line->count; ++i) {
        float delta = nk_bidi_caret(line, i) - x;
        float abs_delta = delta < 0 ? -delta : delta;
        if (abs_delta < distance) {
            distance = abs_delta;
            best = i;
        }
    }
    return best;
}

NK_INTERN void
nk_bidi_row_read(struct nk_bidi_row *row, const char *end)
{
    const char *p = row->text;
    row->count = 0;
    while (p < end && *p != '\n') {
        nk_rune cp;
        p += nk_bidi_decode(p, (int)(end - p), &cp);
        ++row->count;
    }
    row->bytes = (int)(p - row->text);
}

NK_LIB struct nk_bidi_row
nk_bidi_first_row(const char *text, int bytes)
{
    struct nk_bidi_row row;
    row.text = text;
    row.start = row.index = 0;
    nk_bidi_row_read(&row, text + bytes);
    return row;
}

NK_LIB nk_bool
nk_bidi_next_row(struct nk_bidi_row *row, const char *end)
{
    if (row->text + row->bytes >= end) return nk_false;
    row->text += row->bytes + 1;
    row->start += row->count + 1;
    ++row->index;
    nk_bidi_row_read(row, end);
    return nk_true;
}

NK_LIB struct nk_bidi_row
nk_bidi_cursor_row(const char *text, int bytes, int cursor)
{
    struct nk_bidi_row row = nk_bidi_first_row(text, bytes);
    while (cursor > row.start + row.count && nk_bidi_next_row(&row, text + bytes)) {}
    return row;
}

NK_LIB float
nk_bidi_offset(const struct nk_bidi_line *line, float width)
{
    return line->base ? NK_MAX(0, width - line->width) : 0;
}
