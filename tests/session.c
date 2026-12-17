#include "eco.h"
#include "whisper.h"

#include <glib/gstdio.h>

extern unsigned commands[16], n_commands;
extern int reject;
void report_whisper(unsigned support, unsigned enabled);

static void test_whisper(void) {
    g_assert_true(whisper_available());
    whisper_sync(TRUE, FALSE);
    whisper_sync(TRUE, TRUE);
    report_whisper(0, 0);
    whisper_sync(TRUE, TRUE);
    g_assert_cmpuint(n_commands, ==, 0);
    report_whisper(1, 1);
    whisper_sync(TRUE, TRUE);
    whisper_sync(FALSE, TRUE);
    g_assert_cmpuint(n_commands, ==, 0);
    report_whisper(1, 0);
    whisper_sync(TRUE, TRUE);
    whisper_sync(TRUE, TRUE);
    g_assert_cmpuint(n_commands, ==, 3);
    g_assert_cmpuint(commands[0], ==, 1);
    g_assert_cmpuint(commands[1], ==, 101);
    g_assert_cmpuint(commands[2], ==, 245);
    whisper_sync(FALSE, FALSE);
    g_assert_cmpuint(n_commands, ==, 3);
    whisper_sync(FALSE, TRUE);
    g_assert_cmpuint(commands[3], ==, 0);
    reject = 1;
    g_test_expect_message(NULL, G_LOG_LEVEL_WARNING, "*configuration failed*");
    whisper_sync(TRUE, TRUE);
    g_test_assert_expected_messages();
    g_assert_cmpuint(n_commands, ==, 7);
    g_assert_cmpuint(commands[6], ==, 0);
}

static void test_eco(void) {
    if (!g_test_subprocess()) {
        g_test_trap_subprocess(NULL, 5000000, G_TEST_SUBPROCESS_DEFAULT);
        g_test_trap_assert_passed();
        return;
    }
    g_autofree char *dir = g_dir_make_tmp("opensense-eco-XXXXXX", NULL);
    g_assert_nonnull(dir);
    g_autofree char *tool = g_build_filename(dir, "pactl", NULL);
    g_autofree char *level = g_build_filename(dir, "level", NULL);
    g_setenv("PATH", dir, TRUE);
    g_setenv("TEST_LEVEL", level, TRUE);
    g_assert_true(g_file_set_contents(tool,
        "#!/bin/sh\ncase $1 in\n"
        "get-default-sink) echo speakers;;\n"
        "get-sink-volume) read -r v <\"$TEST_LEVEL\"; echo \"Volume: left: $v / 80%, right: $v / 80%\";;\n"
        "set-sink-volume) echo \"$3\" >\"$TEST_LEVEL\";;\nesac\n", -1, NULL));
    g_assert_cmpint(g_chmod(tool, 0700), ==, 0);
    EcoSession session = {0};
    g_assert_true(g_file_set_contents(level, "53000\n", -1, NULL));
    eco_sync(&session, NULL, TRUE);
    g_autofree char *value = NULL;
    g_assert_true(g_file_get_contents(level, &value, NULL, NULL));
    g_assert_cmpstr(value, ==, "26214\n");
    g_clear_pointer(&value, g_free);
    eco_sync(&session, NULL, FALSE);
    g_assert_true(g_file_get_contents(level, &value, NULL, NULL));
    g_assert_cmpstr(value, ==, "53000\n");
    g_clear_pointer(&value, g_free);
    eco_sync(&session, NULL, TRUE);
    g_assert_true(g_file_set_contents(level, "18000\n", -1, NULL));
    eco_sync(&session, NULL, FALSE);
    g_assert_true(g_file_get_contents(level, &value, NULL, NULL));
    g_assert_cmpstr(value, ==, "18000\n");
    g_remove(tool);
    g_remove(level);
    g_rmdir(dir);
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/session/whisper", test_whisper);
    g_test_add_func("/session/eco", test_eco);
    return g_test_run();
}
