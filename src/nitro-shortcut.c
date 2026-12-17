#include <gio/gio.h>
#include <string.h>
#include <unistd.h>

#define MEDIA_KEYS "org.gnome.settings-daemon.plugins.media-keys"
#define CUSTOM_KEY MEDIA_KEYS ".custom-keybinding"
#define CUSTOM_LIST "custom-keybindings"
#define SHORTCUT_PATH "/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/pnsense/"
#define NITRO_KEY "XF86Launch1"

static gboolean matches_model(void) {
    g_autofree char *vendor = NULL;
    g_autofree char *model = NULL;

    return g_file_get_contents("/sys/class/dmi/id/sys_vendor", &vendor, NULL, NULL) &&
           g_file_get_contents("/sys/class/dmi/id/product_name", &model, NULL, NULL) &&
           g_str_equal(g_strstrip(vendor), "Acer") &&
           g_str_equal(g_strstrip(model), "Nitro ANV15-51");
}

static gboolean is_nitro_key(const char *binding) {
    return g_ascii_strcasecmp(binding, NITRO_KEY) == 0;
}

static gboolean has_builtin_conflict(GSettingsSchemaSource *source) {
    static const char *const schemas[] = {
        MEDIA_KEYS, "org.gnome.desktop.wm.keybindings", "org.gnome.shell.keybindings",
        "org.gnome.mutter.keybindings", "org.gnome.mutter.wayland.keybindings",
    };

    for (gsize i = 0; i < G_N_ELEMENTS(schemas); i++) {
        g_autoptr(GSettingsSchema) schema =
            g_settings_schema_source_lookup(source, schemas[i], TRUE);
        if (!schema)
            continue;

        g_autoptr(GSettings) settings = g_settings_new_full(schema, NULL, NULL);
        g_auto(GStrv) keys = g_settings_schema_list_keys(schema);
        for (gsize j = 0; keys[j]; j++) {
            g_autoptr(GVariant) value = g_settings_get_value(settings, keys[j]);
            if (g_variant_is_of_type(value, G_VARIANT_TYPE_STRING) &&
                is_nitro_key(g_variant_get_string(value, NULL)))
                return TRUE;

            if (g_variant_is_of_type(value, G_VARIANT_TYPE_STRING_ARRAY)) {
                g_auto(GStrv) bindings = g_variant_dup_strv(value, NULL);
                for (gsize k = 0; bindings[k]; k++) {
                    if (is_nitro_key(bindings[k]))
                        return TRUE;
                }
            }
        }
    }

    return FALSE;
}

static gboolean has_custom_conflict(GSettingsSchema *schema, char **paths, int previous) {

    for (gsize i = 0; paths[i]; i++) {
        if ((int)i == previous)
            continue;
        if (g_str_equal(paths[i], SHORTCUT_PATH))
            return TRUE;

        if (!g_str_has_prefix(paths[i], "/") || !g_str_has_suffix(paths[i], "/") ||
            strstr(paths[i], "//"))
            continue;

        g_autoptr(GSettings) shortcut = g_settings_new_full(schema, NULL, paths[i]);
        g_autofree char *binding = g_settings_get_string(shortcut, "binding");
        if (is_nitro_key(binding))
            return TRUE;
    }

    return FALSE;
}

/* User units and GSettings belong to the logged-in user, not package scripts. */
static gboolean user_systemctl(const char *action, const char *option, const char *unit) {
    const char *argv[] = {"systemctl", "--user", action, option, unit, NULL};
    g_autoptr(GSubprocess) cmd = g_subprocess_newv(argv, G_SUBPROCESS_FLAGS_NONE, NULL);
    return cmd && g_subprocess_wait_check(cmd, NULL, NULL);
}

static void migrate_power_service(void) {
    g_autofree char *dir = g_build_filename(g_get_user_config_dir(), "systemd/user", NULL);
    g_autofree char *link = g_build_filename(dir, "default.target.wants/opensense-power.service", NULL);
    g_autofree char *target = g_file_read_link(link, NULL);
    if (!target)
        return;
    g_autofree char *local = g_build_filename(dir, "opensense-power.service", NULL);
    if (g_file_test(local, G_FILE_TEST_EXISTS)) {
        g_autofree char *text = NULL;
        if (!g_file_get_contents(local, &text, NULL, NULL) ||
            !strstr(text, "Description=OpenSense AC/Battery Power Plan Switcher\n") ||
            !strstr(text, "/opensense --power-daemon\n"))
            return;
    }
    if (strcmp(target, "/usr/lib/systemd/user/opensense-power.service") &&
        strcmp(target, "/usr/local/lib/systemd/user/opensense-power.service") &&
        strcmp(target, local) && strcmp(target, "../opensense-power.service"))
        return;
    if (user_systemctl("daemon-reload", NULL, NULL) &&
        user_systemctl("enable", "--now", "pnsense-power.service")) {
        user_systemctl("stop", "opensense-power.service", NULL);
        unlink(link);
    }
}

static int previous_shortcut(GSettingsSchema *schema, char **paths) {
    const char *automatic = "/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/opensense-nitro/";
    const char *manual = "/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/opensense/";
    for (int i = 0; paths[i]; i++) {
        if (strcmp(paths[i], automatic) && strcmp(paths[i], manual))
            continue;
        g_autoptr(GSettings) old = g_settings_new_full(schema, NULL, paths[i]);
        g_autofree char *name = g_settings_get_string(old, "name");
        g_autofree char *command = g_settings_get_string(old, "command");
        g_autofree char *binding = g_settings_get_string(old, "binding");
        if (is_nitro_key(binding) &&
            (!strcmp(name, "OpenSense") || !strcmp(name, "OpenSense (NitroSense Key)")) &&
            (!strcmp(command, "opensense") || !strcmp(command, "/usr/bin/opensense") ||
             !strcmp(command, "/usr/local/bin/opensense")))
            return i;
    }
    return -1;
}

int main(int argc, char **argv) {
    if (geteuid() == 0)
        return 0;
    migrate_power_service();
    const char *desktop = g_getenv("XDG_CURRENT_DESKTOP");
    if (!desktop || !strstr(desktop, "GNOME"))
        return 0;

    g_autofree char *state_dir = g_build_filename(g_get_user_state_dir(), "pnsense", NULL);
    g_autofree char *marker = g_build_filename(state_dir, "nitro-shortcut-configured", NULL);
    if (g_file_test(marker, G_FILE_TEST_EXISTS))
        return 0;

    GSettingsSchemaSource *source = g_settings_schema_source_get_default();
    if (!source)
        return 0;

    g_autoptr(GSettingsSchema) media_schema = g_settings_schema_source_lookup(source, MEDIA_KEYS, TRUE);
    g_autoptr(GSettingsSchema) custom_schema = g_settings_schema_source_lookup(source, CUSTOM_KEY, TRUE);
    if (!media_schema || !custom_schema || has_builtin_conflict(source))
        return 0;

    g_autoptr(GSettings) media = g_settings_new_full(media_schema, NULL, NULL);
    g_auto(GStrv) paths = g_settings_get_strv(media, CUSTOM_LIST);
    int previous = previous_shortcut(custom_schema, paths);
    g_autofree char *old_marker = g_build_filename(g_get_user_state_dir(), "opensense",
                                                  "nitro-shortcut-configured", NULL);
    if (previous < 0 && ((argc > 1 && !strcmp(argv[1], "--migrate")) ||
                         !matches_model() || g_file_test(old_marker, G_FILE_TEST_EXISTS)))
        return 0;
    if (!g_settings_is_writable(media, CUSTOM_LIST) || has_custom_conflict(custom_schema, paths, previous))
        return 0;

    g_autoptr(GSettings) shortcut = g_settings_new_full(custom_schema, NULL, SHORTCUT_PATH);
    static const char *const fields[] = {"name", "command", "binding"};
    for (gsize i = 0; i < G_N_ELEMENTS(fields); i++) {
        g_autoptr(GVariant) existing = g_settings_get_user_value(shortcut, fields[i]);
        if (existing || !g_settings_is_writable(shortcut, fields[i]))
            return 0;
    }

    if (g_mkdir_with_parents(state_dir, 0700) < 0)
        return 1;

    g_settings_delay(shortcut);
    if (!g_settings_set_string(shortcut, "name", "PNSense") ||
        !g_settings_set_string(shortcut, "command", "pnsense") ||
        !g_settings_set_string(shortcut, "binding", NITRO_KEY))
        return 1;
    g_settings_apply(shortcut);

    g_autoptr(GPtrArray) updated = g_ptr_array_new();
    for (gsize i = 0; paths[i]; i++)
        g_ptr_array_add(updated, (int)i == previous ? (gpointer) SHORTCUT_PATH : paths[i]);
    if (previous < 0)
        g_ptr_array_add(updated, (gpointer) SHORTCUT_PATH);
    g_ptr_array_add(updated, NULL);
    if (!g_settings_set_strv(media, CUSTOM_LIST, (const char *const *) updated->pdata))
        return 1;

    g_settings_sync();
    return g_file_set_contents(marker, "", 0, NULL) ? 0 : 1;
}
