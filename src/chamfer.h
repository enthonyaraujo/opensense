#pragma once

#include <gtk/gtk.h>

G_BEGIN_DECLS

/* Chamfered 45° (18px) panel with 2px alternating #1e1e21 / #1a1a1d stripes
 * and flush left-aligned trapezoidal section header (#55555c -> #2c2c31). */
#define OS_TYPE_CHAMFER_PANEL (os_chamfer_panel_get_type())
G_DECLARE_FINAL_TYPE(OsChamferPanel, os_chamfer_panel, OS, CHAMFER_PANEL, GtkWidget)

GtkWidget *os_chamfer_panel_new(const char *title);
GtkWidget *os_chamfer_panel_get_content(OsChamferPanel *self);

/* Side-by-side trapezoidal tab button (used for AC / Battery power tabs). */
#define OS_TYPE_TRAP_TAB (os_trap_tab_get_type())
G_DECLARE_FINAL_TYPE(OsTrapTab, os_trap_tab, OS, TRAP_TAB, GtkToggleButton)

GtkWidget *os_trap_tab_new(const char *label);

G_END_DECLS
