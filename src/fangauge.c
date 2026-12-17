#include "palette.h"
#include "fangauge.h"
#include "render.h"
#include <math.h>

#define GAUGE_SIZE 146
#define GAUGE_MIN_DIAMETER 112
#define GAUGE_PREFERRED_DIAMETER 180
#define GAUGE_MAX_DIAMETER 220
#define GAUGE_CENTER (GAUGE_SIZE / 2.0)
#define RING_RADIUS 42.0
#define FRAME_MS 65
#define RING_SIZE 90

struct _OsFanGauge {
    GtkWidget parent_instance;
    int rpm;
    double target_pct;
    double display_pct;
    double angle;
    gint64 last_us;
    guint timer;
    gboolean reduce_motion;
    gboolean paused;
    int texture_scale;
    GdkTexture *casing;
    GdkTexture *rotor;
    GdkTexture *ring;
    int ring_tenths;
    PangoLayout *rpm_layout;
    PangoLayout *unit_layout;
};

G_DEFINE_FINAL_TYPE(OsFanGauge, os_fan_gauge, GTK_TYPE_WIDGET)

static cairo_t *texture_context(int size, int scale, cairo_surface_t **surface) {
    *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, size * scale, size * scale);
    cairo_surface_set_device_scale(*surface, scale, scale);
    cairo_t *cr = cairo_create(*surface);
    cairo_translate(cr, size / 2.0, size / 2.0);
    return cr;
}

static void circle(cairo_t *cr, double radius) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, 0, 0, radius, 0, 2 * G_PI);
}

static GdkTexture *draw_casing(int scale) {
    cairo_surface_t *surface;
    cairo_t *cr = texture_context(GAUGE_SIZE, scale, &surface);

    cairo_pattern_t *rim = cairo_pattern_create_linear(0, -71, 0, 71);
    cairo_pattern_add_color_stop_rgb(rim, 0, OS_RGB(EDGE_LIGHT));
    cairo_pattern_add_color_stop_rgb(rim, 0.125, OS_RGB(FAN_RIM_MID));
    cairo_pattern_add_color_stop_rgb(rim, 1, OS_RGB(PANEL));
    circle(cr, 71);
    cairo_set_source(cr, rim);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(rim);
    cairo_set_line_width(cr, 1.0);
    cairo_set_source_rgb(cr, OS_RGB(METAL));
    cairo_stroke(cr);

    circle(cr, 63);
    cairo_set_source_rgb(cr, OS_RGB(BG));
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, OS_RGB(EDGE));
    cairo_stroke(cr);

    cairo_set_source_rgba(cr, OS_RGB(MUTED), 0.24);
    for (int tick = 0; tick < 48; tick++) {
        double angle = tick * G_PI / 24;
        double radius = tick % 6 == 0 ? 65.0 : 67.0;
        cairo_move_to(cr, radius * cos(angle), radius * sin(angle));
        cairo_line_to(cr, 69 * cos(angle), 69 * sin(angle));
    }
    cairo_stroke(cr);

    cairo_pattern_t *hub = cairo_pattern_create_linear(0, -RING_RADIUS, 0, RING_RADIUS);
    cairo_pattern_add_color_stop_rgb(hub, 0, OS_RGB(HEADER));
    cairo_pattern_add_color_stop_rgb(hub, 1, OS_RGB(RECESS));
    circle(cr, RING_RADIUS);
    cairo_set_source(cr, hub);
    cairo_fill_preserve(cr);
    cairo_pattern_destroy(hub);
    cairo_set_source_rgb(cr, OS_RGB(ACCENT_EDGE));
    cairo_set_line_width(cr, 2.5);
    cairo_stroke(cr);

    cairo_destroy(cr);
    return os_texture_take_surface(surface);
}

static GdkTexture *draw_rotor(int scale) {
    cairo_surface_t *surface;
    cairo_t *cr = texture_context(GAUGE_SIZE, scale, &surface);

    /* Trim one swept airfoil against concentric arcs, then repeat it around the rotor. */
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    circle(cr, 61.5);
    circle(cr, 45.5);
    cairo_clip(cr);

    cairo_pattern_t *metal = cairo_pattern_create_radial(0, 0, 45, 0, 0, 62);
    cairo_pattern_add_color_stop_rgb(metal, 0, OS_RGB(RAISED));
    cairo_pattern_add_color_stop_rgb(metal, 0.286, OS_RGB(FAN_BLADE_MID));
    cairo_pattern_add_color_stop_rgb(metal, 1, OS_RGB(METAL_LIGHT));

    for (int blade = 0; blade < 11; blade++) {
        cairo_save(cr);
        cairo_rotate(cr, blade * 2.0 * G_PI / 11);
        cairo_move_to(cr, 43, 2);
        cairo_curve_to(cr, 53, 1, 57, -11, 58, -21);
        cairo_curve_to(cr, 62, -17, 63, -13, 62, -9);
        cairo_curve_to(cr, 58, 3, 52, 11, 43, 12);
        cairo_close_path(cr);
        cairo_set_source(cr, metal);
        cairo_fill_preserve(cr);
        cairo_set_source_rgba(cr, OS_RGB(MUTED), 0.38);
        cairo_set_line_width(cr, 0.8);
        cairo_stroke(cr);
        cairo_restore(cr);
    }
    cairo_pattern_destroy(metal);

    cairo_destroy(cr);
    return os_texture_take_surface(surface);
}

static GdkTexture *draw_ring(int tenths, int scale) {
    cairo_surface_t *surface;
    cairo_t *cr = texture_context(RING_SIZE, scale, &surface);
    cairo_set_source_rgb(cr, OS_RGB(ACCENT));
    cairo_set_line_width(cr, 2.5);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_arc(cr, 0, 0, RING_RADIUS, -G_PI / 2.0,
              -G_PI / 2.0 + 2.0 * G_PI * tenths / 1000.0);
    cairo_stroke(cr);
    cairo_destroy(cr);
    return os_texture_take_surface(surface);
}

static void draw_layout(GtkSnapshot *snapshot, PangoLayout *layout, float y, const GdkRGBA *color) {
    PangoRectangle ink;
    pango_layout_get_extents(layout, &ink, NULL);
    gtk_snapshot_save(snapshot);
    gtk_snapshot_translate(snapshot,
        &GRAPHENE_POINT_INIT(-((float)ink.x + ink.width / 2.0f) / PANGO_SCALE,
                             y - ((float)ink.y + ink.height / 2.0f) / PANGO_SCALE));
    gtk_snapshot_append_layout(snapshot, layout, color);
    gtk_snapshot_restore(snapshot);
}

static GtkSizeRequestMode os_fan_gauge_get_request_mode(GtkWidget *widget) {
    (void)widget;
    return GTK_SIZE_REQUEST_HEIGHT_FOR_WIDTH;
}

static void os_fan_gauge_measure(GtkWidget *widget, GtkOrientation orientation, int for_size,
                                 int *minimum, int *natural, int *min_baseline, int *nat_baseline) {
    (void)widget;
    *minimum = GAUGE_MIN_DIAMETER;
    *natural = GAUGE_PREFERRED_DIAMETER;
    if (orientation == GTK_ORIENTATION_VERTICAL && for_size >= 0)
        *natural = CLAMP(for_size, GAUGE_MIN_DIAMETER, GAUGE_PREFERRED_DIAMETER);
    *min_baseline = -1;
    *nat_baseline = -1;
}

static void os_fan_gauge_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    OsFanGauge *self = OS_FAN_GAUGE(widget);
    int width = gtk_widget_get_width(widget);
    int height = gtk_widget_get_height(widget);
    int diameter = MIN(GAUGE_MAX_DIAMETER, MIN(width, height));
    if (diameter <= 0)
        return;

    float factor = diameter / (float)GAUGE_SIZE;
    int device_scale = gtk_widget_get_scale_factor(widget);
    /* Keep the cached raster crisp without rebuilding it for each pixel of a resize. */
    int scale = MAX(device_scale, (int)ceilf(factor * device_scale));
    if (self->texture_scale != scale) {
        g_clear_object(&self->casing);
        g_clear_object(&self->rotor);
        self->casing = draw_casing(scale);
        self->rotor = draw_rotor(scale);
        self->texture_scale = scale;
        self->ring_tenths = -1;
    }

    graphene_rect_t bounds = GRAPHENE_RECT_INIT(-GAUGE_CENTER, -GAUGE_CENTER, GAUGE_SIZE, GAUGE_SIZE);
    gtk_snapshot_save(snapshot);
    gtk_snapshot_translate(snapshot, &GRAPHENE_POINT_INIT(width / 2.0f, height / 2.0f));
    gtk_snapshot_save(snapshot);
    gtk_snapshot_scale(snapshot, factor, factor);
    gtk_snapshot_append_texture(snapshot, self->casing, &bounds);

    gtk_snapshot_save(snapshot);
    gtk_snapshot_rotate(snapshot, (float)self->angle);
    gtk_snapshot_append_texture(snapshot, self->rotor, &bounds);
    gtk_snapshot_restore(snapshot);

    int tenths = (int)round(self->display_pct * 10.0);
    if (self->ring_tenths != tenths) {
        self->ring_tenths = tenths;
        g_clear_object(&self->ring);
        if (tenths > 0)
            self->ring = draw_ring(tenths, scale);
    }
    if (self->ring) {
        graphene_rect_t ring_bounds = GRAPHENE_RECT_INIT(-RING_SIZE / 2.0, -RING_SIZE / 2.0,
                                                         RING_SIZE, RING_SIZE);
        gtk_snapshot_append_texture(snapshot, self->ring, &ring_bounds);
    }

    gtk_snapshot_restore(snapshot);

    const GdkRGBA value = {OS_RGB(INK), 1};
    const GdkRGBA unit = {OS_RGB(MUTED), 1};
    draw_layout(snapshot, self->rpm_layout, -5, &value);
    draw_layout(snapshot, self->unit_layout, 15, &unit);
    gtk_snapshot_restore(snapshot);
}

static gboolean gauge_is_animating(OsFanGauge *self) {
    return !self->paused && !self->reduce_motion && gtk_widget_get_mapped(GTK_WIDGET(self)) &&
           (self->rpm > 0 || self->display_pct != self->target_pct);
}

static gboolean gauge_frame(gpointer data) {
    OsFanGauge *self = data;
    gint64 now = g_get_monotonic_time();
    double dt = CLAMP((now - self->last_us) / 1000000.0, 0.0, 0.15);
    self->last_us = now;

    if (self->rpm > 0)
        self->angle = fmod(self->angle + MIN(200.0, self->rpm * 0.04) * dt, 360.0);

    double remaining = self->target_pct - self->display_pct;
    if (fabs(remaining) <= 0.2)
        self->display_pct = self->target_pct;
    else
        self->display_pct += remaining * (1.0 - exp(-dt / 0.19));

    gtk_widget_queue_draw(GTK_WIDGET(self));
    if (gauge_is_animating(self))
        return G_SOURCE_CONTINUE;
    self->timer = 0;
    return G_SOURCE_REMOVE;
}

static void sync_timer(OsFanGauge *self) {
    if (!gauge_is_animating(self)) {
        g_clear_handle_id(&self->timer, g_source_remove);
    } else if (!self->timer) {
        self->last_us = g_get_monotonic_time();
        self->timer = g_timeout_add(FRAME_MS, gauge_frame, self);
    }
}

static void os_fan_gauge_map(GtkWidget *widget) {
    GTK_WIDGET_CLASS(os_fan_gauge_parent_class)->map(widget);
    sync_timer(OS_FAN_GAUGE(widget));
}

static void os_fan_gauge_unmap(GtkWidget *widget) {
    GTK_WIDGET_CLASS(os_fan_gauge_parent_class)->unmap(widget);
    sync_timer(OS_FAN_GAUGE(widget));
}

static void os_fan_gauge_dispose(GObject *object) {
    OsFanGauge *self = OS_FAN_GAUGE(object);
    g_clear_handle_id(&self->timer, g_source_remove);
    g_clear_object(&self->casing);
    g_clear_object(&self->rotor);
    g_clear_object(&self->ring);
    g_clear_object(&self->rpm_layout);
    g_clear_object(&self->unit_layout);
    G_OBJECT_CLASS(os_fan_gauge_parent_class)->dispose(object);
}

static void os_fan_gauge_class_init(OsFanGaugeClass *klass) {
    G_OBJECT_CLASS(klass)->dispose = os_fan_gauge_dispose;
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);
    widget_class->get_request_mode = os_fan_gauge_get_request_mode;
    widget_class->measure = os_fan_gauge_measure;
    widget_class->snapshot = os_fan_gauge_snapshot;
    widget_class->map = os_fan_gauge_map;
    widget_class->unmap = os_fan_gauge_unmap;
    gtk_widget_class_set_accessible_role(widget_class, GTK_ACCESSIBLE_ROLE_IMG);
}

static PangoLayout *gauge_layout(GtkWidget *widget, const char *text, const char *font,
                                double size, double tracking) {
    PangoLayout *layout = gtk_widget_create_pango_layout(widget, text);
    PangoFontDescription *description = pango_font_description_from_string(font);
    pango_font_description_set_absolute_size(description, size * PANGO_SCALE);
    pango_layout_set_font_description(layout, description);
    pango_font_description_free(description);
    PangoAttrList *attributes = pango_attr_list_new();
    pango_attr_list_insert(attributes, pango_attr_letter_spacing_new(tracking * PANGO_SCALE));
    pango_layout_set_attributes(layout, attributes);
    pango_attr_list_unref(attributes);
    return layout;
}

static void os_fan_gauge_init(OsFanGauge *self) {
    self->rpm = -1;
    self->rpm_layout = gauge_layout(GTK_WIDGET(self), "—", "monospace Bold", 24, -0.6);
    self->unit_layout = gauge_layout(GTK_WIDGET(self), "RPM", "sans Bold", 9, 1.2);
}

GtkWidget *os_fan_gauge_new(const char *accessible_name) {
    GtkWidget *widget = g_object_new(OS_TYPE_FAN_GAUGE, NULL);
    gtk_accessible_update_property(GTK_ACCESSIBLE(widget), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                   accessible_name, -1);
    return widget;
}

void os_fan_gauge_set_values(OsFanGauge *self, int rpm, double target_pct, gboolean reduce_motion) {
    g_return_if_fail(OS_IS_FAN_GAUGE(self));
    gboolean changed = self->rpm != rpm;
    if (changed) {
        self->rpm = rpm;
        char text[24] = "—";
        if (rpm >= 0)
            g_snprintf(text, sizeof(text), "%d", rpm);
        pango_layout_set_text(self->rpm_layout, text, -1);
    }

    self->target_pct = CLAMP(target_pct, 0.0, 100.0);
    self->reduce_motion = reduce_motion;
    if (reduce_motion) {
        changed |= self->display_pct != self->target_pct;
        self->display_pct = self->target_pct;
    }
    sync_timer(self);
    if (changed)
        gtk_widget_queue_draw(GTK_WIDGET(self));
}

void os_fan_gauge_set_paused(OsFanGauge *self, gboolean paused) {
    g_return_if_fail(OS_IS_FAN_GAUGE(self));
    self->paused = paused;
    sync_timer(self);
}
