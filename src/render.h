#pragma once

#include <gtk/gtk.h>

/* Wrap a Cairo ARGB32 image in a GTK texture without copying pixels. */
static inline GdkTexture *os_texture_take_surface(cairo_surface_t *surface) {
    cairo_surface_flush(surface);
    int width = cairo_image_surface_get_width(surface);
    int height = cairo_image_surface_get_height(surface);
    int stride = cairo_image_surface_get_stride(surface);
    GBytes *pixels = g_bytes_new_with_free_func(
        cairo_image_surface_get_data(surface), (gsize)stride * height,
        (GDestroyNotify)cairo_surface_destroy, surface);
    GdkTexture *texture = gdk_memory_texture_new(width, height, GDK_MEMORY_DEFAULT, pixels, stride);
    g_bytes_unref(pixels);
    return texture;
}
