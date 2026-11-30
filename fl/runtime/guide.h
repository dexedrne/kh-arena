/* The data lists a category and topic, then its screen-sized lines. Keep
 * topics from the same category together so the index follows file order. */
#pragma once
#include <string.h>

/* Both menus keep their text in fixed-size native buffers. */
#define PAGE(category, topic) _Static_assert(sizeof(category) <= 45 && sizeof(topic) <= 45, "Guide heading exceeds 44 characters");
#define LINE(text) _Static_assert(sizeof(text) <= 45, "Guide line exceeds 44 characters");
#include "guide_data.inc"
#undef PAGE
#undef LINE

struct guide_entry { const char *category, *text; };
static const struct guide_entry guide_entries[] = {
#define PAGE(category, topic) {category, topic},
#define LINE(text) {NULL, text},
#include "guide_data.inc"
#undef LINE
#undef PAGE
};
enum { GUIDE_ENTRIES = sizeof guide_entries / sizeof *guide_entries };
struct guide_view {
    int depth, category, topic, pos[3];
};

static int guide_next_topic(int header) {
    int i = header + 1;
    while (i < GUIDE_ENTRIES && !guide_entries[i].category) ++i;
    return i;
}

static int guide_next_category(int header) {
    int i = guide_next_topic(header);
    while (i < GUIDE_ENTRIES && !strcmp(guide_entries[header].category, guide_entries[i].category))
        i = guide_next_topic(i);
    return i;
}

static int guide_begin(const struct guide_view *v) {
    return v->depth == 0 ? 0 : v->depth == 1 ? v->category : v->topic + 1;
}
static int guide_end(const struct guide_view *v) {
    return v->depth == 0 ? GUIDE_ENTRIES : v->depth == 1 ? guide_next_category(v->category) : guide_next_topic(v->topic);
}
static int guide_next(const struct guide_view *v, int i) {
    return v->depth == 0 ? guide_next_category(i) : v->depth == 1 ? guide_next_topic(i) : i + 1;
}
static int guide_count(const struct guide_view *v) {
    int count = 0, end = guide_end(v);
    for (int i = guide_begin(v); i < end; i = guide_next(v, i)) ++count;
    return count;
}
static int guide_index(const struct guide_view *v, int ordinal) {
    int i = guide_begin(v);
    while (ordinal-- > 0) i = guide_next(v, i);
    return i;
}
static const char *guide_label(const struct guide_view *v, int ordinal) {
    const struct guide_entry *e = &guide_entries[guide_index(v, ordinal)];
    return v->depth ? e->text : e->category;
}
static const char *guide_heading(const struct guide_view *v) {
    return !v->depth ? "Guide" : v->depth == 1 ? guide_entries[v->category].category : guide_entries[v->topic].text;
}
static void guide_select(struct guide_view *v, int ordinal) {
    if (v->depth == 2) return;
    int entry = guide_index(v, ordinal);
    if (v->depth == 0) v->category = entry;
    else v->topic = entry;
    v->pos[++v->depth] = 0;
}
