#include "eco.h"

#include <string.h>

/* Only change a value once on entry. Restore it only if the same device
 * still has exactly the value OpenSense wrote. */
static int read_level(const char *device, const char *attr) {
    g_autofree char *path = g_build_filename("/sys/class", device, attr, NULL);
    g_autofree char *value = NULL;
    guint64 n;
    if (!g_file_get_contents(path, &value, NULL, NULL) ||
        !g_ascii_string_to_unsigned(g_strstrip(value), 10, 0, G_MAXINT, &n, NULL))
        return -1;
    return (int)n;
}

static void brightness(GDBusConnection *bus, const char *subsystem, const char *name,
                       int percent, gboolean active, int *saved) {
    if (!bus)
        return;
    g_autofree char *device = g_build_filename(subsystem, name, NULL);
    int max = read_level(device, "max_brightness");
    int current = read_level(device, "brightness");
    if (max <= 0 || current < 0 || current > max)
        return;
    int cap = (int)((gint64)max * percent / 100);
    if ((percent && !cap) || (active ? current <= cap : (*saved <= cap || current != cap)))
        return;
    g_autoptr(GVariant) reply = g_dbus_connection_call_sync(
        bus, "org.freedesktop.login1", "/org/freedesktop/login1/session/auto",
        "org.freedesktop.login1.Session", "SetBrightness",
        g_variant_new("(ssu)", subsystem, name, (guint)(active ? cap : *saved)),
        NULL, G_DBUS_CALL_FLAGS_NO_AUTO_START, 1500, NULL, NULL);
    if (active && reply)
        *saved = current;
}

static char *pactl(const char *command, const char *sink, const char *value) {
    const char *argv[] = {"pactl", command, sink, value, NULL};
    g_autoptr(GSubprocessLauncher) launcher = g_subprocess_launcher_new(
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    g_subprocess_launcher_setenv(launcher, "LC_ALL", "C", TRUE);
    g_autoptr(GSubprocess) p = g_subprocess_launcher_spawnv(launcher, argv, NULL);
    g_autofree char *out = NULL;
    if (!p || !g_subprocess_communicate_utf8(p, NULL, NULL, &out, NULL, NULL) ||
        !g_subprocess_get_successful(p))
        return NULL;
    g_strstrip(out);
    return g_steal_pointer(&out);
}

/* Skip unequal channels rather than destroy a user's stereo balance. */
static int sink_volume(const char *sink) {
    g_autofree char *out = pactl("get-sink-volume", sink, NULL);
    if (!out)
        return -1;
    g_auto(GStrv) channels = g_strsplit(out, ",", -1);
    int volume = -1;
    for (int i = 0; channels[i]; ++i) {
        char *slash = strchr(channels[i], '/');
        if (!slash)
            return -1;
        *slash = '\0';
        char *start = strrchr(channels[i], ':');
        guint64 n;
        if (!start || !g_ascii_string_to_unsigned(g_strstrip(start + 1), 10, 0, 65536, &n, NULL) ||
            (i && volume != (int)n))
            return -1;
        volume = (int)n;
    }
    return volume;
}

static void volume(EcoSession *s, gboolean active) {
    const int cap = 26214; /* 40% of PA_VOLUME_NORM */
    g_autofree char *sink = pactl("get-default-sink", NULL, NULL);
    if (!sink || !*sink || *sink == '-' || (!active && g_strcmp0(sink, s->sink)))
        return;
    int current = sink_volume(sink);
    if (active ? current <= cap : (current != cap || s->volume <= cap))
        return;
    g_autofree char *value = g_strdup_printf("%d", active ? cap : s->volume);
    g_autofree char *out = pactl("set-sink-volume", sink, value);
    if (active && out) {
        s->volume = current;
        s->sink = g_steal_pointer(&sink);
    }
}

void eco_sync(EcoSession *s, GDBusConnection *bus, gboolean active) {
    if (s->active == active)
        return;
    s->active = active;
    brightness(bus, "backlight", "intel_backlight", 40, active, &s->screen);
    brightness(bus, "leds", "acer::kbd_backlight", 0, active, &s->keyboard);
    volume(s, active);
    if (!active) {
        g_clear_pointer(&s->sink, g_free);
        s->screen = s->keyboard = s->volume = 0;
    }
}
