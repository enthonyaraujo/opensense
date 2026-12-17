#pragma once

#include <gio/gio.h>

typedef struct {
    gboolean active;
    int screen, keyboard, volume;
    char *sink;
} EcoSession;

void eco_sync(EcoSession *session, GDBusConnection *system_bus, gboolean active);
