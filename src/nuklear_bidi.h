#ifndef NK_BIDI_H
#define NK_BIDI_H

enum nk_bidi_class {
    NK_BC_L = 1, NK_BC_LRE, NK_BC_LRO, NK_BC_R, NK_BC_AL, NK_BC_RLE,
    NK_BC_RLO, NK_BC_PDF, NK_BC_EN, NK_BC_ES, NK_BC_ET, NK_BC_AN, NK_BC_CS,
    NK_BC_NSM, NK_BC_BN, NK_BC_B, NK_BC_S, NK_BC_WS, NK_BC_ON,
    NK_BC_LRI, NK_BC_RLI, NK_BC_FSI, NK_BC_PDI
};
enum {NK_BIDI_MARK = 32};

struct nk_bidi_glyph {
    nk_rune codepoint, shaped;
    int type, level;
    int cluster, cluster_end, visual;
    float x, width;
    nk_bool hidden, mark, joined;
};

/* Longer rows use the caller's allocator. In fixed-memory builds without
 * an allocator, rows above this limit use the existing logical-order path. */
#ifndef NK_BIDI_INLINE_GLYPHS
#define NK_BIDI_INLINE_GLYPHS 128
#endif

struct nk_bidi_line {
    struct nk_bidi_glyph *glyphs;
    struct nk_bidi_glyph local[NK_BIDI_INLINE_GLYPHS];
    const struct nk_allocator *allocator;
    int capacity, count, base;
    float width;
};

NK_LIB unsigned int nk_bidi_properties(nk_rune cp);
NK_LIB int nk_bidi_decode(const char *text, int len, nk_rune *cp);
NK_LIB nk_bool nk_bidi_has_rtl(const char *text, int len);
NK_LIB void nk_bidi_line_init(struct nk_bidi_line *line, const struct nk_allocator *allocator);
NK_LIB nk_bool nk_bidi_line_reserve(struct nk_bidi_line *line, int count);
NK_LIB void nk_bidi_line_free(struct nk_bidi_line *line);
NK_LIB void nk_bidi_layout(struct nk_bidi_line *line, const char *text, int bytes,
    const struct nk_user_font *font);
NK_LIB float nk_bidi_caret(const struct nk_bidi_line *line, int index);
NK_LIB int nk_bidi_hit(const struct nk_bidi_line *line, float x);

struct nk_bidi_row {
    const char *text;
    int bytes, start, count, index;
};

NK_LIB struct nk_bidi_row nk_bidi_first_row(const char *text, int bytes);
NK_LIB nk_bool nk_bidi_next_row(struct nk_bidi_row *row, const char *end);
NK_LIB struct nk_bidi_row nk_bidi_cursor_row(const char *text, int bytes, int cursor);
NK_LIB float nk_bidi_offset(const struct nk_bidi_line *line, float width);

NK_INTERN void nk_bidi_row_read(struct nk_bidi_row *row, const char *end);
NK_INTERN struct nk_bidi_row nk_edit_first_row(const char *text, int bytes,
    const struct nk_text_edit *edit, const struct nk_user_font *font);
NK_INTERN nk_bool nk_edit_next_row(struct nk_bidi_row *row, const char *end,
    const struct nk_text_edit *edit, const struct nk_user_font *font);

#endif
