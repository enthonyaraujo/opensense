#include "chamfer.h"
#include "render.h"

#define FRAME_CUT 16.0
#define HEADER_HEIGHT 38

struct _OsChamferPanel {
    GtkWidget parent_instance;
    GtkWidget *body;
    GtkWidget *content;
    GdkTexture *frame;
    int frame_width;
    int frame_height;
    int frame_scale;
};

G_DEFINE_FINAL_TYPE(OsChamferPanel, os_chamfer_panel, GTK_TYPE_WIDGET)

static void frame_path(cairo_t *cr, double width, double height, double cut, double inset) {
    /* Offset the diagonal by the same normal distance as the straight edges. */
    double diagonal = cut - inset * (2.0 - G_SQRT2);
    double right = width - inset;
    double bottom = height - inset;
    cairo_move_to(cr, inset, inset);
    cairo_line_to(cr, right - diagonal, inset);
    cairo_line_to(cr, right, inset + diagonal);
    cairo_line_to(cr, right, bottom);
    cairo_line_to(cr, inset + diagonal, bottom);
    cairo_line_to(cr, inset, bottom - diagonal);
    cairo_close_path(cr);
}

static GdkTexture *build_frame(int width, int height, int scale) {
    cairo_surface_t *image = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, width * scale, height * scale);
    cairo_surface_set_device_scale(image, scale, scale);
    cairo_t *cr = cairo_create(image);
    double cut = MIN(FRAME_CUT, MIN(width, height) / 3.0);

    frame_path(cr, width, height, cut, 0.5);
    cairo_save(cr);
    cairo_clip(cr);

    cairo_pattern_t *surface = cairo_pattern_create_linear(0, 0, width * 0.45, height);
    cairo_pattern_add_color_stop_rgb(surface, 0, 0.111, 0.123, 0.147);
    cairo_pattern_add_color_stop_rgb(surface, 1, 0.070, 0.078, 0.096);
    cairo_set_source(cr, surface);
    cairo_paint(cr);
    cairo_pattern_destroy(surface);

    cairo_pattern_t *rail = cairo_pattern_create_linear(0, 0, 0, HEADER_HEIGHT);
    cairo_pattern_add_color_stop_rgb(rail, 0, 0.157, 0.170, 0.194);
    cairo_pattern_add_color_stop_rgb(rail, 1, 0.108, 0.119, 0.141);
    cairo_set_source(cr, rail);
    cairo_rectangle(cr, 0, 0, width, HEADER_HEIGHT);
    cairo_fill(cr);
    cairo_pattern_destroy(rail);

    /* Fine brushing on the header rail only. */
    cairo_set_source_rgba(cr, 0.84, 0.88, 0.96, 0.021);
    for (int y = 2; y < HEADER_HEIGHT; y += 3)
        cairo_rectangle(cr, 0, y, width, 1);
    cairo_fill(cr);
    cairo_restore(cr);

    frame_path(cr, width, height, cut, 1.5);
    cairo_set_source_rgba(cr, 0.73, 0.79, 0.88, 0.045);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    frame_path(cr, width, height, cut, 0.5);
    cairo_pattern_t *edge = cairo_pattern_create_linear(0, 0, 0, height);
    cairo_pattern_add_color_stop_rgb(edge, 0, 0.280, 0.307, 0.354);
    cairo_pattern_add_color_stop_rgb(edge, 0.28, 0.177, 0.194, 0.226);
    cairo_pattern_add_color_stop_rgb(edge, 1, 0.140, 0.157, 0.188);
    cairo_set_source(cr, edge);
    cairo_stroke(cr);
    cairo_pattern_destroy(edge);

    cairo_set_source_rgb(cr, 0.198, 0.220, 0.259);
    cairo_rectangle(cr, 1, HEADER_HEIGHT, width - 2, 1);
    cairo_fill(cr);

    /* Strike in the title rail, cut on the same 45° axis as the frame. */
    cairo_set_source_rgb(cr, 0.976, 0.318, 0.365);
    cairo_move_to(cr, 15, 15);
    cairo_line_to(cr, 22, 15);
    cairo_line_to(cr, 22, 21);
    cairo_line_to(cr, 15, 28);
    cairo_close_path(cr);
    cairo_fill(cr);

    cairo_destroy(cr);
    return os_texture_take_surface(image);
}

static void os_chamfer_panel_snapshot(GtkWidget *widget, GtkSnapshot *snapshot) {
    OsChamferPanel *self = OS_CHAMFER_PANEL(widget);
    int width = gtk_widget_get_width(widget);
    int height = gtk_widget_get_height(widget);
    int scale = gtk_widget_get_scale_factor(widget);
    if (width > 2 && height > HEADER_HEIGHT) {
        if (!self->frame || self->frame_width != width || self->frame_height != height ||
            self->frame_scale != scale) {
            g_clear_object(&self->frame);
            self->frame = build_frame(width, height, scale);
            self->frame_width = width;
            self->frame_height = height;
            self->frame_scale = scale;
        }
        gtk_snapshot_append_texture(snapshot, self->frame, &GRAPHENE_RECT_INIT(0, 0, width, height));
    }
    gtk_widget_snapshot_child(widget, self->body, snapshot);
}

static void os_chamfer_panel_dispose(GObject *object) {
    OsChamferPanel *self = OS_CHAMFER_PANEL(object);
    g_clear_pointer(&self->body, gtk_widget_unparent);
    g_clear_object(&self->frame);
    G_OBJECT_CLASS(os_chamfer_panel_parent_class)->dispose(object);
}

static void os_chamfer_panel_class_init(OsChamferPanelClass *klass) {
    G_OBJECT_CLASS(klass)->dispose = os_chamfer_panel_dispose;
    GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);
    widget_class->snapshot = os_chamfer_panel_snapshot;
    gtk_widget_class_set_layout_manager_type(widget_class, GTK_TYPE_BIN_LAYOUT);
    gtk_widget_class_set_accessible_role(widget_class, GTK_ACCESSIBLE_ROLE_GROUP);
}

static void os_chamfer_panel_init(OsChamferPanel *self) {
    self->body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_parent(self->body, GTK_WIDGET(self));
}

GtkWidget *os_chamfer_panel_new(const char *title) {
    OsChamferPanel *self = g_object_new(OS_TYPE_CHAMFER_PANEL, NULL);
    GtkWidget *header = gtk_label_new(title);
    gtk_label_set_xalign(GTK_LABEL(header), 0);
    gtk_label_set_ellipsize(GTK_LABEL(header), PANGO_ELLIPSIZE_END);
    gtk_widget_set_margin_start(header, 33);
    gtk_widget_set_margin_end(header, 20);
    gtk_widget_set_size_request(header, -1, HEADER_HEIGHT + 1);
    gtk_widget_add_css_class(header, "section-title");
    gtk_box_append(GTK_BOX(self->body), header);
    gtk_accessible_update_property(GTK_ACCESSIBLE(self), GTK_ACCESSIBLE_PROPERTY_LABEL, title, -1);

    self->content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    gtk_widget_set_margin_top(self->content, 12);
    gtk_widget_set_margin_bottom(self->content, 13);
    gtk_widget_set_margin_start(self->content, 13);
    gtk_widget_set_margin_end(self->content, 13);
    gtk_widget_set_vexpand(self->content, TRUE);
    gtk_box_append(GTK_BOX(self->body), self->content);
    return GTK_WIDGET(self);
}

GtkWidget *os_chamfer_panel_get_content(OsChamferPanel *self) {
    g_return_val_if_fail(OS_IS_CHAMFER_PANEL(self), NULL);
    return self->content;
}
