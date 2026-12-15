#define _POSIX_C_SOURCE 200809L

#include "settings.h"
#include "driver.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    GtkWidget *win;
    GtkWidget *stack;
    GtkWidget *tab_btn[3];

    /* Hardware tab */
    GtkWidget *hw_status;
    GtkWidget *cal_btn;
    GtkWidget *cal_status;
    GtkWidget *turbo_label;
    GtkWidget *ind_cpu_check;
    GtkWidget *ind_gpu_check;
    GtkWidget *ind_cpu_spin;
    GtkWidget *ind_gpu_spin;
    GtkWidget *ind_apply_btn;
    GtkWidget *ind_status;

    /* RGB tab */
    GtkWidget *rgb_notice;
    GtkWidget *rgb_mode;
    GtkWidget *rgb_speed;
    GtkWidget *rgb_bright;
    GtkWidget *rgb_dir;
    GtkWidget *rgb_r;
    GtkWidget *rgb_g;
    GtkWidget *rgb_b;
    GtkWidget *rgb_apply_fx;
    GtkWidget *rgb_zone_entry[4];
    GtkWidget *rgb_zone_bright;
    GtkWidget *rgb_apply_zones;
    GtkWidget *rgb_status;

    /* Driver & System tab */
    GtkWidget *drv_state_lbl;
    GtkWidget *drv_details_lbl;
    GtkWidget *drv_hw_lbl;
    GtkWidget *drv_guidance_lbl;
    GtkWidget *drv_log_lbl;
    GtkWidget *drv_op_status;
    GtkWidget *btn_install;
    GtkWidget *btn_repair;
    GtkWidget *btn_load;
    GtkWidget *btn_uninstall;
    GtkWidget *btn_refresh_drv;
    GtkWidget *btn_hotkey;
    GtkWidget *hotkey_status;

    DriverDiagnostics diag;
    SenseSample sample;
    gboolean nvidia_enabled;
    gboolean busy;
    gboolean destroyed;
    gboolean captured;
    gint refcount;
    GdkPaintable *capture_paintable;
    SettingsRefreshCallback on_changed;
    gpointer callback_data;
} SettingsDialog;

static void capture_settings_png(GtkWidget *w, GdkPaintable *paintable, const char *path) {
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

static SettingsDialog *sd_ref(SettingsDialog *sd) {
    if (sd)
        g_atomic_int_inc(&sd->refcount);
    return sd;
}

static void sd_unref(SettingsDialog *sd) {
    if (sd && g_atomic_int_dec_and_test(&sd->refcount))
        g_free(sd);
}

static GtkWidget *s_label(const char *v, const char *klass) {
    GtkWidget *w = gtk_label_new(v);
    if (klass)
        gtk_widget_add_css_class(w, klass);
    gtk_label_set_xalign(GTK_LABEL(w), 0);
    return w;
}

static GtkWidget *s_box(GtkOrientation o, int spacing) {
    return gtk_box_new(o, spacing);
}

static void s_add(GtkWidget *b, GtkWidget *w) {
    gtk_box_append(GTK_BOX(b), w);
}

static GtkWidget *s_button(const char *title, const char *klass) {
    GtkWidget *w = gtk_button_new_with_label(title);
    if (klass)
        gtk_widget_add_css_class(w, klass);
    return w;
}

static void notify_parent_changed(SettingsDialog *sd) {
    if (sd->on_changed)
        sd->on_changed(sd->callback_data);
}

/* --- Tab switching --- */

static void on_tab_clicked(GtkButton *btn, gpointer data) {
    SettingsDialog *sd = data;
    const char *names[] = {"hardware", "rgb", "driver"};
    for (int i = 0; i < 3; i++) {
        gboolean active = (GTK_WIDGET(btn) == sd->tab_btn[i]);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(sd->tab_btn[i]), active);
        if (active)
            gtk_stack_set_visible_child_name(GTK_STACK(sd->stack), names[i]);
    }
}

/* --- Async standard hardware option write --- */

typedef struct {
    SettingsDialog *sd;
    const char *name;
    GtkWidget *choice;
    GtkWidget *status;
    GtkWidget *apply;
    gboolean usb;
    int value;
} OptionWriteJob;

static void option_write_thread(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable) {
    (void)source;
    (void)cancellable;
    OptionWriteJob *job = task_data;
    GError *err = NULL;
    if (sense_set_option(job->name, job->value, &err))
        g_task_return_boolean(task, TRUE);
    else
        g_task_return_error(task, err);
}

static void option_write_done(GObject *source, GAsyncResult *res, gpointer data) {
    (void)source;
    OptionWriteJob *job = data;
    SettingsDialog *sd = job->sd;
    GError *err = NULL;
    gboolean ok = g_task_propagate_boolean(G_TASK(res), &err);
    if (sd && !sd->destroyed) {
        gtk_label_set_text(GTK_LABEL(job->status), ok ? "Confirmed by driver." : (err ? err->message : "Operation failed."));
        gtk_widget_set_sensitive(job->apply, TRUE);
        if (ok)
            notify_parent_changed(sd);
    }
    g_clear_error(&err);
    sd_unref(sd);
    g_free(job);
}

typedef struct {
    SettingsDialog *sd;
    const char *name;
    GtkWidget *choice;
    GtkWidget *status;
    GtkWidget *apply;
    gboolean usb;
} OptionRow;

static void on_option_apply(GtkButton *w, gpointer data) {
    (void)w;
    OptionRow *row = data;
    guint idx = gtk_drop_down_get_selected(GTK_DROP_DOWN(row->choice));
    if (idx == GTK_INVALID_LIST_POSITION)
        return;

    gtk_widget_set_sensitive(row->apply, FALSE);
    gtk_label_set_text(GTK_LABEL(row->status), "Applying…");

    OptionWriteJob *job = g_new0(OptionWriteJob, 1);
    job->sd = sd_ref(row->sd);
    job->name = row->name;
    job->choice = row->choice;
    job->status = row->status;
    job->apply = row->apply;
    job->usb = row->usb;
    job->value = row->usb ? (int)idx * 10 : (int)idx;

    GTask *task = g_task_new(NULL, NULL, option_write_done, job);
    g_task_set_task_data(task, job, NULL);
    g_task_run_in_thread(task, option_write_thread);
    g_object_unref(task);
}

/* --- Battery Calibration with explicit confirmation --- */

typedef struct {
    SettingsDialog *sd;
    gboolean start;
} CalJob;

static void cal_thread(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable) {
    (void)source;
    (void)cancellable;
    CalJob *job = task_data;
    GError *err = NULL;
    if (sense_set_battery_calibration(job->start, TRUE, &err))
        g_task_return_boolean(task, TRUE);
    else
        g_task_return_error(task, err);
}

static void cal_done(GObject *source, GAsyncResult *res, gpointer data) {
    (void)source;
    CalJob *job = data;
    SettingsDialog *sd = job->sd;
    GError *err = NULL;
    gboolean ok = g_task_propagate_boolean(G_TASK(res), &err);
    if (!sd->destroyed) {
        gtk_label_set_text(GTK_LABEL(sd->cal_status),
                           ok ? (job->start ? "Calibration started. Keep AC connected." : "Calibration stopped.")
                              : (err ? err->message : "Calibration request failed."));
        gtk_widget_set_sensitive(sd->cal_btn, TRUE);
        int cur = sense_get_option("battery_calibration");
        gtk_button_set_label(GTK_BUTTON(sd->cal_btn), cur == 1 ? "Stop Calibration" : "Start Calibration");
        if (ok)
            notify_parent_changed(sd);
    }
    g_clear_error(&err);
    sd_unref(sd);
    g_free(job);
}

static void launch_calibration(SettingsDialog *sd, gboolean start) {
    gtk_widget_set_sensitive(sd->cal_btn, FALSE);
    gtk_label_set_text(GTK_LABEL(sd->cal_status), start ? "Starting calibration…" : "Stopping calibration…");
    CalJob *job = g_new0(CalJob, 1);
    job->sd = sd_ref(sd);
    job->start = start;
    GTask *task = g_task_new(NULL, NULL, cal_done, job);
    g_task_set_task_data(task, job, NULL);
    g_task_run_in_thread(task, cal_thread);
    g_object_unref(task);
}

typedef struct {
    SettingsDialog *sd;
    GtkWidget *dialog;
} ConfirmCalData;

static void on_cal_confirm_proceed(GtkButton *btn, gpointer data) {
    (void)btn;
    ConfirmCalData *cd = data;
    SettingsDialog *sd = cd->sd;
    gtk_window_destroy(GTK_WINDOW(cd->dialog));
    launch_calibration(sd, TRUE);
}

static void on_cal_confirm_cancel(GtkButton *btn, gpointer data) {
    (void)btn;
    GtkWidget *dlg = data;
    gtk_window_destroy(GTK_WINDOW(dlg));
}

static void on_calibration_clicked(GtkButton *btn, gpointer data) {
    (void)btn;
    SettingsDialog *sd = data;
    int cur = sense_get_option("battery_calibration");
    if (cur == 1) {
        launch_calibration(sd, FALSE);
        return;
    }

    GtkWidget *dlg = gtk_window_new();
    gtk_widget_add_css_class(dlg, "sense");
    gtk_window_set_title(GTK_WINDOW(dlg), "Confirm Battery Calibration");
    gtk_window_set_transient_for(GTK_WINDOW(dlg), GTK_WINDOW(sd->win));
    gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 440, 200);

    GtkWidget *root = s_box(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(root, 16);
    gtk_widget_set_margin_bottom(root, 16);
    gtk_widget_set_margin_start(root, 16);
    gtk_widget_set_margin_end(root, 16);
    gtk_window_set_child(GTK_WINDOW(dlg), root);

    s_add(root, s_label("BATTERY CALIBRATION WARNING", "section"));
    GtkWidget *txt = s_label(
        "Battery calibration charges the battery to 100%, discharges it to 0%, and recharges to 100%.\n"
        "Keep AC power connected throughout the entire process. Do you want to start calibration now?",
        "subtle");
    gtk_label_set_wrap(GTK_LABEL(txt), TRUE);
    s_add(root, txt);

    GtkWidget *btns = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *cancel = s_button("Cancel", "mode");
    GtkWidget *confirm = s_button("Start Calibration", "action");
    gtk_widget_set_hexpand(cancel, TRUE);
    gtk_widget_set_hexpand(confirm, TRUE);
    s_add(btns, cancel);
    s_add(btns, confirm);
    s_add(root, btns);

    ConfirmCalData *cd = g_new0(ConfirmCalData, 1);
    cd->sd = sd;
    cd->dialog = dlg;
    g_object_set_data_full(G_OBJECT(dlg), "cal-confirm", cd, g_free);
    g_signal_connect(cancel, "clicked", G_CALLBACK(on_cal_confirm_cancel), dlg);
    g_signal_connect(confirm, "clicked", G_CALLBACK(on_cal_confirm_proceed), cd);
    gtk_window_present(GTK_WINDOW(dlg));
}

/* --- Independent Fan Control (Auto or 50-100% per fan) --- */

typedef struct {
    SettingsDialog *sd;
    int cpu;
    int gpu;
} IndFanJob;

static void ind_fan_thread(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable) {
    (void)source;
    (void)cancellable;
    IndFanJob *job = task_data;
    GError *err = NULL;
    if (sense_set_fans(job->cpu, job->gpu, &err))
        g_task_return_boolean(task, TRUE);
    else
        g_task_return_error(task, err);
}

static void ind_fan_done(GObject *source, GAsyncResult *res, gpointer data) {
    (void)source;
    IndFanJob *job = data;
    SettingsDialog *sd = job->sd;
    GError *err = NULL;
    gboolean ok = g_task_propagate_boolean(G_TASK(res), &err);
    if (!sd->destroyed) {
        gtk_label_set_text(GTK_LABEL(sd->ind_status), ok ? "Independent fan targets confirmed." : (err ? err->message : "Failed."));
        gtk_widget_set_sensitive(sd->ind_apply_btn, TRUE);
        if (ok)
            notify_parent_changed(sd);
    }
    g_clear_error(&err);
    sd_unref(sd);
    g_free(job);
}

static void on_ind_fan_toggled(GtkCheckButton *chk, gpointer data) {
    GtkWidget *spin = data;
    gtk_widget_set_sensitive(spin, !gtk_check_button_get_active(chk));
}

static void on_ind_fan_apply(GtkButton *btn, gpointer data) {
    (void)btn;
    SettingsDialog *sd = data;
    int cpu = gtk_check_button_get_active(GTK_CHECK_BUTTON(sd->ind_cpu_check))
                  ? 0
                  : gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(sd->ind_cpu_spin));
    int gpu = gtk_check_button_get_active(GTK_CHECK_BUTTON(sd->ind_gpu_check))
                  ? 0
                  : gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(sd->ind_gpu_spin));

    gtk_widget_set_sensitive(sd->ind_apply_btn, FALSE);
    gtk_label_set_text(GTK_LABEL(sd->ind_status), "Applying fan targets…");

    IndFanJob *job = g_new0(IndFanJob, 1);
    job->sd = sd_ref(sd);
    job->cpu = cpu;
    job->gpu = gpu;
    GTask *task = g_task_new(NULL, NULL, ind_fan_done, job);
    g_task_set_task_data(task, job, NULL);
    g_task_run_in_thread(task, ind_fan_thread);
    g_object_unref(task);
}

/* --- Keyboard RGB async apply --- */

typedef struct {
    SettingsDialog *sd;
    gboolean per_zone;
    SenseFourZoneRgb fx;
    SensePerZoneRgb zones;
} RgbJob;

static void rgb_thread(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable) {
    (void)source;
    (void)cancellable;
    RgbJob *job = task_data;
    GError *err = NULL;
    gboolean ok = job->per_zone
                      ? sense_set_per_zone_rgb(&job->zones, &err)
                      : sense_set_four_zone_rgb(&job->fx, &err);
    if (ok)
        g_task_return_boolean(task, TRUE);
    else
        g_task_return_error(task, err);
}

static void rgb_done(GObject *source, GAsyncResult *res, gpointer data) {
    (void)source;
    RgbJob *job = data;
    SettingsDialog *sd = job->sd;
    GError *err = NULL;
    gboolean ok = g_task_propagate_boolean(G_TASK(res), &err);
    if (!sd->destroyed) {
        gtk_label_set_text(GTK_LABEL(sd->rgb_status), ok ? "Keyboard RGB updated." : (err ? err->message : "RGB update failed."));
        gtk_widget_set_sensitive(sd->rgb_apply_fx, TRUE);
        gtk_widget_set_sensitive(sd->rgb_apply_zones, TRUE);
    }
    g_clear_error(&err);
    sd_unref(sd);
    g_free(job);
}

static void on_rgb_fx_apply(GtkButton *btn, gpointer data) {
    (void)btn;
    SettingsDialog *sd = data;
    RgbJob *job = g_new0(RgbJob, 1);
    job->sd = sd_ref(sd);
    job->per_zone = FALSE;
    job->fx.mode = (int)gtk_drop_down_get_selected(GTK_DROP_DOWN(sd->rgb_mode));
    job->fx.speed = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(sd->rgb_speed));
    job->fx.brightness = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(sd->rgb_bright));
    job->fx.direction = (int)gtk_drop_down_get_selected(GTK_DROP_DOWN(sd->rgb_dir)) + 1;
    job->fx.red = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(sd->rgb_r));
    job->fx.green = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(sd->rgb_g));
    job->fx.blue = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(sd->rgb_b));

    gtk_widget_set_sensitive(sd->rgb_apply_fx, FALSE);
    gtk_label_set_text(GTK_LABEL(sd->rgb_status), "Applying lighting effect…");
    GTask *task = g_task_new(NULL, NULL, rgb_done, job);
    g_task_set_task_data(task, job, NULL);
    g_task_run_in_thread(task, rgb_thread);
    g_object_unref(task);
}

static void on_rgb_zones_apply(GtkButton *btn, gpointer data) {
    (void)btn;
    SettingsDialog *sd = data;
    RgbJob *job = g_new0(RgbJob, 1);
    job->sd = sd_ref(sd);
    job->per_zone = TRUE;
    for (int i = 0; i < 4; i++) {
        const char *txt = gtk_editable_get_text(GTK_EDITABLE(sd->rgb_zone_entry[i]));
        if (txt && txt[0] == '#')
            txt++;
        g_strlcpy(job->zones.zone[i], txt ? txt : "", sizeof(job->zones.zone[i]));
    }
    job->zones.brightness = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(sd->rgb_zone_bright));

    gtk_widget_set_sensitive(sd->rgb_apply_zones, FALSE);
    gtk_label_set_text(GTK_LABEL(sd->rgb_status), "Applying per-zone colors…");
    GTask *task = g_task_new(NULL, NULL, rgb_done, job);
    g_task_set_task_data(task, job, NULL);
    g_task_run_in_thread(task, rgb_thread);
    g_object_unref(task);
}

/* --- Driver diagnostics & assisted Polkit actions --- */

static void update_driver_ui(SettingsDialog *sd) {
    const DriverDiagnostics *d = &sd->diag;
    const SenseSample *s = &sd->sample;

    g_autofree char *state_txt = g_strdup_printf("Status: %s — %s",
                                                 driver_state_label(d->state), d->summary);
    gtk_label_set_text(GTK_LABEL(sd->drv_state_lbl), state_txt);

    const char *sb_str = d->secure_boot == 1 ? "Enabled" : (d->secure_boot == 0 ? "Disabled" : "Unknown");
    const char *perm_str = d->sysfs_writable ? "Writable"
                           : (d->user_in_group_config && !d->user_in_group_session)
                               ? "In linuwu_sense group (re-login needed)"
                               : "Read-only";

    g_autofree char *details = g_strdup_printf(
        "Model: %s (%s) · BIOS %s\n"
        "Kernel: %s · Headers: %s · DKMS: %s\n"
        "Module installed: %s · Loaded: %s · acer_wmi conflict: %s\n"
        "Secure Boot: %s · MOK keys: %s\n"
        "Sysfs: %s · Acer hwmon: %s · Platform profile: %s\n"
        "Permissions: %s · Polkit helper: %s\n"
        "DKMS status: %s",
        d->product_name, d->vendor, d->bios_version,
        d->kernel_release,
        d->has_kernel_headers ? "Present" : "Missing",
        d->has_dkms ? (d->dkms_installed_for_running_kernel ? "Installed for kernel"
                       : (d->dkms_registered ? "Registered (mismatch)" : "Available"))
                    : "Not installed",
        d->module_installed ? "Yes" : "No",
        d->module_loaded ? "Yes" : "No",
        d->acer_wmi_loaded ? "Active" : "Inactive",
        sb_str,
        d->mok_keys_present ? "Present" : "Not found",
        d->sense_sysfs_present ? d->sense_family : "Not present",
        d->hwmon_acer_present ? "Available" : "Unavailable",
        d->platform_profile_present ? "Available" : "Unavailable",
        perm_str,
        d->helper_available ? "Available" : "Missing",
        d->dkms_summary[0] ? d->dkms_summary : "None");
    gtk_label_set_text(GTK_LABEL(sd->drv_details_lbl), details);

    const char *dgpu_pm = s->dgpu_power_state == SENSE_GPU_POWER_SUSPENDED ? "Suspended (zero-wake)"
                          : s->dgpu_power_state == SENSE_GPU_POWER_ACTIVE  ? "Active"
                                                                           : "Unavailable";
    char cpu_f[32], igpu_f[32], dgpu_f[32], bat_h[64];
    if (s->freq_mhz[0] > 0)
        g_snprintf(cpu_f, sizeof(cpu_f), "%d MHz", s->freq_mhz[0]);
    else
        g_strlcpy(cpu_f, "—", sizeof(cpu_f));
    if (s->igpu_freq_mhz >= 0)
        g_snprintf(igpu_f, sizeof(igpu_f), "%d MHz", s->igpu_freq_mhz);
    else
        g_strlcpy(igpu_f, "—", sizeof(igpu_f));
    if (s->freq_mhz[1] > 0)
        g_snprintf(dgpu_f, sizeof(dgpu_f), "%d MHz", s->freq_mhz[1]);
    else
        g_strlcpy(dgpu_f, "—", sizeof(dgpu_f));
    char health_buf[16];
    if (s->battery_health >= 0)
        g_snprintf(health_buf, sizeof(health_buf), "%d%%", s->battery_health);
    else
        g_strlcpy(health_buf, "—", sizeof(health_buf));
    if (s->battery >= 0) {
        g_snprintf(bat_h, sizeof(bat_h), "%d%% (%s) · Health %s · Cycles %d · %.2fV",
                   s->battery,
                   s->battery_status[0] ? s->battery_status : "Unknown",
                   health_buf,
                   s->battery_cycles >= 0 ? s->battery_cycles : 0,
                   s->battery_voltage_mv > 0 ? s->battery_voltage_mv / 1000.0 : 0.0);
    } else {
        g_strlcpy(bat_h, "Unavailable", sizeof(bat_h));
    }

    g_autofree char *hw_txt = g_strdup_printf(
        "CPU: %s (%s)\n"
        "iGPU: %s (%s)\n"
        "dGPU: %s · State: %s · Clock: %s · NVML: %s\n"
        "Battery: %s",
        s->cpu_name[0] ? s->cpu_name : "Unknown", cpu_f,
        s->has_igpu ? s->igpu_name : "Not detected", igpu_f,
        s->has_dgpu ? s->dgpu_name : "Not detected", dgpu_pm, dgpu_f,
        sd->nvidia_enabled ? "Auto (wake-safe)" : "Disabled (--no-nvidia)",
        bat_h);
    gtk_label_set_text(GTK_LABEL(sd->drv_hw_lbl), hw_txt);

    gtk_label_set_text(GTK_LABEL(sd->drv_guidance_lbl), d->guidance);
    gtk_label_set_text(GTK_LABEL(sd->drv_log_lbl),
                       d->kernel_log_excerpt[0] ? d->kernel_log_excerpt : "No recent linuwu_sense/acer_wmi kernel errors.");

    gboolean can_act = d->helper_available && !sd->busy && d->is_acer_hardware;
    gboolean has_src = d->source_dir[0] != '\0';
    gtk_widget_set_sensitive(sd->btn_install, can_act && has_src && !d->module_loaded);
    gtk_widget_set_sensitive(sd->btn_repair, can_act && has_src);
    gtk_widget_set_sensitive(sd->btn_load, can_act && d->module_installed && !d->module_loaded);
    gtk_widget_set_sensitive(sd->btn_uninstall, can_act && (d->module_loaded || d->module_installed || d->dkms_registered));
    gtk_widget_set_sensitive(sd->btn_refresh_drv, !sd->busy);
}

static void diag_thread(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable) {
    (void)source;
    (void)task_data;
    (void)cancellable;
    DriverDiagnostics *d = g_new0(DriverDiagnostics, 1);
    driver_diagnose(d);
    g_task_return_pointer(task, d, g_free);
}

static gboolean delayed_capture_settings(gpointer data) {
    SettingsDialog *sd = data;
    if (!sd->destroyed && !sd->captured) {
        const char *path = g_getenv("OPENSENSE_CAPTURE_SETTINGS");
        if (path && *path) {
            sd->captured = TRUE;
            capture_settings_png(sd->win, sd->capture_paintable, path);
            if (g_getenv("OPENSENSE_CAPTURE_QUIT"))
                gtk_window_close(GTK_WINDOW(sd->win));
        }
    }
    sd_unref(sd);
    return G_SOURCE_REMOVE;
}

static void diag_done(GObject *source, GAsyncResult *res, gpointer data) {
    (void)source;
    SettingsDialog *sd = data;
    DriverDiagnostics *d = g_task_propagate_pointer(G_TASK(res), NULL);
    if (d) {
        if (!sd->destroyed) {
            sd->diag = *d;
            update_driver_ui(sd);
            if (g_getenv("OPENSENSE_CAPTURE_SETTINGS") && !sd->captured)
                g_timeout_add(350, delayed_capture_settings, sd_ref(sd));
        }
        g_free(d);
    }
    sd_unref(sd);
}

static void refresh_diagnostics_async(SettingsDialog *sd) {
    GTask *task = g_task_new(NULL, NULL, diag_done, sd_ref(sd));
    g_task_run_in_thread(task, diag_thread);
    g_object_unref(task);
}

typedef struct {
    SettingsDialog *sd;
    DriverAction action;
    DriverDiagnostics diag_copy;
    char *output;
} DriverJob;

static void driver_job_free(gpointer p) {
    DriverJob *j = p;
    g_free(j->output);
    g_free(j);
}

static void driver_action_thread(GTask *task, gpointer source, gpointer task_data, GCancellable *cancellable) {
    (void)source;
    (void)cancellable;
    DriverJob *job = task_data;
    GError *err = NULL;
    if (driver_run_action(job->action, &job->diag_copy, &job->output, &err))
        g_task_return_boolean(task, TRUE);
    else
        g_task_return_error(task, err);
}

static void driver_action_done(GObject *source, GAsyncResult *res, gpointer data) {
    (void)source;
    DriverJob *job = data;
    SettingsDialog *sd = job->sd;
    GError *err = NULL;
    gboolean ok = g_task_propagate_boolean(G_TASK(res), &err);

    if (!sd->destroyed) {
        sd->busy = FALSE;
        if (ok) {
            gtk_label_set_text(GTK_LABEL(sd->drv_op_status),
                               job->output && *job->output ? job->output : "Driver operation completed.");
        } else {
            gtk_label_set_text(GTK_LABEL(sd->drv_op_status),
                               err ? err->message : "Driver operation failed or cancelled.");
        }
        refresh_diagnostics_async(sd);
        notify_parent_changed(sd);
    }
    g_clear_error(&err);
    sd_unref(sd);
    driver_job_free(job);
}

typedef struct {
    SettingsDialog *sd;
    DriverAction action;
    GtkWidget *dialog;
} ConfirmDriverData;

static void on_driver_confirm_proceed(GtkButton *btn, gpointer data) {
    (void)btn;
    ConfirmDriverData *cd = data;
    SettingsDialog *sd = cd->sd;
    DriverAction act = cd->action;
    gtk_window_destroy(GTK_WINDOW(cd->dialog));

    sd->busy = TRUE;
    update_driver_ui(sd);
    gtk_label_set_text(GTK_LABEL(sd->drv_op_status), "Running privileged operation (check Polkit prompt)…");

    DriverJob *job = g_new0(DriverJob, 1);
    job->sd = sd_ref(sd);
    job->action = act;
    job->diag_copy = sd->diag;

    GTask *task = g_task_new(NULL, NULL, driver_action_done, job);
    g_task_set_task_data(task, job, NULL);
    g_task_run_in_thread(task, driver_action_thread);
    g_object_unref(task);
}

static void on_driver_confirm_cancel(GtkButton *btn, gpointer data) {
    (void)btn;
    gtk_window_destroy(GTK_WINDOW(data));
}

static void prompt_driver_action(SettingsDialog *sd, DriverAction action, const char *title) {
    GtkWidget *dlg = gtk_window_new();
    gtk_widget_add_css_class(dlg, "sense");
    gtk_window_set_title(GTK_WINDOW(dlg), title);
    gtk_window_set_transient_for(GTK_WINDOW(dlg), GTK_WINDOW(sd->win));
    gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(dlg), 500, 260);

    GtkWidget *root = s_box(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(root, 16);
    gtk_widget_set_margin_bottom(root, 16);
    gtk_widget_set_margin_start(root, 16);
    gtk_widget_set_margin_end(root, 16);
    gtk_window_set_child(GTK_WINDOW(dlg), root);

    s_add(root, s_label("AUTHORIZE SYSTEM OPERATION", "section"));
    g_autofree char *desc = driver_describe_action(action, &sd->diag);
    GtkWidget *lbl = s_label(desc, "subtle");
    gtk_label_set_wrap(GTK_LABEL(lbl), TRUE);
    s_add(root, lbl);

    GtkWidget *btns = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *cancel = s_button("Cancel", "mode");
    GtkWidget *proceed = s_button("Authorize & Continue", "action");
    gtk_widget_set_hexpand(cancel, TRUE);
    gtk_widget_set_hexpand(proceed, TRUE);
    s_add(btns, cancel);
    s_add(btns, proceed);
    s_add(root, btns);

    ConfirmDriverData *cd = g_new0(ConfirmDriverData, 1);
    cd->sd = sd;
    cd->action = action;
    cd->dialog = dlg;
    g_object_set_data_full(G_OBJECT(dlg), "drv-confirm", cd, g_free);
    g_signal_connect(cancel, "clicked", G_CALLBACK(on_driver_confirm_cancel), dlg);
    g_signal_connect(proceed, "clicked", G_CALLBACK(on_driver_confirm_proceed), cd);
    gtk_window_present(GTK_WINDOW(dlg));
}

static void on_btn_install(GtkButton *b, gpointer data) {
    (void)b;
    prompt_driver_action(data, DRIVER_ACTION_INSTALL, "Install Linuwu-Sense Driver");
}

static void on_btn_repair(GtkButton *b, gpointer data) {
    (void)b;
    prompt_driver_action(data, DRIVER_ACTION_REPAIR, "Repair / Rebuild Linuwu-Sense");
}

static void on_btn_load(GtkButton *b, gpointer data) {
    (void)b;
    prompt_driver_action(data, DRIVER_ACTION_LOAD, "Load Linuwu-Sense Module");
}

static void on_btn_uninstall(GtkButton *b, gpointer data) {
    (void)b;
    prompt_driver_action(data, DRIVER_ACTION_UNINSTALL, "Uninstall Linuwu-Sense Driver");
}

static void on_btn_refresh_drv(GtkButton *b, gpointer data) {
    (void)b;
    SettingsDialog *sd = data;
    gtk_label_set_text(GTK_LABEL(sd->drv_op_status), "Refreshing diagnostics…");
    refresh_diagnostics_async(sd);
}

static void on_hotkey_clicked(GtkButton *b, gpointer data) {
    (void)b;
    SettingsDialog *sd = data;
    gboolean currently_bound = driver_gnome_hotkey_is_bound();
    GError *err = NULL;
    gboolean ok = driver_gnome_hotkey_set_bound(!currently_bound, &err);
    if (ok) {
        gboolean now_bound = !currently_bound;
        gtk_button_set_label(GTK_BUTTON(sd->btn_hotkey),
                             now_bound ? "Unbind NitroSense Key" : "Bind NitroSense Key (XF86Launch1)");
        gtk_label_set_text(GTK_LABEL(sd->hotkey_status),
                           now_bound ? "Bound XF86Launch1 (NitroSense key) to OpenSense in GNOME."
                                     : "Removed GNOME NitroSense keybinding.");
    } else {
        gtk_label_set_text(GTK_LABEL(sd->hotkey_status), err ? err->message : "Failed to update shortcut.");
    }
    g_clear_error(&err);
}

/* --- Build tabs --- */

static GtkWidget *build_hardware_tab(SettingsDialog *sd) {
    GtkWidget *root = s_box(GTK_ORIENTATION_VERTICAL, 10);
    s_add(root, s_label("HARDWARE SETTINGS", "section"));

    const char *names[] = {
        "battery_limiter",
        "backlight_timeout",
        "usb_charging",
        "boot_animation_sound",
        "lcd_override"
    };
    const char *titles[] = {
        "Battery limit (80%)",
        "Keyboard light timeout (30s)",
        "USB charging cutoff",
        "Boot animation sound",
        "LCD override"
    };
    gboolean polkit_ok = sense_polkit_available();

    for (int i = 0; i < 5; i++) {
        GtkWidget *row = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
        GtkWidget *title = s_label(titles[i], NULL);
        gtk_widget_set_hexpand(title, TRUE);
        s_add(row, title);

        int value = sense_get_option(names[i]);
        if (value < 0) {
            s_add(row, s_label("Unavailable on this model", "subtle"));
            s_add(root, row);
            continue;
        }

        const char *toggle[] = {"Off", "On", NULL};
        const char *usb[] = {"Off", "10%", "20%", "30%", NULL};
        GtkWidget *choice = gtk_drop_down_new_from_strings(i == 2 ? usb : toggle);
        guint sel = (i == 2) ? (guint)(value / 10) : (guint)CLAMP(value, 0, 1);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(choice), sel);
        GtkWidget *apply = s_button("Apply", "action");
        s_add(row, choice);
        s_add(row, apply);
        s_add(root, row);

        gboolean direct_w = sense_option_writable(names[i]);
        gboolean can_write = direct_w || polkit_ok;
        GtkWidget *status = s_label(direct_w ? "" : (polkit_ok ? "Requires Polkit auth" : "Read only"), "subtle");
        gtk_label_set_wrap(GTK_LABEL(status), TRUE);
        s_add(root, status);

        OptionRow *orow = g_new0(OptionRow, 1);
        orow->sd = sd;
        orow->name = names[i];
        orow->choice = choice;
        orow->status = status;
        orow->apply = apply;
        orow->usb = (i == 2);
        g_object_set_data_full(G_OBJECT(apply), "option-row", orow, g_free);
        g_signal_connect(apply, "clicked", G_CALLBACK(on_option_apply), orow);
        gtk_widget_set_sensitive(choice, can_write);
        gtk_widget_set_sensitive(apply, can_write);
    }

    /* Battery calibration (with explicit confirmation) */
    GtkWidget *cal_row = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *cal_title = s_label("Battery calibration", NULL);
    gtk_widget_set_hexpand(cal_title, TRUE);
    s_add(cal_row, cal_title);
    int cal_val = sense_get_option("battery_calibration");
    if (cal_val >= 0) {
        gboolean direct_w = sense_option_writable("battery_calibration");
        gboolean can_write = direct_w || polkit_ok;
        sd->cal_btn = s_button(cal_val == 1 ? "Stop Calibration" : "Start Calibration", "action");
        gtk_widget_set_sensitive(sd->cal_btn, can_write);
        g_signal_connect(sd->cal_btn, "clicked", G_CALLBACK(on_calibration_clicked), sd);
        s_add(cal_row, sd->cal_btn);
        s_add(root, cal_row);
        sd->cal_status = s_label(cal_val == 1 ? "Calibration currently active (keep AC plugged in)."
                                              : "Requires AC power and explicit confirmation.",
                                 "subtle");
        gtk_label_set_wrap(GTK_LABEL(sd->cal_status), TRUE);
        s_add(root, sd->cal_status);
    } else {
        s_add(cal_row, s_label("Unavailable on this model", "subtle"));
        s_add(root, cal_row);
    }

    /* Turbo Mode & CoolBoost (honest capability reporting) */
    GtkWidget *turbo_row = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *turbo_t = s_label("Turbo hotkey state", NULL);
    gtk_widget_set_hexpand(turbo_t, TRUE);
    s_add(turbo_row, turbo_t);
    const char *turbo_txt = sd->sample.turbo_available
                                ? (sd->sample.turbo_state == 1 ? "Active (Turbo)" : "Inactive (Auto)")
                                : "Not exposed (use Thermal Profile)";
    sd->turbo_label = s_label(turbo_txt, "subtle");
    s_add(turbo_row, sd->turbo_label);
    s_add(root, turbo_row);

    GtkWidget *cb_row = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *cb_t = s_label("CoolBoost", NULL);
    gtk_widget_set_hexpand(cb_t, TRUE);
    s_add(cb_row, cb_t);
    s_add(cb_row, s_label("Unavailable (not exposed by Linuwu-Sense)", "subtle"));
    s_add(root, cb_row);

    /* Independent CPU / GPU Fan Auto-or-Custom */
    s_add(root, s_label("INDEPENDENT FAN TARGETS", "section"));
    gboolean fan_can = sd->sample.fan_writable || (sd->sample.fan_available && polkit_ok);
    GtkWidget *ind_row = s_box(GTK_ORIENTATION_HORIZONTAL, 10);

    sd->ind_cpu_check = gtk_check_button_new_with_label("CPU Auto");
    sd->ind_cpu_spin = gtk_spin_button_new_with_range(50, 100, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(sd->ind_cpu_spin), sd->sample.fan[0] >= 50 ? sd->sample.fan[0] : 70);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(sd->ind_cpu_check), sd->sample.fan[0] == 0);
    gtk_widget_set_sensitive(sd->ind_cpu_spin, fan_can && sd->sample.fan[0] != 0);
    gtk_widget_set_sensitive(sd->ind_cpu_check, fan_can);
    g_signal_connect(sd->ind_cpu_check, "toggled", G_CALLBACK(on_ind_fan_toggled), sd->ind_cpu_spin);

    sd->ind_gpu_check = gtk_check_button_new_with_label("GPU Auto");
    sd->ind_gpu_spin = gtk_spin_button_new_with_range(50, 100, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(sd->ind_gpu_spin), sd->sample.fan[1] >= 50 ? sd->sample.fan[1] : 70);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(sd->ind_gpu_check), sd->sample.fan[1] == 0);
    gtk_widget_set_sensitive(sd->ind_gpu_spin, fan_can && sd->sample.fan[1] != 0);
    gtk_widget_set_sensitive(sd->ind_gpu_check, fan_can);
    g_signal_connect(sd->ind_gpu_check, "toggled", G_CALLBACK(on_ind_fan_toggled), sd->ind_gpu_spin);

    sd->ind_apply_btn = s_button("Apply", "action");
    gtk_widget_set_sensitive(sd->ind_apply_btn, fan_can);
    g_signal_connect(sd->ind_apply_btn, "clicked", G_CALLBACK(on_ind_fan_apply), sd);

    s_add(ind_row, sd->ind_cpu_check);
    s_add(ind_row, sd->ind_cpu_spin);
    s_add(ind_row, sd->ind_gpu_check);
    s_add(ind_row, sd->ind_gpu_spin);
    s_add(ind_row, sd->ind_apply_btn);
    s_add(root, ind_row);

    sd->ind_status = s_label(fan_can ? "Allows one fan in Auto (0) and the other in Custom (50–100%)."
                                     : "Fan control unavailable (driver not loaded or read-only).",
                             "subtle");
    gtk_label_set_wrap(GTK_LABEL(sd->ind_status), TRUE);
    s_add(root, sd->ind_status);

    return root;
}

static GtkWidget *build_rgb_tab(SettingsDialog *sd) {
    GtkWidget *root = s_box(GTK_ORIENTATION_VERTICAL, 10);
    s_add(root, s_label("FOUR-ZONE KEYBOARD RGB", "section"));

    gboolean available = sd->sample.rgb_available && !sd->sample.rgb_enek5130_hid;
    gboolean writable = sd->sample.rgb_writable || (available && sense_polkit_available());

    const char *notice_txt;
    if (sd->sample.rgb_enek5130_hid) {
        notice_txt = "ENEK5130 i2c-HID RGB controller detected. WMI RGB writes are ignored on this firmware; use hidraw tooling (kbrgb) for keyboard lighting.";
    } else if (!sd->sample.rgb_available) {
        notice_txt = "Unavailable on this model — Linuwu-Sense does not expose four_zoned_kb (e.g. single-color white backlight or driver not loaded).";
    } else {
        notice_txt = "Four-zone RGB keyboard detected via Linuwu-Sense.";
    }
    sd->rgb_notice = s_label(notice_txt, "subtle");
    gtk_label_set_wrap(GTK_LABEL(sd->rgb_notice), TRUE);
    s_add(root, sd->rgb_notice);

    SenseFourZoneRgb cur_fx = {.mode = 0, .speed = 2, .brightness = 100, .direction = 1, .red = 226, .green = 58, .blue = 66};
    if (available)
        sense_get_four_zone_rgb(&cur_fx);

    const char *modes[] = {"Static", "Breathing", "Neon", "Wave", "Shifting", "Zoom", "Meteor", "Twinkling", NULL};
    const char *dirs[] = {"Right → Left", "Left → Right", NULL};

    GtkWidget *fx_row1 = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    s_add(fx_row1, s_label("Effect", NULL));
    sd->rgb_mode = gtk_drop_down_new_from_strings(modes);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(sd->rgb_mode), (guint)CLAMP(cur_fx.mode, 0, 7));
    s_add(fx_row1, sd->rgb_mode);
    s_add(fx_row1, s_label("Direction", NULL));
    sd->rgb_dir = gtk_drop_down_new_from_strings(dirs);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(sd->rgb_dir), (guint)CLAMP(cur_fx.direction - 1, 0, 1));
    s_add(fx_row1, sd->rgb_dir);
    s_add(root, fx_row1);

    GtkWidget *fx_row2 = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    s_add(fx_row2, s_label("Speed", NULL));
    sd->rgb_speed = gtk_spin_button_new_with_range(0, 9, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(sd->rgb_speed), cur_fx.speed);
    s_add(fx_row2, sd->rgb_speed);
    s_add(fx_row2, s_label("Brightness", NULL));
    sd->rgb_bright = gtk_spin_button_new_with_range(0, 100, 5);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(sd->rgb_bright), cur_fx.brightness);
    s_add(fx_row2, sd->rgb_bright);
    s_add(root, fx_row2);

    GtkWidget *fx_row3 = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    s_add(fx_row3, s_label("R", NULL));
    sd->rgb_r = gtk_spin_button_new_with_range(0, 255, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(sd->rgb_r), cur_fx.red);
    s_add(fx_row3, sd->rgb_r);
    s_add(fx_row3, s_label("G", NULL));
    sd->rgb_g = gtk_spin_button_new_with_range(0, 255, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(sd->rgb_g), cur_fx.green);
    s_add(fx_row3, sd->rgb_g);
    s_add(fx_row3, s_label("B", NULL));
    sd->rgb_b = gtk_spin_button_new_with_range(0, 255, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(sd->rgb_b), cur_fx.blue);
    s_add(fx_row3, sd->rgb_b);
    sd->rgb_apply_fx = s_button("Apply Effect", "action");
    g_signal_connect(sd->rgb_apply_fx, "clicked", G_CALLBACK(on_rgb_fx_apply), sd);
    s_add(fx_row3, sd->rgb_apply_fx);
    s_add(root, fx_row3);

    /* Per-zone hex RGB */
    s_add(root, s_label("PER-ZONE COLORS (HEX RRGGBB)", "section"));
    SensePerZoneRgb cur_pz = {.zone = {"e23a42", "e23a42", "e23a42", "e23a42"}, .brightness = 100};
    if (available)
        sense_get_per_zone_rgb(&cur_pz);

    GtkWidget *z_row = s_box(GTK_ORIENTATION_HORIZONTAL, 6);
    for (int i = 0; i < 4; i++) {
        sd->rgb_zone_entry[i] = gtk_entry_new();
        gtk_entry_set_max_length(GTK_ENTRY(sd->rgb_zone_entry[i]), 7);
        gtk_editable_set_width_chars(GTK_EDITABLE(sd->rgb_zone_entry[i]), 8);
        gtk_editable_set_text(GTK_EDITABLE(sd->rgb_zone_entry[i]), cur_pz.zone[i]);
        s_add(z_row, sd->rgb_zone_entry[i]);
    }
    sd->rgb_zone_bright = gtk_spin_button_new_with_range(0, 100, 5);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(sd->rgb_zone_bright), cur_pz.brightness);
    s_add(z_row, sd->rgb_zone_bright);
    sd->rgb_apply_zones = s_button("Apply Zones", "action");
    g_signal_connect(sd->rgb_apply_zones, "clicked", G_CALLBACK(on_rgb_zones_apply), sd);
    s_add(z_row, sd->rgb_apply_zones);
    s_add(root, z_row);

    sd->rgb_status = s_label("", "message");
    gtk_label_set_wrap(GTK_LABEL(sd->rgb_status), TRUE);
    s_add(root, sd->rgb_status);

    GtkWidget *rgb_controls[] = {
        sd->rgb_mode, sd->rgb_dir, sd->rgb_speed, sd->rgb_bright,
        sd->rgb_r, sd->rgb_g, sd->rgb_b, sd->rgb_apply_fx,
        sd->rgb_zone_entry[0], sd->rgb_zone_entry[1], sd->rgb_zone_entry[2], sd->rgb_zone_entry[3],
        sd->rgb_zone_bright, sd->rgb_apply_zones
    };
    for (size_t i = 0; i < G_N_ELEMENTS(rgb_controls); i++)
        gtk_widget_set_sensitive(rgb_controls[i], writable);

    return root;
}

static GtkWidget *build_driver_tab(SettingsDialog *sd) {
    GtkWidget *root = s_box(GTK_ORIENTATION_VERTICAL, 10);

    s_add(root, s_label("LINUWU-SENSE DRIVER DIAGNOSTICS", "section"));
    sd->drv_state_lbl = s_label("Inspecting driver and kernel state…", "device");
    gtk_label_set_wrap(GTK_LABEL(sd->drv_state_lbl), TRUE);
    s_add(root, sd->drv_state_lbl);

    sd->drv_details_lbl = s_label("", "subtle");
    gtk_label_set_wrap(GTK_LABEL(sd->drv_details_lbl), TRUE);
    gtk_label_set_selectable(GTK_LABEL(sd->drv_details_lbl), TRUE);
    s_add(root, sd->drv_details_lbl);

    sd->drv_guidance_lbl = s_label("", "message");
    gtk_label_set_wrap(GTK_LABEL(sd->drv_guidance_lbl), TRUE);
    s_add(root, sd->drv_guidance_lbl);

    GtkWidget *actions = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    sd->btn_install = s_button("Install Driver", "action");
    sd->btn_repair = s_button("Repair / Rebuild", "mode");
    sd->btn_load = s_button("Load Module", "mode");
    sd->btn_uninstall = s_button("Uninstall", "mode");
    sd->btn_refresh_drv = s_button("Refresh", "mode");
    g_signal_connect(sd->btn_install, "clicked", G_CALLBACK(on_btn_install), sd);
    g_signal_connect(sd->btn_repair, "clicked", G_CALLBACK(on_btn_repair), sd);
    g_signal_connect(sd->btn_load, "clicked", G_CALLBACK(on_btn_load), sd);
    g_signal_connect(sd->btn_uninstall, "clicked", G_CALLBACK(on_btn_uninstall), sd);
    g_signal_connect(sd->btn_refresh_drv, "clicked", G_CALLBACK(on_btn_refresh_drv), sd);
    s_add(actions, sd->btn_install);
    s_add(actions, sd->btn_repair);
    s_add(actions, sd->btn_load);
    s_add(actions, sd->btn_uninstall);
    s_add(actions, sd->btn_refresh_drv);
    s_add(root, actions);

    sd->drv_op_status = s_label("", "subtle");
    gtk_label_set_wrap(GTK_LABEL(sd->drv_op_status), TRUE);
    s_add(root, sd->drv_op_status);

    s_add(root, s_label("HARDWARE & SYSTEM TELEMETRY", "section"));
    sd->drv_hw_lbl = s_label("Reading hardware telemetry…", "subtle");
    gtk_label_set_wrap(GTK_LABEL(sd->drv_hw_lbl), TRUE);
    gtk_label_set_selectable(GTK_LABEL(sd->drv_hw_lbl), TRUE);
    s_add(root, sd->drv_hw_lbl);

    s_add(root, s_label("NITROSENSE PHYSICAL KEY", "section"));
    GtkWidget *hk_row = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    gboolean hk_supported = driver_gnome_hotkey_supported();
    gboolean hk_bound = hk_supported && driver_gnome_hotkey_is_bound();
    sd->btn_hotkey = s_button(hk_bound ? "Unbind NitroSense Key" : "Bind NitroSense Key (XF86Launch1)", "mode");
    gtk_widget_set_sensitive(sd->btn_hotkey, hk_supported);
    g_signal_connect(sd->btn_hotkey, "clicked", G_CALLBACK(on_hotkey_clicked), sd);
    s_add(hk_row, sd->btn_hotkey);
    s_add(root, hk_row);
    sd->hotkey_status = s_label(
        hk_supported
            ? (hk_bound ? "NitroSense key (XF86Launch1 / KEY_PROG1) is bound to OpenSense."
                        : "Bind the hardware NitroSense key (XF86Launch1) to launch/focus OpenSense on GNOME.")
            : "Configure your desktop environment to map XF86Launch1 (KEY_PROG1) to 'opensense'.",
        "subtle");
    gtk_label_set_wrap(GTK_LABEL(sd->hotkey_status), TRUE);
    s_add(root, sd->hotkey_status);

    s_add(root, s_label("KERNEL DIAGNOSTIC LOG", "section"));
    sd->drv_log_lbl = s_label("Checking kernel logs…", "subtle");
    gtk_label_set_wrap(GTK_LABEL(sd->drv_log_lbl), TRUE);
    gtk_label_set_selectable(GTK_LABEL(sd->drv_log_lbl), TRUE);
    s_add(root, sd->drv_log_lbl);

    return root;
}

static void on_settings_destroy(GtkWidget *w, gpointer data) {
    (void)w;
    SettingsDialog *sd = data;
    sd->destroyed = TRUE;
    g_clear_object(&sd->capture_paintable);
    sd_unref(sd);
}

void settings_window_present(GtkWindow *parent,
                             const SenseSample *current_sample,
                             gboolean nvidia_enabled,
                             SettingsRefreshCallback on_hardware_changed,
                             gpointer callback_data) {
    SettingsDialog *sd = g_new0(SettingsDialog, 1);
    sd->refcount = 1;
    if (current_sample)
        sd->sample = *current_sample;
    sd->nvidia_enabled = nvidia_enabled;
    sd->on_changed = on_hardware_changed;
    sd->callback_data = callback_data;

    sd->win = gtk_window_new();
    gtk_widget_add_css_class(sd->win, "sense");
    gtk_window_set_title(GTK_WINDOW(sd->win), "OpenSense · Settings");
    gtk_window_set_transient_for(GTK_WINDOW(sd->win), parent);
    gtk_window_set_modal(GTK_WINDOW(sd->win), TRUE);
    gtk_window_set_default_size(GTK_WINDOW(sd->win), 660, 560);
    g_signal_connect(sd->win, "destroy", G_CALLBACK(on_settings_destroy), sd);

    GtkWidget *scroll = gtk_scrolled_window_new();
    gtk_window_set_child(GTK_WINDOW(sd->win), scroll);

    GtkWidget *root = s_box(GTK_ORIENTATION_VERTICAL, 12);
    gtk_widget_set_margin_top(root, 16);
    gtk_widget_set_margin_bottom(root, 16);
    gtk_widget_set_margin_start(root, 18);
    gtk_widget_set_margin_end(root, 18);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), root);

    GtkWidget *tabs = s_box(GTK_ORIENTATION_HORIZONTAL, 8);
    const char *tab_titles[] = {"Hardware", "Keyboard RGB", "Driver & System"};
    for (int i = 0; i < 3; i++) {
        sd->tab_btn[i] = gtk_toggle_button_new_with_label(tab_titles[i]);
        gtk_widget_add_css_class(sd->tab_btn[i], "mode");
        gtk_widget_set_hexpand(sd->tab_btn[i], TRUE);
        g_signal_connect(sd->tab_btn[i], "clicked", G_CALLBACK(on_tab_clicked), sd);
        s_add(tabs, sd->tab_btn[i]);
    }
    s_add(root, tabs);

    sd->stack = gtk_stack_new();
    gtk_stack_add_named(GTK_STACK(sd->stack), build_hardware_tab(sd), "hardware");
    gtk_stack_add_named(GTK_STACK(sd->stack), build_rgb_tab(sd), "rgb");
    gtk_stack_add_named(GTK_STACK(sd->stack), build_driver_tab(sd), "driver");
    s_add(root, sd->stack);

    /* If driver is not operational, open directly on Driver & System tab to guide user */
    int initial_tab = (!sd->sample.driver) ? 2 : 0;
    const char *names[] = {"hardware", "rgb", "driver"};
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(sd->tab_btn[initial_tab]), TRUE);
    gtk_stack_set_visible_child_name(GTK_STACK(sd->stack), names[initial_tab]);

    if (g_getenv("OPENSENSE_CAPTURE_SETTINGS"))
        sd->capture_paintable = gtk_widget_paintable_new(sd->win);
    gtk_window_present(GTK_WINDOW(sd->win));
    refresh_diagnostics_async(sd);
}
