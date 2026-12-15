#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define OS_TYPE_FAN_GAUGE (os_fan_gauge_get_type())
G_DECLARE_FINAL_TYPE(OsFanGauge, os_fan_gauge, OS, FAN_GAUGE, GtkWidget)

GtkWidget *os_fan_gauge_new(const char *accessible_name);
void os_fan_gauge_set_values(OsFanGauge *self, int rpm, double target_pct, gboolean reduce_motion);
void os_fan_gauge_set_paused(OsFanGauge *self, gboolean paused);

G_END_DECLS
