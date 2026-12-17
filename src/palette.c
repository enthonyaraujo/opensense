#include "palette.h"

static const guint32 nitro_colors[] = {
#define NITRO_COLOR(token, css_name, nitro, predator) [THEME_COLOR_##token] = nitro,
    PNSENSE_THEME_COLORS(NITRO_COLOR)
#undef NITRO_COLOR
};

static const guint32 predator_colors[] = {
#define PREDATOR_COLOR(token, css_name, nitro, predator) [THEME_COLOR_##token] = predator,
    PNSENSE_THEME_COLORS(PREDATOR_COLOR)
#undef PREDATOR_COLOR
};

static const char *const css_names[] = {
#define CSS_NAME(token, css_name, nitro, predator) [THEME_COLOR_##token] = "os_" #css_name,
    PNSENSE_THEME_COLORS(CSS_NAME)
#undef CSS_NAME
};

/* Selected on the GTK thread before creating any dashboard widgets. */
static const guint32 *active_colors = nitro_colors;

void theme_select(gboolean predator) {
    active_colors = predator ? predator_colors : nitro_colors;
}

guint32 theme_color(ThemeColor color) {
    return active_colors[color];
}

char *theme_css(void) {
    GString *css = g_string_new(NULL);
    for (guint i = 0; i < THEME_COLOR_COUNT; i++)
        g_string_append_printf(css, "@define-color %s #%06x;\n", css_names[i], active_colors[i]);
    return g_string_free(css, FALSE);
}
