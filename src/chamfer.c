#include "chamfer.h"
#include <math.h>
#include <string.h>

#define CHAMFER_PX 18.0
#define TAB_SLANT_PX 18.0
#define TRAP_SLANT_PX 10.0

static GdkTexture *texture_from_surface(cairo_surface_t *surf) {
    int w = cairo_image_surface_get_width(surf);
    int h = cairo_image_surface_get_height(surf);
    int stride = cairo_image_surface_get_stride(surf);
    unsigned char *data = cairo_image_surface_get_data(surf);
    GBytes *bytes = g_bytes_new(data, (gsize)stride * (gsize)h);
    GdkMemoryFormat fmt = (G_BYTE_ORDER == G_LITTLE_ENDIAN)
                              ? GDK_MEMORY_B8G8R8A8_PREMULTIPLIED
                              : GDK_MEMORY_A8R8G8B8_PREMULTIPLIED;
    GdkTexture *tex = gdk_memory_texture_new(w, h, fmt, bytes, (gsize)stride);
    g_bytes_unref(bytes);
    return tex;
}

/* --- Left-aligned trapezoidal section header tab --- */

#define OS_TYPE_SECTION_TAB (os_section_tab_get_type())
G_DECLARE_FINAL_TYPE(OsSectionTab, os_section_tab, OS, SECTION_TAB, GtkWidget)

struct _OsSectionTab {
    GtkWidget parent_instance;
    GtkWidget *label;
    GdkTexture *bg_tex;
    int cached_w;
    int cached_h;
    int cached_scale;
};

G_DEFINE_FINAL_TYPE(OsSectionTab, os_section_tab, GTK_TYPE_WIDGET)

static void ensure_section_tab_texture(OsSectionTab *self, int w, int h, int scale) {
    if (self->bg_tex && self->cached_w == w && self->cached_h == h && self->cached_scale == scale)
        return;
    g_clear_object(&self->bg_tex);
    self->cached_w = w;
    self->cached_h = h;
    self->cached_scale = scale;

    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w * scale, h * scale);
    cairo_surface_set_device_scale(surf, scale, scale);
    cairo_t *cr = cairo_create(surf);

    double c = MIN(6.0, MIN(w * 0.4, h * 0.6));
    double slant = MIN(TAB_SLANT_PX, MAX(8.0, w - c - 12.0));
    double dw = (double)w;
    double dh = (double)h;

    cairo_new_path(cr);
    cairo_move_to(cr, c, 0.5);
    cairo_line_to(cr, dw - slant - 0.5, 0.5);
    cairo_line_to(cr, dw - 0.5, dh - 0.5);
    cairo_line_to(cr, 0.5, dh - 0.5);
    cairo_line_to(cr, 0.5, c);
    cairo_close_path(cr);

    /* Vertical gradient #55555c -> #2c2c31 */
    cairo_pattern_t *pat = cairo_pattern_create_linear(0, 0, 0, dh);
    cairo_pattern_add_color_stop_rgb(pat, 0.0, 0x55 / 255.0, 0x55 / 255.0, 0x5c / 255.0);
    cairo_pattern_add_color_stop_rgb(pat, 1.0, 0x2c / 255.0, 0x2c / 255.0, 0x31 / 255.0);
    cairo_set_source(cr, pat);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(pat);

    cairo_set_source_rgb(cr, 0x45 / 255.0, 0x45 / 255.0, 0x4c / 255.0);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    cairo_destroy(cr);
    cairo_surface_flush(surf);
    self->bg_tex = texture_from_surface(surf);
    cairo_surface_destroy(surf);
}

static void os_section_tab_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    OsSectionTab *self = OS_SECTION_TAB(widget);
    int w = gtk_widget_get_width(widget);
    int h = gtk_widget_get_height(widget);
    if (w <= 0 || h <= 0)
        return;

    int scale = MAX(1, gtk_widget_get_scale_factor(widget));
    ensure_section_tab_texture(self, w, h, scale);
    graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, (float)w, (float)h);
    gtk_snapshot_append_texture(snapshot, self->bg_tex, &bounds);
    gtk_widget_snapshot_child(widget, self->label, snapshot);
}

static void os_section_tab_dispose(GObject *obj) {
    OsSectionTab *self = OS_SECTION_TAB(obj);
    g_clear_pointer(&self->label, gtk_widget_unparent);
    g_clear_object(&self->bg_tex);
    G_OBJECT_CLASS(os_section_tab_parent_class)->dispose(obj);
}

static void os_section_tab_class_init(OsSectionTabClass *klass) {
    GObjectClass *oc = G_OBJECT_CLASS(klass);
    GtkWidgetClass *wc = GTK_WIDGET_CLASS(klass);
    oc->dispose = os_section_tab_dispose;
    wc->snapshot = os_section_tab_snapshot;
    gtk_widget_class_set_layout_manager_type(wc, GTK_TYPE_BIN_LAYOUT);
}

static void os_section_tab_init(OsSectionTab *self) {
    gtk_widget_set_halign(GTK_WIDGET(self), GTK_ALIGN_START);
    gtk_widget_set_margin_start(GTK_WIDGET(self), 8);
    gtk_widget_set_margin_top(GTK_WIDGET(self), 8);
    self->label = gtk_label_new("");
    gtk_widget_add_css_class(self->label, "section-title");
    gtk_widget_set_margin_start(self->label, 20);
    gtk_widget_set_margin_end(self->label, 30);
    gtk_widget_set_margin_top(self->label, 7);
    gtk_widget_set_margin_bottom(self->label, 7);
    gtk_widget_set_parent(self->label, GTK_WIDGET(self));
}

static GtkWidget *os_section_tab_new(const char *title) {
    OsSectionTab *self = g_object_new(OS_TYPE_SECTION_TAB, NULL);
    gtk_label_set_text(GTK_LABEL(self->label), title ? title : "");
    return GTK_WIDGET(self);
}

/* --- Chamfered 45° (18px) panel with 2px horizontal stripe texture --- */

struct _OsChamferPanel {
    GtkWidget parent_instance;
    GtkWidget *vbox;
    GtkWidget *header_tab;
    GtkWidget *content_box;

    GdkTexture *bg_tex;
    int cached_w;
    int cached_h;
    int cached_scale;
};

G_DEFINE_FINAL_TYPE(OsChamferPanel, os_chamfer_panel, GTK_TYPE_WIDGET)

static void ensure_panel_texture(OsChamferPanel *self, int w, int h, int scale) {
    if (self->bg_tex && self->cached_w == w && self->cached_h == h && self->cached_scale == scale)
        return;
    g_clear_object(&self->bg_tex);
    self->cached_w = w;
    self->cached_h = h;
    self->cached_scale = scale;

    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w * scale, h * scale);
    cairo_surface_set_device_scale(surf, scale, scale);
    cairo_t *cr = cairo_create(surf);

    double c = MIN(CHAMFER_PX, MIN(w * 0.4, h * 0.4));
    double dw = (double)w;
    double dh = (double)h;

    /* 45-degree 18px chamfered octagonal contour */
    cairo_new_path(cr);
    cairo_move_to(cr, c, 0.5);
    cairo_line_to(cr, dw - c, 0.5);
    cairo_line_to(cr, dw - 0.5, c);
    cairo_line_to(cr, dw - 0.5, dh - c);
    cairo_line_to(cr, dw - c, dh - 0.5);
    cairo_line_to(cr, c, dh - 0.5);
    cairo_line_to(cr, 0.5, dh - c);
    cairo_line_to(cr, 0.5, c);
    cairo_close_path(cr);

    /* Horizontal 2px alternating stripe pattern: #1e1e21 and #1a1a1d */
    cairo_surface_t *tile = cairo_image_surface_create(CAIRO_FORMAT_RGB24, 1, 4);
    cairo_t *tcr = cairo_create(tile);
    cairo_set_source_rgb(tcr, 0x1e / 255.0, 0x1e / 255.0, 0x21 / 255.0);
    cairo_rectangle(tcr, 0, 0, 1, 2);
    cairo_fill(tcr);
    cairo_set_source_rgb(tcr, 0x1a / 255.0, 0x1a / 255.0, 0x1d / 255.0);
    cairo_rectangle(tcr, 0, 2, 1, 2);
    cairo_fill(tcr);
    cairo_destroy(tcr);

    cairo_pattern_t *pat = cairo_pattern_create_for_surface(tile);
    cairo_pattern_set_extend(pat, CAIRO_EXTEND_REPEAT);
    cairo_pattern_set_filter(pat, CAIRO_FILTER_NEAREST);
    cairo_set_source(cr, pat);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(pat);
    cairo_surface_destroy(tile);

    /* Frame: lighter 1px outer line plus darker inner line, like the reference */
    cairo_set_source_rgb(cr, 0x4a / 255.0, 0x4a / 255.0, 0x51 / 255.0);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke_preserve(cr);
    cairo_save(cr);
    cairo_translate(cr, dw / 2.0, dh / 2.0);
    cairo_scale(cr, (dw - 6.0) / dw, (dh - 6.0) / dh);
    cairo_translate(cr, -dw / 2.0, -dh / 2.0);
    cairo_set_source_rgb(cr, 0x0c / 255.0, 0x0c / 255.0, 0x0e / 255.0);
    cairo_stroke(cr);
    cairo_restore(cr);

    cairo_destroy(cr);
    cairo_surface_flush(surf);
    self->bg_tex = texture_from_surface(surf);
    cairo_surface_destroy(surf);
}

static void os_chamfer_panel_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    OsChamferPanel *self = OS_CHAMFER_PANEL(widget);
    int w = gtk_widget_get_width(widget);
    int h = gtk_widget_get_height(widget);
    if (w <= 0 || h <= 0)
        return;

    int scale = MAX(1, gtk_widget_get_scale_factor(widget));
    ensure_panel_texture(self, w, h, scale);
    graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, (float)w, (float)h);
    gtk_snapshot_append_texture(snapshot, self->bg_tex, &bounds);
    gtk_widget_snapshot_child(widget, self->vbox, snapshot);
}

static void os_chamfer_panel_dispose(GObject *obj) {
    OsChamferPanel *self = OS_CHAMFER_PANEL(obj);
    g_clear_pointer(&self->vbox, gtk_widget_unparent);
    g_clear_object(&self->bg_tex);
    G_OBJECT_CLASS(os_chamfer_panel_parent_class)->dispose(obj);
}

static void os_chamfer_panel_class_init(OsChamferPanelClass *klass) {
    GObjectClass *oc = G_OBJECT_CLASS(klass);
    GtkWidgetClass *wc = GTK_WIDGET_CLASS(klass);
    oc->dispose = os_chamfer_panel_dispose;
    wc->snapshot = os_chamfer_panel_snapshot;
    gtk_widget_class_set_layout_manager_type(wc, GTK_TYPE_BIN_LAYOUT);
}

static void os_chamfer_panel_init(OsChamferPanel *self) {
    self->vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_parent(self->vbox, GTK_WIDGET(self));

    self->content_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(self->content_box, 12);
    gtk_widget_set_margin_bottom(self->content_box, 16);
    gtk_widget_set_margin_start(self->content_box, 16);
    gtk_widget_set_margin_end(self->content_box, 16);
    gtk_widget_set_vexpand(self->content_box, TRUE);
}

GtkWidget *os_chamfer_panel_new(const char *title) {
    OsChamferPanel *self = g_object_new(OS_TYPE_CHAMFER_PANEL, NULL);
    self->header_tab = os_section_tab_new(title);
    gtk_box_append(GTK_BOX(self->vbox), self->header_tab);
    gtk_box_append(GTK_BOX(self->vbox), self->content_box);
    return GTK_WIDGET(self);
}

GtkWidget *os_chamfer_panel_get_content(OsChamferPanel *self) {
    g_return_val_if_fail(OS_IS_CHAMFER_PANEL(self), NULL);
    return self->content_box;
}

/* --- Side-by-side trapezoidal tab button (AC / Battery) --- */

struct _OsTrapTab {
    GtkToggleButton parent_instance;
    GdkTexture *bg_tex;
    int cached_w;
    int cached_h;
    int cached_scale;
    guint cached_flags;
};

G_DEFINE_FINAL_TYPE(OsTrapTab, os_trap_tab, GTK_TYPE_TOGGLE_BUTTON)

static void draw_trap_path(cairo_t *cr, double w, double h, double slant) {
    cairo_new_path(cr);
    cairo_move_to(cr, slant, 1.0);
    cairo_line_to(cr, w - slant, 1.0);
    cairo_line_to(cr, w - 1.0, h - 1.0);
    cairo_line_to(cr, 1.0, h - 1.0);
    cairo_close_path(cr);
}

static void ensure_trap_texture(OsTrapTab *self, int w, int h, int scale, GtkStateFlags flags) {
    guint relevant = flags & (GTK_STATE_FLAG_CHECKED | GTK_STATE_FLAG_PRELIGHT |
                              GTK_STATE_FLAG_ACTIVE | GTK_STATE_FLAG_FOCUS_VISIBLE);
    if (self->bg_tex && self->cached_w == w && self->cached_h == h &&
        self->cached_scale == scale && self->cached_flags == relevant) {
        return;
    }
    g_clear_object(&self->bg_tex);
    self->cached_w = w;
    self->cached_h = h;
    self->cached_scale = scale;
    self->cached_flags = relevant;

    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w * scale, h * scale);
    cairo_surface_set_device_scale(surf, scale, scale);
    cairo_t *cr = cairo_create(surf);

    double dw = (double)w;
    double dh = (double)h;
    double slant = MIN(TRAP_SLANT_PX, dw * 0.16);
    gboolean checked = (relevant & GTK_STATE_FLAG_CHECKED) != 0;
    gboolean hover = (relevant & GTK_STATE_FLAG_PRELIGHT) != 0;
    gboolean focused = (relevant & GTK_STATE_FLAG_FOCUS_VISIBLE) != 0;

    draw_trap_path(cr, dw, dh, slant);

    cairo_pattern_t *pat = cairo_pattern_create_linear(0, 0, 0, dh);
    if (checked) {
        /* Active trapezoid: lighter metallic graphite */
        cairo_pattern_add_color_stop_rgb(pat, 0.0, 0x3e / 255.0, 0x3e / 255.0, 0x45 / 255.0);
        cairo_pattern_add_color_stop_rgb(pat, 1.0, 0x2c / 255.0, 0x2c / 255.0, 0x32 / 255.0);
    } else if (hover) {
        cairo_pattern_add_color_stop_rgb(pat, 0.0, 0x2b / 255.0, 0x2b / 255.0, 0x30 / 255.0);
        cairo_pattern_add_color_stop_rgb(pat, 1.0, 0x20 / 255.0, 0x20 / 255.0, 0x24 / 255.0);
    } else {
        /* Inactive trapezoid: darker recessed surface */
        cairo_pattern_add_color_stop_rgb(pat, 0.0, 0x22 / 255.0, 0x22 / 255.0, 0x26 / 255.0);
        cairo_pattern_add_color_stop_rgb(pat, 1.0, 0x19 / 255.0, 0x19 / 255.0, 0x1c / 255.0);
    }
    cairo_set_source(cr, pat);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(pat);

    if (focused) {
        cairo_set_source_rgb(cr, 0xff / 255.0, 0x63 / 255.0, 0x6b / 255.0);
        cairo_set_line_width(cr, 2.0);
    } else if (checked) {
        cairo_set_source_rgb(cr, 0x5c / 255.0, 0x5c / 255.0, 0x66 / 255.0);
        cairo_set_line_width(cr, 1.0);
    } else {
        cairo_set_source_rgb(cr, 0x32 / 255.0, 0x32 / 255.0, 0x38 / 255.0);
        cairo_set_line_width(cr, 1.0);
    }
    cairo_stroke(cr);

    /* Active baseline highlight at bottom edge */
    if (checked && !focused) {
        cairo_set_source_rgb(cr, 0xe2 / 255.0, 0x3a / 255.0, 0x42 / 255.0);
        cairo_set_line_width(cr, 2.0);
        cairo_move_to(cr, 2.0, dh - 1.0);
        cairo_line_to(cr, dw - 2.0, dh - 1.0);
        cairo_stroke(cr);
    }

    cairo_destroy(cr);
    cairo_surface_flush(surf);
    self->bg_tex = texture_from_surface(surf);
    cairo_surface_destroy(surf);
}

static void os_trap_tab_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    OsTrapTab *self = OS_TRAP_TAB(widget);
    int w = gtk_widget_get_width(widget);
    int h = gtk_widget_get_height(widget);
    if (w <= 0 || h <= 0)
        return;

    int scale = MAX(1, gtk_widget_get_scale_factor(widget));
    GtkStateFlags flags = gtk_widget_get_state_flags(widget);
    ensure_trap_texture(self, w, h, scale, flags);

    graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, (float)w, (float)h);
    gtk_snapshot_append_texture(snapshot, self->bg_tex, &bounds);

    GtkWidget *child = gtk_widget_get_first_child(widget);
    if (child)
        gtk_widget_snapshot_child(widget, child, snapshot);
}

static void os_trap_tab_dispose(GObject *obj) {
    OsTrapTab *self = OS_TRAP_TAB(obj);
    g_clear_object(&self->bg_tex);
    G_OBJECT_CLASS(os_trap_tab_parent_class)->dispose(obj);
}

static void os_trap_tab_class_init(OsTrapTabClass *klass) {
    GObjectClass *oc = G_OBJECT_CLASS(klass);
    GtkWidgetClass *wc = GTK_WIDGET_CLASS(klass);
    oc->dispose = os_trap_tab_dispose;
    wc->snapshot = os_trap_tab_snapshot;
}

static void os_trap_tab_init(OsTrapTab *self) {
    (void)self;
    gtk_widget_add_css_class(GTK_WIDGET(self), "trap-tab");
}

GtkWidget *os_trap_tab_new(const char *label) {
    return g_object_new(OS_TYPE_TRAP_TAB, "label", label ? label : "", NULL);
}
