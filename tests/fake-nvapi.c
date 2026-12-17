#include <glib.h>
#include <stdint.h>
#include <string.h>

unsigned commands[16], n_commands;
int reject = -1;
static void (*notify)(const void *);

static int init(void) { return 0; }
static int enumerate(void **devices, unsigned *count) {
    *count = 1;
    devices[0] = devices;
    return 0;
}

static int monitor(void *data) {
    const unsigned *words = data;
    g_assert_cmphex(words[0], ==, 0x10098);
    memcpy(&notify, words + 20, sizeof(notify));
    return 0;
}

void report_whisper(unsigned support, unsigned enabled) {
    unsigned msg[323] = {[18] = 2, [35] = 0, [36] = enabled,
                         [44] = 5, [45] = support};
    g_assert_nonnull(notify);
    notify(msg);
}

static int set(void *data) {
    const unsigned *words = data;
    g_assert_cmphex(words[0], ==, 0x104c8);
    g_assert_cmpuint(words[1], ==, 1);
    g_assert_cmpuint(n_commands, <, G_N_ELEMENTS(commands));
    commands[n_commands++] = 100 * words[18] + words[19];
    return (int)words[18] == reject;
}

void *nvapi_QueryInterface(uint32_t id) {
    void *p = NULL;
    switch (id) {
    case 0x0150e828: { int (*f)(void) = init; memcpy(&p, &f, sizeof(p)); break; }
    case 0xe5ac921f: { int (*f)(void **, unsigned *) = enumerate; memcpy(&p, &f, sizeof(p)); break; }
    case 0x8c45954d: { int (*f)(void *) = monitor; memcpy(&p, &f, sizeof(p)); break; }
    case 0xd2561b69: { int (*f)(void *) = set; memcpy(&p, &f, sizeof(p)); break; }
    }
    return p;
}
