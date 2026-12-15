#include "fangauge.h"
#include <math.h>
#include <string.h>

#define PI 3.141592653589793
#define GAUGE_SIZE 170

struct _OsFanGauge {
    GtkWidget parent_instance;

    int rpm;
    double target_pct;
    double display_pct;
    double angle_rad;

    gint64 last_us;
    gint64 last_draw_us;
    guint tick_id;

    gboolean reduce_motion;
    gboolean paused;

    GdkTexture *blades_tex;
    int blades_scale;

    GdkTexture *hub_tex;
    int hub_scale;
    int hub_rpm;
    int hub_pct_tenths;
};

G_DEFINE_FINAL_TYPE(OsFanGauge, os_fan_gauge, GTK_TYPE_WIDGET)

static GdkTexture *texture_from_cairo_surface(cairo_surface_t *surf) {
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

static void text_at(cairo_t *cr, double x, double y, const char *s,
                    double size, double r, double g, double b, gboolean bold) {
    cairo_set_source_rgb(cr, r, g, b);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t e;
    cairo_text_extents(cr, s, &e);
    cairo_move_to(cr, x - e.width / 2.0 - e.x_bearing, y - e.height / 2.0 - e.y_bearing);
    cairo_show_text(cr, s);
}

static void ensure_blades_texture(OsFanGauge *self, int scale) {
    if (self->blades_tex && self->blades_scale == scale)
        return;
    g_clear_object(&self->blades_tex);
    self->blades_scale = scale;

    int px = GAUGE_SIZE * scale;
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, px, px);
    cairo_surface_set_device_scale(surf, scale, scale);
    cairo_t *cr = cairo_create(surf);
    cairo_translate(cr, GAUGE_SIZE / 2.0, GAUGE_SIZE / 2.0);
    cairo_set_source_rgb(cr, 0.42, 0.42, 0.45); /* #6b6b73 */
    cairo_set_line_width(cr, 2.5);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    for (int j = 0; j < 24; j++) {
        double a = j * PI / 12.0;
        double x0 = 56.0 * cos(a);
        double y0 = 56.0 * sin(a);
        double cx = 66.0 * cos(a + 0.20);
        double cy = 66.0 * sin(a + 0.20);
        double x1 = 77.0 * cos(a + 0.12);
        double y1 = 77.0 * sin(a + 0.12);
        cairo_move_to(cr, x0, y0);
        cairo_curve_to(cr, (x0 + 2.0 * cx) / 3.0, (y0 + 2.0 * cy) / 3.0,
                       (x1 + 2.0 * cx) / 3.0, (y1 + 2.0 * cy) / 3.0, x1, y1);
        cairo_stroke(cr);
    }
    cairo_destroy(cr);
    cairo_surface_flush(surf);
    self->blades_tex = texture_from_cairo_surface(surf);
    cairo_surface_destroy(surf);
}

static void ensure_hub_texture(OsFanGauge *self, int scale) {
    int pct_tenths = (int)llround(CLAMP(self->display_pct, 0.0, 100.0) * 10.0);
    if (self->hub_tex && self->hub_scale == scale &&
        self->hub_rpm == self->rpm && self->hub_pct_tenths == pct_tenths) {
        return;
    }
    g_clear_object(&self->hub_tex);
    self->hub_scale = scale;
    self->hub_rpm = self->rpm;
    self->hub_pct_tenths = pct_tenths;

    int px = GAUGE_SIZE * scale;
    cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, px, px);
    cairo_surface_set_device_scale(surf, scale, scale);
    cairo_t *cr = cairo_create(surf);
    cairo_translate(cr, GAUGE_SIZE / 2.0, GAUGE_SIZE / 2.0);

    /* Hub circle (#222226 fill, #5a2a30 border) */
    cairo_set_source_rgb(cr, 0.133, 0.133, 0.149);
    cairo_arc(cr, 0, 0, 50.0, 0, 2.0 * PI);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.353, 0.165, 0.188);
    cairo_set_line_width(cr, 3.0);
    cairo_stroke(cr);

    /* Power arc (#e23a42) */
    double pct = pct_tenths / 10.0;
    if (pct > 0.5) {
        double start = -PI / 2.0;
        double end = start + (2.0 * PI) * (pct / 100.0);
        cairo_set_source_rgb(cr, 0.886, 0.227, 0.259);
        cairo_set_line_width(cr, 3.0);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_arc(cr, 0, 0, 50.0, start, end);
        cairo_stroke(cr);
    }

    char buf[32];
    if (self->rpm >= 0)
        g_snprintf(buf, sizeof(buf), "%d", self->rpm);
    else
        g_strlcpy(buf, "--", sizeof(buf));
    text_at(cr, 0, -4, buf, 26, 1.0, 1.0, 1.0, TRUE);
    text_at(cr, 0, 18, "RPM", 11, 0.635, 0.635, 0.667, FALSE);

    cairo_destroy(cr);
    cairo_surface_flush(surf);
    self->hub_tex = texture_from_cairo_surface(surf);
    cairo_surface_destroy(surf);
}

static void os_fan_gauge_measure(GtkWidget *widget, GtkOrientation orientation,
                                 int for_size, int *minimum, int *natural,
                                 int *minimum_baseline, int *natural_baseline) {
    (void)widget; (void)orientation; (void)for_size;
    *minimum = GAUGE_SIZE;
    *natural = GAUGE_SIZE;
    *minimum_baseline = -1;
    *natural_baseline = -1;
}

static void os_fan_gauge_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    OsFanGauge *self = OS_FAN_GAUGE(widget);
    int w = gtk_widget_get_width(widget);
    int h = gtk_widget_get_height(widget);
    if (w <= 0 || h <= 0)
        return;

    int scale = MAX(1, gtk_widget_get_scale_factor(widget));
    ensure_blades_texture(self, scale);
    ensure_hub_texture(self, scale);

    float cx = w / 2.0f;
    float cy = h / 2.0f;
    float half = GAUGE_SIZE / 2.0f;
    graphene_rect_t bounds = GRAPHENE_RECT_INIT(-half, -half, (float)GAUGE_SIZE, (float)GAUGE_SIZE);

    gtk_snapshot_save(snapshot);
    gtk_snapshot_translate(snapshot, &GRAPHENE_POINT_INIT(cx, cy));
    if (!self->reduce_motion && self->rpm > 0) {
        float deg = (float)(self->angle_rad * (180.0 / PI));
        gtk_snapshot_rotate(snapshot, deg);
    }
    gtk_snapshot_append_texture(snapshot, self->blades_tex, &bounds);
    gtk_snapshot_restore(snapshot);

    graphene_rect_t hub_bounds = GRAPHENE_RECT_INIT(cx - half, cy - half, (float)GAUGE_SIZE, (float)GAUGE_SIZE);
    gtk_snapshot_append_texture(snapshot, self->hub_tex, &hub_bounds);
}

static gboolean os_fan_gauge_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer data) {
    (void)clock;
    (void)data;
    OsFanGauge *self = OS_FAN_GAUGE(widget);

    if (self->paused || !gtk_widget_get_mapped(widget)) {
        self->last_us = 0;
        return G_SOURCE_CONTINUE;
    }

    gboolean need_ring = fabs(self->display_pct - self->target_pct) > 0.2;
    gboolean need_spin = (!self->reduce_motion && self->rpm > 0);

    if (!need_spin && !need_ring) {
        self->last_us = 0;
        return G_SOURCE_CONTINUE;
    }

    gint64 now = g_get_monotonic_time();
    if (self->last_us == 0) {
        self->last_us = now;
        self->last_draw_us = now;
        return G_SOURCE_CONTINUE;
    }

    double dt = CLAMP((double)(now - self->last_us) / 1000000.0, 0.0, 0.1);
    self->last_us = now;

    if (need_spin) {
        /* Period in s = 5000 / RPM => omega = 2*PI*RPM / 5000 rad/s (no angle jump) */
        double omega = (2.0 * PI * (double)self->rpm) / 5000.0;
        self->angle_rad = fmod(self->angle_rad + omega * dt, 2.0 * PI);
    }

    if (need_ring) {
        if (self->reduce_motion) {
            self->display_pct = self->target_pct;
        } else {
            double step = dt / 0.8;
            if (step >= 1.0)
                self->display_pct = self->target_pct;
            else
                self->display_pct += (self->target_pct - self->display_pct) * (1.0 - pow(1.0 - step, 2.0));
        }
    }

    /* ~20 fps GPU texture transform update to keep compositor & CPU overhead low */
    if ((now - self->last_draw_us) >= 50000 || !need_spin) {
        self->last_draw_us = now;
        gtk_widget_queue_draw(widget);
    }
    return G_SOURCE_CONTINUE;
}

static void os_fan_gauge_dispose(GObject *obj) {
    OsFanGauge *self = OS_FAN_GAUGE(obj);
    if (self->tick_id) {
        gtk_widget_remove_tick_callback(GTK_WIDGET(self), self->tick_id);
        self->tick_id = 0;
    }
    g_clear_object(&self->blades_tex);
    g_clear_object(&self->hub_tex);
    G_OBJECT_CLASS(os_fan_gauge_parent_class)->dispose(obj);
}

static void os_fan_gauge_class_init(OsFanGaugeClass *klass) {
    GObjectClass *oc = G_OBJECT_CLASS(klass);
    GtkWidgetClass *wc = GTK_WIDGET_CLASS(klass);
    oc->dispose = os_fan_gauge_dispose;
    wc->measure = os_fan_gauge_measure;
    wc->snapshot = os_fan_gauge_snapshot;
}

static void os_fan_gauge_init(OsFanGauge *self) {
    self->rpm = -1;
    self->hub_rpm = -999;
    self->hub_pct_tenths = -999;
    self->tick_id = gtk_widget_add_tick_callback(GTK_WIDGET(self), os_fan_gauge_tick, NULL, NULL);
}

GtkWidget *os_fan_gauge_new(const char *accessible_name) {
    OsFanGauge *g = g_object_new(OS_TYPE_FAN_GAUGE, NULL);
    gtk_widget_set_halign(GTK_WIDGET(g), GTK_ALIGN_CENTER);
    if (accessible_name) {
        gtk_accessible_update_property(GTK_ACCESSIBLE(g),
                                       GTK_ACCESSIBLE_PROPERTY_LABEL, accessible_name, -1);
    }
    return GTK_WIDGET(g);
}

void os_fan_gauge_set_values(OsFanGauge *self, int rpm, double target_pct, gboolean reduce_motion) {
    g_return_if_fail(OS_IS_FAN_GAUGE(self));
    gboolean changed = (self->rpm != rpm || self->reduce_motion != reduce_motion);
    self->rpm = rpm;
    self->target_pct = CLAMP(target_pct, 0.0, 100.0);
    self->reduce_motion = reduce_motion;
    if (reduce_motion)
        self->display_pct = self->target_pct;
    if (changed || rpm <= 0)
        gtk_widget_queue_draw(GTK_WIDGET(self));
}

void os_fan_gauge_set_paused(OsFanGauge *self, gboolean paused) {
    g_return_if_fail(OS_IS_FAN_GAUGE(self));
    self->paused = paused;
    if (paused)
        self->last_us = 0;
}
