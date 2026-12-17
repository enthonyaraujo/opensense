#pragma once

#include <glib.h>

/* GTK and Cairo share the same palette. The last two columns are Nitro and Predator. */
#define PNSENSE_THEME_COLORS(X) \
    X(BG, bg, 0x0D0D0D, 0x08131B) \
    X(PANEL, panel, 0x151515, 0x101F2B) \
    X(HEADER, header, 0x202020, 0x172D3A) \
    X(CONTROL, control, 0x191919, 0x122330) \
    X(EDGE, edge, 0x303030, 0x2A4554) \
    X(ACCENT, accent, 0xFF6624, 0x00C8EC) \
    X(AMBER, amber, 0xD99A40, 0xD99A40) \
    X(INK, ink, 0xE6E6E6, 0xE6E6E6) \
    X(MUTED, muted, 0x909090, 0xA3B3BB) \
    X(ACCENT_TEXT, accent_text, 0xFF995E, 0x6EDCEC) \
    X(TEMPERATURE, temperature, 0xFF001E, 0x00C8EC) \
    X(TEMPERATURE_TEXT, temperature_text, 0xFF5364, 0x6EDCEC) \
    X(ACCENT_FILL, accent_fill, 0x392216, 0x183744) \
    X(ACCENT_BASE, accent_base, 0x281910, 0x102633) \
    X(ACCENT_EDGE, accent_edge, 0x7A3E23, 0x2B6876) \
    X(ACCENT_HOVER, accent_hover, 0x482A18, 0x1E4A58) \
    X(SHADOW, shadow, 0x000000, 0x000000) \
    X(RECESS, recess, 0x111111, 0x0D1923) \
    X(RAISED, raised, 0x242424, 0x1A3240) \
    X(EDGE_LIGHT, edge_light, 0x393939, 0x375665) \
    X(FAN_RIM_MID, fan_rim_mid, 0x202025, 0x243B48) \
    X(FAN_BLADE_MID, fan_blade_mid, 0x49495B, 0x456171) \
    X(METAL, metal, 0x494949, 0x41606F) \
    X(METAL_LIGHT, metal_light, 0x565656, 0x5A7482) \
    X(WARNING_BG, warning_bg, 0x1D1811, 0x1D1811) \
    X(WARNING_EDGE, warning_edge, 0x403123, 0x403123) \
    X(WARNING_TEXT, warning_text, 0xE6B979, 0xE6B979)

typedef enum {
#define THEME_COLOR_ENUM(token, css_name, nitro, predator) THEME_COLOR_##token,
    PNSENSE_THEME_COLORS(THEME_COLOR_ENUM)
#undef THEME_COLOR_ENUM
    THEME_COLOR_COUNT
} ThemeColor;

void theme_select(gboolean predator);
guint32 theme_color(ThemeColor color);
char *theme_css(void);

#define OS_RGB_(value) \
    (((value) >> 16) & 255) / 255.0, (((value) >> 8) & 255) / 255.0, ((value) & 255) / 255.0
#define OS_RGB(token) OS_RGB_(theme_color(THEME_COLOR_##token))
