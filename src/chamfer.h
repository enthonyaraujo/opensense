#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define OS_TYPE_CHAMFER_PANEL (os_chamfer_panel_get_type())
G_DECLARE_FINAL_TYPE(OsChamferPanel, os_chamfer_panel, OS, CHAMFER_PANEL, GtkWidget)

GtkWidget *os_chamfer_panel_new(const char *title);
GtkWidget *os_chamfer_panel_get_content(OsChamferPanel *self);

G_END_DECLS
