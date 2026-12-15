#pragma once

#include <gtk/gtk.h>
#include "backend.h"

typedef void (*SettingsRefreshCallback)(gpointer user_data);

void settings_window_present(GtkWindow *parent,
                             const SenseSample *current_sample,
                             gboolean nvidia_enabled,
                             SettingsRefreshCallback on_hardware_changed,
                             gpointer callback_data);
