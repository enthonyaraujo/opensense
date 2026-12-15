#pragma once

#include <gtk/gtk.h>
#include "backend.h"

typedef void (*SettingsRefreshCallback)(gpointer user_data);
typedef void (*SettingsToastCallback)(const char *message, gpointer user_data);
typedef void (*SettingsCloseCallback)(gpointer user_data);

typedef struct SettingsDrawer SettingsDrawer;

SettingsDrawer *settings_drawer_create(GtkWindow *parent_window,
                                       gboolean nvidia_enabled,
                                       SettingsRefreshCallback on_hardware_changed,
                                       SettingsToastCallback on_toast,
                                       SettingsCloseCallback on_closed,
                                       gpointer callback_data);

GtkWidget *settings_drawer_widget(SettingsDrawer *sd);
void settings_drawer_open(SettingsDrawer *sd, const SenseSample *current_sample);
void settings_drawer_open_tab(SettingsDrawer *sd, const SenseSample *current_sample, const char *tab_name);
void settings_drawer_update_sample(SettingsDrawer *sd, const SenseSample *current_sample);
void settings_drawer_close(SettingsDrawer *sd);
gboolean settings_drawer_is_open(SettingsDrawer *sd);
void settings_drawer_set_width(SettingsDrawer *sd, int window_width);
void settings_drawer_destroy(SettingsDrawer *sd);
