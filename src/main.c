#define _POSIX_C_SOURCE 200809L

#include <gtk/gtk.h>
#include <gio/gio.h>
#include <math.h>
#include <string.h>
#include <unistd.h>

#include "backend.h"
#include "driver.h"
#include "settings.h"

static void capture_paintable_to_png(GtkWidget *w, GdkPaintable *paintable, const char *path) {
    if (!w || !paintable || !path || !*path)
        return;
    int width = gtk_widget_get_width(w);
    int height = gtk_widget_get_height(w);
    if (width <= 0 || height <= 0)
        return;
    GtkSnapshot *snap = gtk_snapshot_new();
    gdk_paintable_snapshot(paintable, snap, (double)width, (double)height);
    GskRenderNode *node = gtk_snapshot_free_to_node(snap);
    if (!node)
        return;
    GskRenderer *renderer = gtk_native_get_renderer(GTK_NATIVE(w));
    if (renderer) {
        graphene_rect_t bounds = GRAPHENE_RECT_INIT(0, 0, (float)width, (float)height);
        GdkTexture *tex = gsk_renderer_render_texture(renderer, node, &bounds);
        if (tex) {
            gdk_texture_save_to_png(tex, path);
            g_object_unref(tex);
        }
    }
    gsk_render_node_unref(node);
}

#define HISTORY 120
#define PI 3.141592653589793

typedef struct {
    SenseBackend backend;
    GMutex backend_lock;
    SenseSample sample;
    DriverDiagnostics diag;
    gboolean diag_ready;

    GtkWidget *window, *status, *model, *power, *message;
    GtkWidget *gauge[2], *chart[2], *metric[2], *range[2];
    GtkWidget *fan_hint, *dev_label[2];
    GtkWidget *mode[3], *sliders[2], *apply_fans, *profile, *apply_profile;
    GtkStringList *profiles;

    char choices[256];
    char last_synced_profile[64];
    int temps[2][HISTORY], loads[2][HISTORY];
    unsigned head, count, timer;

    gboolean nvidia;
    gboolean poll_in_flight;
    gboolean op_in_flight;
    gboolean custom_editing;
    gboolean sliders_initialized;
    gboolean suspended;
    gboolean window_inactive;
    gboolean captured;
    GdkPaintable *capture_paintable;

    GDBusConnection *sys_bus;
    guint sleep_sub_id;
} App;

typedef struct {
    App *app;
    int index;
} DrawData;

/* Preserve exact OpenSense visual design system */
static const char css[] =
"window.sense {background:#121214;color:#e8e8eb;}"
".brand {font-size:25px;font-weight:800;letter-spacing:5px;color:#e7e7ea;}"
".subtle {color:#a4a4aa;font-size:12px;}"
".panel {background:#1a1a1d;border:1px solid #434347;border-radius:5px;padding:12px;}"
".section {background:linear-gradient(to right,#39393e,#242427);border-left:3px solid #e23a42;padding:7px 12px;font-weight:700;font-size:13px;color:#ebebee;}"
"button {border-radius:4px;min-height:28px;}"
"button.mode {background:#222225;border:1px solid #36363a;color:#c4c4c9;padding:7px 12px;}"
"button.mode:checked {background:#352023;border-color:#d63d44;color:#ff666b;}"
"button.action {background:#a72930;color:white;border:1px solid #ce3b43;}"
"button:disabled {opacity:0.48;}"
".device {font-size:13px;font-weight:bold;color:#d6d6da;}"
".metric {font-size:15px;font-weight:bold;color:#f35b60;}"
".message {font-size:12px;color:#e6a45d;}"
"scale trough highlight {background:#d63a42;}";

static void trigger_poll_async(App *a);
static void trigger_diag_async(App *a);
static void on_settings_hardware_changed(gpointer data);

static GtkWidget *label(const char *v, const char *klass) {
    GtkWidget *w = gtk_label_new(v);
    if (klass)
        gtk_widget_add_css_class(w, klass);
    gtk_label_set_xalign(GTK_LABEL(w), 0);
    return w;
}

static GtkWidget *box(GtkOrientation o, int spacing) {
    return gtk_box_new(o, spacing);
}

static void add(GtkWidget *b, GtkWidget *w) {
    gtk_box_append(GTK_BOX(b), w);
}

static GtkWidget *panel(const char *title) {
    GtkWidget *b = box(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_add_css_class(b, "panel");
    add(b, label(title, "section"));
    return b;
}

static GtkWidget *button(const char *title, const char *klass) {
    GtkWidget *w = gtk_button_new_with_label(title);
    if (klass)
        gtk_widget_add_css_class(w, klass);
    return w;
}

static void msg(App *a, const char *v) {
    if (a->message && GTK_IS_LABEL(a->message))
        gtk_label_set_text(GTK_LABEL(a->message), v);
}

static void text_at(cairo_t *cr, double x, double y, const char *s,
                    double size, double r, double g, double b, gboolean bold) {
    cairo_set_source_rgb(cr, r, g, b);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t e;
    cairo_text_extents(cr, s, &e);
    cairo_move_to(cr, x - e.width / 2 - e.x_bearing, y - e.height / 2 - e.y_bearing);
    cairo_show_text(cr, s);
}

static void gauge_draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data) {
    (void)area;
    DrawData *d = data;
    App *a = d->app;
    int i = d->index;
    double scale = MIN(w / 190.0, h / 170.0);
    cairo_translate(cr, w / 2.0, h / 2.0);
    cairo_scale(cr, scale, scale);
    int rpm = a->sample.rpm[i], pct = a->sample.fan[i];
    cairo_set_source_rgb(cr, .075, .075, .085);
    cairo_arc(cr, 0, 0, 65, 0, 2 * PI);
    cairo_fill(cr);
    for (int j = 0; j < 32; j++) {
        cairo_save(cr);
        cairo_rotate(cr, j * 2 * PI / 32);
        gboolean hot = pct > 0 && j * 100 < 32 * pct;
        cairo_set_source_rgb(cr, hot ? .82 : .37, hot ? .16 : .37, hot ? .20 : .40);
        cairo_set_line_width(cr, 2.5);
        cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
        cairo_move_to(cr, 0, -57);
        cairo_curve_to(cr, 6, -65, 15, -69, 18, -78);
        cairo_stroke(cr);
        cairo_restore(cr);
    }
    cairo_set_source_rgb(cr, .12, .12, .14);
    cairo_arc(cr, 0, 0, 52, 0, 2 * PI);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, .54, .15, .18);
    cairo_set_line_width(cr, 2);
    cairo_stroke(cr);
    char buf[32];
    if (rpm >= 0)
        g_snprintf(buf, sizeof(buf), "%d", rpm);
    else
        g_strlcpy(buf, "—", sizeof(buf));
    text_at(cr, 0, -5, buf, 29, .96, .96, .97, TRUE);
    text_at(cr, 0, 19, "RPM", 10, .65, .65, .68, FALSE);
}

static void chart_draw(GtkDrawingArea *area, cairo_t *cr, int w, int h, gpointer data) {
    (void)area;
    DrawData *d = data;
    App *a = d->app;
    int i = d->index;
    double x0 = 1, y0 = 1, cw = MAX(1, w - 2), ch = MAX(1, h - 2);
    cairo_set_source_rgb(cr, .055, .055, .065);
    cairo_paint(cr);
    cairo_set_line_width(cr, 1);
    cairo_set_source_rgb(cr, .16, .13, .15);
    for (int j = 0; j <= 12; j++) {
        double x = x0 + cw * j / 12;
        cairo_move_to(cr, x, y0);
        cairo_line_to(cr, x, y0 + ch);
    }
    for (int j = 0; j <= 4; j++) {
        double y = y0 + ch * j / 4;
        cairo_move_to(cr, x0, y);
        cairo_line_to(cr, x0 + cw, y);
    }
    cairo_stroke(cr);
    for (int series = 0; series < 2; series++) {
        int *values = series ? a->loads[i] : a->temps[i];
        cairo_set_source_rgb(cr, series ? .94 : .94, series ? .62 : .22, series ? .27 : .27);
        cairo_set_line_width(cr, 1.6);
        gboolean started = FALSE;
        for (unsigned j = 0; j < a->count; j++) {
            unsigned idx = (a->head + HISTORY - a->count + j) % HISTORY;
            int val = values[idx];
            if (val < 0) {
                started = FALSE;
                continue;
            }
            double x = x0 + cw * (HISTORY - a->count + j) / (HISTORY - 1);
            double y = y0 + ch * (1.0 - CLAMP(val, 0, series ? 100 : 120) / (series ? 100.0 : 120.0));
            if (started)
                cairo_line_to(cr, x, y);
            else
                cairo_move_to(cr, x, y);
            started = TRUE;
            if (j + 1 == a->count) {
                cairo_stroke(cr);
                cairo_arc(cr, x, y, 1.5, 0, 2 * PI);
                cairo_fill(cr);
            }
        }
        cairo_stroke(cr);
    }
}

static GtkWidget *drawing(App *a, int i, gboolean gauge) {
    GtkWidget *w = gtk_drawing_area_new();
    DrawData *d = g_new(DrawData, 1);
    *d = (DrawData){a, i};
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(w), gauge ? gauge_draw : chart_draw, d, g_free);
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(w), gauge ? 190 : 320);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(w), gauge ? 170 : 80);
    gtk_widget_set_hexpand(w, TRUE);
    gtk_widget_set_tooltip_text(w, gauge
                                       ? "Actual measured fan speed (RPM) from Acer hwmon"
                                       : "Last 120 samples; red: temperature (0–120°C), amber: utilization (0–100%)");
    return w;
}

static void sync_profiles(App *a) {
    SenseSample *s = &a->sample;
    gboolean choices_changed = (strcmp(a->choices, s->choices) != 0);
    gboolean profile_changed = (strcmp(a->last_synced_profile, s->profile) != 0);

    if (choices_changed) {
        g_strlcpy(a->choices, s->choices, sizeof(a->choices));
        guint n = g_list_model_get_n_items(G_LIST_MODEL(a->profiles));
        gtk_string_list_splice(a->profiles, 0, n, NULL);
        g_auto(GStrv) tokens = g_strsplit_set(s->choices, " \t\n", -1);
        for (int i = 0; tokens[i]; i++) {
            if (*tokens[i])
                gtk_string_list_append(a->profiles, tokens[i]);
        }
    }

    if (choices_changed || profile_changed) {
        g_strlcpy(a->last_synced_profile, s->profile, sizeof(a->last_synced_profile));
        guint n = g_list_model_get_n_items(G_LIST_MODEL(a->profiles));
        for (guint i = 0; i < n; i++) {
            if (!g_strcmp0(gtk_string_list_get_string(a->profiles, i), s->profile)) {
                gtk_drop_down_set_selected(GTK_DROP_DOWN(a->profile), i);
                break;
            }
        }
    }

    gboolean can_profile = !a->op_in_flight && *s->choices &&
                           (s->profile_writable || (s->profile_available && sense_polkit_available()));
    gtk_widget_set_sensitive(a->profile, can_profile);
    gtk_widget_set_sensitive(a->apply_profile, can_profile);
}

static void update_status_banner(App *a) {
    const SenseSample *s = &a->sample;
    gboolean polkit = sense_polkit_available();

    if (s->driver) {
        if (s->fan_writable)
            gtk_label_set_text(GTK_LABEL(a->status), "DRIVER CONNECTED");
        else if (polkit)
            gtk_label_set_text(GTK_LABEL(a->status), "DRIVER CONNECTED · POLKIT AUTH");
        else
            gtk_label_set_text(GTK_LABEL(a->status), "DRIVER CONNECTED · READ ONLY");
    } else if (a->diag_ready) {
        switch (a->diag.state) {
        case DRIVER_STATE_INSTALLED_NOT_LOADED:
            gtk_label_set_text(GTK_LABEL(a->status), "DRIVER INSTALLED · NOT LOADED");
            break;
        case DRIVER_STATE_KERNEL_MISMATCH:
            gtk_label_set_text(GTK_LABEL(a->status), "KERNEL UPDATE · REBUILD NEEDED");
            break;
        case DRIVER_STATE_SECURE_BOOT_BLOCKED:
            gtk_label_set_text(GTK_LABEL(a->status), "SECURE BOOT SIGNING REQUIRED");
            break;
        case DRIVER_STATE_UNSUPPORTED_HARDWARE:
            gtk_label_set_text(GTK_LABEL(a->status), "NON-ACER HARDWARE");
            break;
        default:
            gtk_label_set_text(GTK_LABEL(a->status), "LINUWU-SENSE NOT INSTALLED");
            break;
        }
    } else {
        gtk_label_set_text(GTK_LABEL(a->status), "LINUWU-SENSE NOT DETECTED");
    }
}

static void apply_sample_to_ui(App *a, const SenseSample *new_sample) {
    a->sample = *new_sample;
    SenseSample *s = &a->sample;

    /* Model + CPU tooltip */
    gtk_label_set_text(GTK_LABEL(a->model), s->model);
    if (s->cpu_name[0]) {
        g_autofree char *tip = g_strdup_printf("%s · %s", s->model, s->cpu_name);
        gtk_widget_set_tooltip_text(a->model, tip);
    }

    update_status_banner(a);

    /* Power plan status */
    char b[256], bat[64];
    if (s->battery >= 0) {
        if (s->battery_status[0])
            g_snprintf(bat, sizeof(bat), "%d%% (%s)", s->battery, s->battery_status);
        else
            g_snprintf(bat, sizeof(bat), "%d%%", s->battery);
    } else {
        g_strlcpy(bat, "—", sizeof(bat));
    }
    g_snprintf(b, sizeof(b), "%s · Battery %s · Active profile: %s",
               s->ac == 1 ? "AC" : s->ac == 0 ? "Battery" : "Power unknown",
               bat, *s->profile ? s->profile : "—");
    gtk_label_set_text(GTK_LABEL(a->power), b);

    /* CPU & GPU device tooltips & monitoring */
    if (a->dev_label[0]) {
        char cpu_tip[256];
        if (s->freq_mhz[0] > 0)
            g_snprintf(cpu_tip, sizeof(cpu_tip), "%s · %d MHz", s->cpu_name, s->freq_mhz[0]);
        else
            g_strlcpy(cpu_tip, s->cpu_name[0] ? s->cpu_name : "CPU", sizeof(cpu_tip));
        gtk_widget_set_tooltip_text(a->dev_label[0], cpu_tip);
    }
    if (a->dev_label[1]) {
        char gpu_tip[256];
        if (s->has_dgpu) {
            const char *pm = s->dgpu_power_state == SENSE_GPU_POWER_SUSPENDED ? "Suspended (zero-wake)"
                             : s->dgpu_power_state == SENSE_GPU_POWER_ACTIVE  ? "Active"
                                                                              : "Unknown";
            if (s->freq_mhz[1] > 0)
                g_snprintf(gpu_tip, sizeof(gpu_tip), "%s (%s · %d MHz)", s->dgpu_name, pm, s->freq_mhz[1]);
            else
                g_snprintf(gpu_tip, sizeof(gpu_tip), "%s (%s)", s->dgpu_name, pm);
        } else if (s->has_igpu) {
            g_snprintf(gpu_tip, sizeof(gpu_tip), "%s", s->igpu_name);
        } else {
            g_strlcpy(gpu_tip, "GPU", sizeof(gpu_tip));
        }
        gtk_widget_set_tooltip_text(a->dev_label[1], gpu_tip);
    }

    for (int i = 0; i < 2; i++) {
        a->temps[i][a->head] = s->temp[i];
        a->loads[i][a->head] = s->load[i];
        gtk_widget_queue_draw(a->gauge[i]);
        gtk_widget_queue_draw(a->chart[i]);

        char t[24], l[24], f[48];
        if (s->temp[i] >= 0)
            g_snprintf(t, sizeof(t), "%d°C", s->temp[i]);
        else if (i == 1 && s->dgpu_power_state == SENSE_GPU_POWER_SUSPENDED)
            g_strlcpy(t, "Sleep", sizeof(t));
        else
            g_strlcpy(t, "— °C", sizeof(t));

        if (s->load[i] >= 0)
            g_snprintf(l, sizeof(l), "%d%%", s->load[i]);
        else
            g_strlcpy(l, "— %", sizeof(l));

        g_snprintf(b, sizeof(b), "%s  /  %s", t, l);
        gtk_label_set_text(GTK_LABEL(a->metric[i]), b);

        int lo = G_MAXINT, hi = -1;
        unsigned n = MIN(a->count + 1, HISTORY);
        for (unsigned j = 0; j < n; j++) {
            int v = a->temps[i][(a->head + HISTORY - j) % HISTORY];
            if (v >= 0) {
                lo = MIN(lo, v);
                hi = MAX(hi, v);
            }
        }
        if (hi >= 0) {
            if (i == 0 && s->freq_mhz[0] > 0)
                g_snprintf(b, sizeof(b), "Min %d°C  ·  Max %d°C  ·  %.2f GHz", lo, hi, s->freq_mhz[0] / 1000.0);
            else if (i == 1 && s->freq_mhz[1] > 0)
                g_snprintf(b, sizeof(b), "Min %d°C  ·  Max %d°C  ·  %d MHz", lo, hi, s->freq_mhz[1]);
            else
                g_snprintf(b, sizeof(b), "Min %d°C  ·  Max %d°C", lo, hi);
        } else if (i == 1 && s->dgpu_power_state == SENSE_GPU_POWER_SUSPENDED) {
            g_strlcpy(b, "dGPU suspended (power saving)", sizeof(b));
        } else {
            g_strlcpy(b, "Min —  ·  Max —", sizeof(b));
        }
        gtk_label_set_text(GTK_LABEL(a->range[i]), b);

        if (s->fan[i] == 0)
            g_strlcpy(f, "Configured: Auto (firmware)", sizeof(f));
        else if (s->fan[i] > 0)
            g_snprintf(f, sizeof(f), "Configured: %d%%", s->fan[i]);
        else
            g_strlcpy(f, "Fan control unavailable", sizeof(f));
        gtk_widget_set_tooltip_text(a->sliders[i], f);

        /* Sync slider value when hardware is in custom mode and user is not editing */
        if (!a->custom_editing && s->fan[i] >= 50 && s->fan[i] <= 100) {
            if (!a->sliders_initialized || (int)gtk_range_get_value(GTK_RANGE(a->sliders[i])) != s->fan[i])
                gtk_range_set_value(GTK_RANGE(a->sliders[i]), s->fan[i]);
        }
    }
    a->sliders_initialized = TRUE;
    a->head = (a->head + 1) % HISTORY;
    a->count = MIN(a->count + 1, HISTORY);

    /* Configured fan target summary (clearly distinct from measured RPM) */
    if (a->fan_hint) {
        if (s->fan[0] >= 0 && s->fan[1] >= 0) {
            char c0[16], c1[16], hint[64];
            if (s->fan[0] == 0) g_strlcpy(c0, "Auto", sizeof(c0)); else g_snprintf(c0, sizeof(c0), "%d%%", s->fan[0]);
            if (s->fan[1] == 0) g_strlcpy(c1, "Auto", sizeof(c1)); else g_snprintf(c1, sizeof(c1), "%d%%", s->fan[1]);
            g_snprintf(hint, sizeof(hint), "Set: %s / %s", c0, c1);
            gtk_label_set_text(GTK_LABEL(a->fan_hint), hint);
        } else {
            gtk_label_set_text(GTK_LABEL(a->fan_hint), "Firmware control");
        }
    }

    int active = a->custom_editing ? 2 : (int)s->fan_mode;
    gboolean can_fan = !a->op_in_flight &&
                       (s->fan_writable || (s->fan_available && sense_polkit_available()));
    for (int i = 0; i < 3; i++) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->mode[i]), active == i);
        gtk_widget_set_sensitive(a->mode[i], can_fan);
    }
    for (int i = 0; i < 2; i++)
        gtk_widget_set_sensitive(a->sliders[i], can_fan);
    gtk_widget_set_sensitive(a->apply_fans, can_fan);

    sync_profiles(a);

    const char *cap_path = g_getenv("OPENSENSE_CAPTURE_MAIN");
    const char *cap_set = g_getenv("OPENSENSE_CAPTURE_SETTINGS");
    if ((cap_path || cap_set) && !a->captured && a->count >= 4 && a->diag_ready) {
        a->captured = TRUE;
        if (cap_path && *cap_path)
            capture_paintable_to_png(a->window, a->capture_paintable, cap_path);
        if (cap_set && *cap_set) {
            settings_window_present(GTK_WINDOW(a->window), &a->sample, a->nvidia,
                                    on_settings_hardware_changed, a);
        } else if (g_getenv("OPENSENSE_CAPTURE_QUIT")) {
            gtk_window_close(GTK_WINDOW(a->window));
        }
    }
}

/* --- Non-blocking worker thread polling --- */

static void poll_thread_func(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable) {
    (void)source;
    (void)cancellable;
    App *a = task_data;
    SenseSample *out = g_new0(SenseSample, 1);
    g_mutex_lock(&a->backend_lock);
    sense_read(&a->backend, out);
    g_mutex_unlock(&a->backend_lock);
    g_task_return_pointer(task, out, g_free);
}

static void poll_done_cb(GObject *source, GAsyncResult *res, gpointer data) {
    (void)source;
    App *a = data;
    a->poll_in_flight = FALSE;
    SenseSample *out = g_task_propagate_pointer(G_TASK(res), NULL);
    if (!out)
        return;
    if (a->window && GTK_IS_WIDGET(a->window))
        apply_sample_to_ui(a, out);
    g_free(out);
}

static void trigger_poll_async(App *a) {
    if (!a->window || a->poll_in_flight || a->suspended)
        return;
    a->poll_in_flight = TRUE;
    GTask *task = g_task_new(NULL, NULL, poll_done_cb, a);
    g_task_set_task_data(task, a, NULL);
    g_task_run_in_thread(task, poll_thread_func);
    g_object_unref(task);
}

static gboolean poll_timer_cb(gpointer data) {
    App *a = data;
    if (!a->window || !gtk_widget_get_mapped(a->window) || a->window_inactive || a->suspended)
        return G_SOURCE_CONTINUE;
    trigger_poll_async(a);
    return G_SOURCE_CONTINUE;
}

/* --- Async startup diagnostics --- */

static void diag_thread_func(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable) {
    (void)source;
    (void)task_data;
    (void)cancellable;
    DriverDiagnostics *d = g_new0(DriverDiagnostics, 1);
    driver_diagnose(d);
    g_task_return_pointer(task, d, g_free);
}

static void diag_done_cb(GObject *source, GAsyncResult *res, gpointer data) {
    (void)source;
    App *a = data;
    DriverDiagnostics *d = g_task_propagate_pointer(G_TASK(res), NULL);
    if (!d)
        return;
    a->diag = *d;
    a->diag_ready = TRUE;
    g_free(d);
    if (!a->window || !GTK_IS_WIDGET(a->window))
        return;
    update_status_banner(a);
    if (!a->sample.driver) {
        g_autofree char *guidance = g_strdup_printf("%s Open Settings → Driver & System for assisted setup.",
                                                    a->diag.summary);
        msg(a, guidance);
    }
}

static void trigger_diag_async(App *a) {
    GTask *task = g_task_new(NULL, NULL, diag_done_cb, a);
    g_task_run_in_thread(task, diag_thread_func);
    g_object_unref(task);
}

/* --- Non-blocking hardware write operations --- */

typedef enum {
    HW_OP_FANS = 0,
    HW_OP_PROFILE
} HwOpKind;

typedef struct {
    App *app;
    HwOpKind kind;
    int cpu;
    int gpu;
    char profile[64];
} HwOpJob;

static void hw_op_thread(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable) {
    (void)source;
    (void)cancellable;
    HwOpJob *job = task_data;
    GError *err = NULL;
    gboolean ok = FALSE;
    if (job->kind == HW_OP_FANS)
        ok = sense_set_fans(job->cpu, job->gpu, &err);
    else if (job->kind == HW_OP_PROFILE)
        ok = sense_set_profile(job->profile, &err);

    if (ok)
        g_task_return_boolean(task, TRUE);
    else
        g_task_return_error(task, err);
}

static void hw_op_done(GObject *source, GAsyncResult *res, gpointer data) {
    (void)source;
    HwOpJob *job = data;
    App *a = job->app;
    GError *err = NULL;
    gboolean ok = g_task_propagate_boolean(G_TASK(res), &err);
    a->op_in_flight = FALSE;
    if (ok)
        a->custom_editing = FALSE;

    if (a->window && GTK_IS_WIDGET(a->window)) {
        msg(a, ok ? "Setting confirmed by driver." : (err ? err->message : "Operation failed."));
        trigger_poll_async(a);
    }
    g_clear_error(&err);
    g_free(job);
}

static void run_hw_op(App *a, HwOpJob *job, const char *progress_msg) {
    if (a->op_in_flight) {
        g_free(job);
        return;
    }
    a->op_in_flight = TRUE;
    msg(a, progress_msg);
    for (int i = 0; i < 3; i++)
        gtk_widget_set_sensitive(a->mode[i], FALSE);
    gtk_widget_set_sensitive(a->apply_fans, FALSE);
    gtk_widget_set_sensitive(a->apply_profile, FALSE);

    GTask *task = g_task_new(NULL, NULL, hw_op_done, job);
    g_task_set_task_data(task, job, NULL);
    g_task_run_in_thread(task, hw_op_thread);
    g_object_unref(task);
}

static void set_fans_async(App *a, int cpu, int gpu) {
    HwOpJob *job = g_new0(HwOpJob, 1);
    job->app = a;
    job->kind = HW_OP_FANS;
    job->cpu = cpu;
    job->gpu = gpu;
    run_hw_op(a, job, "Applying fan setting…");
}

static void auto_clicked(GtkButton *w, gpointer data) {
    (void)w;
    App *a = data;
    a->custom_editing = FALSE;
    set_fans_async(a, 0, 0);
}

static void max_clicked(GtkButton *w, gpointer data) {
    (void)w;
    App *a = data;
    a->custom_editing = FALSE;
    set_fans_async(a, 100, 100);
}

static void custom_clicked(GtkButton *w, gpointer data) {
    (void)w;
    App *a = data;
    a->custom_editing = TRUE;
    for (int i = 0; i < 3; i++)
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->mode[i]), i == 2);
    msg(a, "Adjust CPU/GPU sliders (50–100%), then press Apply custom. No change has been made yet.");
}

static void on_slider_changed(GtkRange *r, gpointer data) {
    (void)r;
    App *a = data;
    if (a->sliders_initialized)
        a->custom_editing = TRUE;
}

static void apply_fans(GtkButton *w, gpointer data) {
    (void)w;
    App *a = data;
    int cpu = (int)gtk_range_get_value(GTK_RANGE(a->sliders[0]));
    int gpu = (int)gtk_range_get_value(GTK_RANGE(a->sliders[1]));
    set_fans_async(a, cpu, gpu);
}

static void apply_profile(GtkButton *w, gpointer data) {
    (void)w;
    App *a = data;
    guint i = gtk_drop_down_get_selected(GTK_DROP_DOWN(a->profile));
    if (i == GTK_INVALID_LIST_POSITION)
        return;
    const char *prof = gtk_string_list_get_string(a->profiles, i);
    if (!prof || !*prof)
        return;
    HwOpJob *job = g_new0(HwOpJob, 1);
    job->app = a;
    job->kind = HW_OP_PROFILE;
    g_strlcpy(job->profile, prof, sizeof(job->profile));
    run_hw_op(a, job, "Applying thermal profile…");
}

static void on_settings_hardware_changed(gpointer data) {
    App *a = data;
    trigger_diag_async(a);
    trigger_poll_async(a);
}

static void settings_clicked(GtkButton *w, gpointer data) {
    (void)w;
    App *a = data;
    settings_window_present(GTK_WINDOW(a->window), &a->sample, a->nvidia,
                            on_settings_hardware_changed, a);
}

/* --- Window minimized/suspended power optimization & systemd-logind PrepareForSleep --- */

static void on_toplevel_state_notify(GObject *obj, GParamSpec *pspec, gpointer data) {
    (void)pspec;
    App *a = data;
    GdkToplevelState st = gdk_toplevel_get_state(GDK_TOPLEVEL(obj));
    gboolean inactive = (st & (GDK_TOPLEVEL_STATE_MINIMIZED | GDK_TOPLEVEL_STATE_SUSPENDED)) != 0;
    gboolean was_inactive = a->window_inactive;
    a->window_inactive = inactive;
    if (was_inactive && !inactive && !a->suspended)
        trigger_poll_async(a);
}

static void on_window_realize(GtkWidget *w, gpointer data) {
    App *a = data;
    GtkNative *native = gtk_widget_get_native(w);
    if (!native)
        return;
    GdkSurface *surface = gtk_native_get_surface(native);
    if (surface && GDK_IS_TOPLEVEL(surface))
        g_signal_connect(surface, "notify::state", G_CALLBACK(on_toplevel_state_notify), a);
}

static void on_prepare_for_sleep(GDBusConnection *conn, const gchar *sender,
                                 const gchar *path, const gchar *iface,
                                 const gchar *signal_name, GVariant *params,
                                 gpointer data) {
    (void)conn;
    (void)sender;
    (void)path;
    (void)iface;
    (void)signal_name;
    App *a = data;
    gboolean going_to_sleep = FALSE;
    g_variant_get(params, "(b)", &going_to_sleep);
    if (going_to_sleep) {
        a->suspended = TRUE;
    } else {
        a->suspended = FALSE;
        g_mutex_lock(&a->backend_lock);
        sense_on_resume(&a->backend);
        g_mutex_unlock(&a->backend_lock);
        if (a->window && GTK_IS_WIDGET(a->window)) {
            msg(a, "System resumed from suspend; refreshing hardware state…");
            trigger_diag_async(a);
            trigger_poll_async(a);
        }
    }
}

static void setup_sleep_monitor(App *a) {
    if (a->sys_bus)
        return;
    a->sys_bus = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);
    if (!a->sys_bus)
        return;
    a->sleep_sub_id = g_dbus_connection_signal_subscribe(
        a->sys_bus,
        "org.freedesktop.login1",
        "org.freedesktop.login1.Manager",
        "PrepareForSleep",
        "/org/freedesktop/login1",
        NULL,
        G_DBUS_SIGNAL_FLAGS_NONE,
        on_prepare_for_sleep,
        a,
        NULL);
}

/* --- Main UI construction (preserving exact OpenSense layout) --- */

static GtkWidget *fan_panel(App *a) {
    GtkWidget *p = panel("FAN CONTROL"), *body = box(GTK_ORIENTATION_HORIZONTAL, 18), *modes = box(GTK_ORIENTATION_VERTICAL, 9);
    gtk_widget_set_size_request(modes, 145, -1);
    const char *names[] = {"Auto", "Max", "Custom"};
    GCallback callbacks[] = {G_CALLBACK(auto_clicked), G_CALLBACK(max_clicked), G_CALLBACK(custom_clicked)};
    for (int i = 0; i < 3; i++) {
        a->mode[i] = gtk_toggle_button_new_with_label(names[i]);
        gtk_widget_add_css_class(a->mode[i], "mode");
        g_signal_connect(a->mode[i], "clicked", callbacks[i], a);
        add(modes, a->mode[i]);
    }
    a->fan_hint = label("Firmware control", "subtle");
    add(modes, a->fan_hint);
    add(body, modes);
    for (int i = 0; i < 2; i++) {
        GtkWidget *col = box(GTK_ORIENTATION_VERTICAL, 4), *title = label(i ? "GPU FAN" : "CPU FAN", "device");
        gtk_label_set_xalign(GTK_LABEL(title), .5);
        add(col, title);
        a->gauge[i] = drawing(a, i, TRUE);
        add(col, a->gauge[i]);
        a->sliders[i] = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 50, 100, 1);
        gtk_scale_set_draw_value(GTK_SCALE(a->sliders[i]), TRUE);
        gtk_range_set_value(GTK_RANGE(a->sliders[i]), 70);
        gtk_widget_set_tooltip_text(a->sliders[i], "Custom speed percent; apply explicitly");
        g_signal_connect(a->sliders[i], "value-changed", G_CALLBACK(on_slider_changed), a);
        add(col, a->sliders[i]);
        gtk_widget_set_hexpand(col, TRUE);
        add(body, col);
    }
    add(p, body);
    GtkWidget *foot = box(GTK_ORIENTATION_HORIZONTAL, 8), *hint = label("Custom range: 50–100% · Auto restores firmware control", "subtle");
    gtk_widget_set_hexpand(hint, TRUE);
    add(foot, hint);
    a->apply_fans = button("Apply custom", "action");
    g_signal_connect(a->apply_fans, "clicked", G_CALLBACK(apply_fans), a);
    add(foot, a->apply_fans);
    add(p, foot);
    return p;
}

static GtkWidget *power_panel(App *a) {
    GtkWidget *p = panel("POWER PLAN");
    gtk_widget_set_size_request(p, 220, -1);
    a->power = label("Reading power state…", "subtle");
    gtk_label_set_wrap(GTK_LABEL(a->power), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(a->power), 27);
    add(p, a->power);
    add(p, label("Thermal profile", "device"));
    a->profiles = gtk_string_list_new(NULL);
    a->profile = gtk_drop_down_new(G_LIST_MODEL(a->profiles), NULL);
    add(p, a->profile);
    a->apply_profile = button("Apply profile", "action");
    g_signal_connect(a->apply_profile, "clicked", G_CALLBACK(apply_profile), a);
    add(p, a->apply_profile);
    GtkWidget *hint = label("Available modes are determined by the firmware.", "subtle");
    gtk_label_set_wrap(GTK_LABEL(hint), TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(hint), 26);
    add(p, hint);
    return p;
}

static GtkWidget *monitor_panel(App *a) {
    GtkWidget *p = panel("MONITORING");
    gtk_widget_set_hexpand(p, TRUE);
    add(p, label("Temperature (°C)  /  Utilization (%) · Last 120 samples", "subtle"));
    for (int i = 0; i < 2; i++) {
        GtkWidget *head = box(GTK_ORIENTATION_HORIZONTAL, 8);
        a->dev_label[i] = label(i ? "GPU" : "CPU", "device");
        gtk_widget_set_hexpand(a->dev_label[i], TRUE);
        add(head, a->dev_label[i]);
        a->range[i] = label("Min —  ·  Max —", "subtle");
        add(head, a->range[i]);
        add(p, head);
        GtkWidget *row = box(GTK_ORIENTATION_HORIZONTAL, 12);
        a->chart[i] = drawing(a, i, FALSE);
        add(row, a->chart[i]);
        a->metric[i] = label("— °C / — %", "metric");
        gtk_widget_set_size_request(a->metric[i], 120, -1);
        add(row, a->metric[i]);
        add(p, row);
    }
    return p;
}

static gboolean close_window(GtkWindow *w, gpointer data) {
    (void)w;
    App *a = data;
    if (a->timer) {
        g_source_remove(a->timer);
        a->timer = 0;
    }
    g_clear_object(&a->capture_paintable);
    a->window = NULL;
    return FALSE;
}

static void activate(GtkApplication *application, gpointer data) {
    App *a = data;
    if (a->window) {
        gtk_window_present(GTK_WINDOW(a->window));
        return;
    }

    GtkSettings *gtk_settings = gtk_settings_get_default();
    if (gtk_settings) {
#if GTK_CHECK_VERSION(4, 20, 0)
        g_object_set(gtk_settings, "gtk-interface-color-scheme", GTK_INTERFACE_COLOR_SCHEME_DARK, NULL);
#else
        g_object_set(gtk_settings, "gtk-application-prefer-dark-theme", TRUE, NULL);
#endif
    }

    GtkCssProvider *cssp = gtk_css_provider_new();
#if GTK_CHECK_VERSION(4, 12, 0)
    gtk_css_provider_load_from_string(cssp, css);
#else
    gtk_css_provider_load_from_data(cssp, css, -1);
#endif
    gtk_style_context_add_provider_for_display(gdk_display_get_default(),
                                               GTK_STYLE_PROVIDER(cssp),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(cssp);

    a->window = gtk_application_window_new(application);
    gtk_window_set_title(GTK_WINDOW(a->window), "OpenSense");
    gtk_window_set_default_size(GTK_WINDOW(a->window), 1000, 640);
    gtk_widget_add_css_class(a->window, "sense");
    g_signal_connect(a->window, "close-request", G_CALLBACK(close_window), a);
    g_signal_connect(a->window, "realize", G_CALLBACK(on_window_realize), a);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_window_set_child(GTK_WINDOW(a->window), scroll);
    GtkWidget *root = box(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(root, 16);
    gtk_widget_set_margin_bottom(root, 16);
    gtk_widget_set_margin_start(root, 18);
    gtk_widget_set_margin_end(root, 18);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), root);

    GtkWidget *header = box(GTK_ORIENTATION_HORIZONTAL, 12), *brand = label("OPENSENSE", "brand");
    gtk_widget_set_hexpand(brand, TRUE);
    add(header, brand);
    GtkWidget *gear = button("Settings", NULL);
    g_signal_connect(gear, "clicked", G_CALLBACK(settings_clicked), a);
    add(header, gear);
    add(root, header);

    GtkWidget *meta = box(GTK_ORIENTATION_HORIZONTAL, 8);
    a->model = label("Detecting hardware…", "subtle");
    gtk_widget_set_hexpand(a->model, TRUE);
    add(meta, a->model);
    a->status = label("Checking driver…", "subtle");
    add(meta, a->status);
    add(root, meta);

    add(root, fan_panel(a));
    GtkWidget *lower = box(GTK_ORIENTATION_HORIZONTAL, 12);
    add(lower, power_panel(a));
    add(lower, monitor_panel(a));
    add(root, lower);

    a->message = label("No hardware changes are made at startup.", "message");
    gtk_label_set_wrap(GTK_LABEL(a->message), TRUE);
    add(root, a->message);
    add(root, label("Independent frontend for Linuwu-Sense · Linux", "subtle"));

    a->choices[0] = '\0';
    a->last_synced_profile[0] = '\0';
    a->head = 0;
    a->count = 0;
    a->sliders_initialized = FALSE;

    setup_sleep_monitor(a);
    if (g_getenv("OPENSENSE_CAPTURE_MAIN"))
        a->capture_paintable = gtk_widget_paintable_new(a->window);
    gtk_window_present(GTK_WINDOW(a->window));
    trigger_diag_async(a);
    trigger_poll_async(a);
    a->timer = g_timeout_add_seconds(1, poll_timer_cb, a);
}

int main(int argc, char **argv) {
    if (geteuid() == 0) {
        g_printerr("Run OpenSense as a regular user, not root.\n");
        return 1;
    }

    App a = {0};
    /* NVIDIA monitoring is automatic and wake-safe by default; --no-nvidia disables it */
    a.nvidia = TRUE;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--no-nvidia")) {
            a.nvidia = FALSE;
            for (int j = i; j < argc; j++)
                argv[j] = argv[j + 1];
            argc--;
            i--;
        } else if (!strcmp(argv[i], "--nvidia")) {
            a.nvidia = TRUE;
            for (int j = i; j < argc; j++)
                argv[j] = argv[j + 1];
            argc--;
            i--;
        }
    }

    g_mutex_init(&a.backend_lock);
    sense_init(&a.backend, a.nvidia);

    g_autofree char *helper = driver_find_helper_path();
    sense_set_polkit_helper(helper, helper != NULL);

    GtkApplication *app = gtk_application_new("io.github.enthonyaraujo.opensense",
                                              G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), &a);
    int result_code = g_application_run(G_APPLICATION(app), argc, argv);

    if (a.timer)
        g_source_remove(a.timer);
    if (a.sys_bus) {
        if (a.sleep_sub_id)
            g_dbus_connection_signal_unsubscribe(a.sys_bus, a.sleep_sub_id);
        g_object_unref(a.sys_bus);
    }
    g_mutex_lock(&a.backend_lock);
    sense_close(&a.backend);
    g_mutex_unlock(&a.backend_lock);
    g_mutex_clear(&a.backend_lock);
    g_object_unref(app);
    return result_code;
}
