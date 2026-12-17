#include "whisper.h"

#include <dlfcn.h>
#include <stdint.h>
#include <string.h>

/* Optional NVAPI JPAC v1 interface used by NitroSense 5.2.84. Resolve all
 * required entry points before initialization. Never emulate it with fan
 * settings, a frame limiter or a GPU power cap. Session process only. */
enum { ENABLE = 0, MODE = 1, MIN_FPS = 2, SUPPORT = 5 };
typedef struct {
    uint32_t key, value, reserved[7];
} Entry;
typedef struct {
    uint32_t version, count, reserved[16];
    Entry entries[32];
} Control;
/* Notifications include a separate header before the array of entries. */
typedef struct {
    uint32_t header[18], count, reserved[16];
    Entry entries[32];
} Status;
typedef struct {
    uint32_t version, reserved[19];
    void (*notify)(const void *);
    uint32_t padding[16];
} Monitor;
G_STATIC_ASSERT(sizeof(Control) == 0x4c8);
G_STATIC_ASSERT(sizeof(Monitor) == 0x98);
G_STATIC_ASSERT(G_STRUCT_OFFSET(Status, count) == 0x48);
G_STATIC_ASSERT(G_STRUCT_OFFSET(Status, entries) == 0x8c);

typedef struct {
    int (*init)(void);
    int (*enumerate)(void **, unsigned *);
    int (*monitor)(void *);
    int (*set)(void *);
} Api;

static Api api;
static int status;
enum { KNOWN = 1, SUPPORTED = 2, ENABLED = 4 };

static void on_status(const void *message) {
    const Status *data = message;
    if (!data || data->count > G_N_ELEMENTS(data->entries))
        return;
    int flags = 0;
    for (unsigned i = 0; i < data->count; i++) {
        const Entry *e = &data->entries[i];
        if (e->key == ENABLE)
            flags |= KNOWN | (e->value ? ENABLED : 0);
        if (e->key == SUPPORT && e->value)
            flags |= SUPPORTED;
    }
    g_atomic_int_set(&status, flags);
}

static gboolean load_api(void) {
    void *lib = dlopen("libnvidia-api.so.1", RTLD_LOCAL | RTLD_NOW);
    if (!lib)
        return FALSE;
    void *(*query)(uint32_t);
    void *symbol = dlsym(lib, "nvapi_QueryInterface");
    memcpy(&query, &symbol, sizeof(query));
    if (query) {
        symbol = query(0x8c45954d);
        memcpy(&api.monitor, &symbol, sizeof(api.monitor));
        symbol = query(0xd2561b69);
        memcpy(&api.set, &symbol, sizeof(api.set));
        symbol = query(0x0150e828);
        memcpy(&api.init, &symbol, sizeof(api.init));
        symbol = query(0xe5ac921f);
        memcpy(&api.enumerate, &symbol, sizeof(api.enumerate));
        if (api.monitor && api.set && api.init && api.enumerate)
            return TRUE; /* Monitor callback lifetime is the session process. */
    }
    dlclose(lib);
    return FALSE;
}

gboolean whisper_available(void) {
    static gsize loaded;
    if (g_once_init_enter(&loaded))
        g_once_init_leave(&loaded, load_api() ? 1 : 2);
    return loaded == 1;
}

static gboolean send_control(unsigned key, unsigned value) {
    Control cmd = {.version = (1u << 16) | sizeof(Control), .count = 1,
                   .entries = {{.key = key, .value = value}}};
    return api.set(&cmd) == 0;
}

void whisper_sync(gboolean quiet, gboolean awake) {
    static gboolean monitoring, owned, attempted;
    static Monitor monitor = {.version = (1u << 16) | sizeof(Monitor), .notify = on_status};
    if (!quiet)
        attempted = FALSE;
    if ((!quiet && !owned) || !awake || !whisper_available())
        return;
    if (!monitoring) {
        if (attempted)
            return;
        void *devices[64] = {0};
        unsigned count = 0;
        if (api.init() || api.enumerate(devices, &count) || count != 1 || api.monitor(&monitor)) {
            attempted = TRUE;
            return;
        }
        monitoring = TRUE;
    }
    if (!quiet && owned) {
        if (send_control(ENABLE, 0))
            owned = FALSE;
        return;
    }
    int flags = g_atomic_int_get(&status);
    if (owned || attempted || (flags & (KNOWN | SUPPORTED)) != (KNOWN | SUPPORTED))
        return;
    attempted = TRUE;
    if (flags & ENABLED) /* Already managed outside OpenSense. */
        return;
    if (!send_control(ENABLE, 1))
        return;
    owned = TRUE;
    if (!send_control(MODE, 1) || !send_control(MIN_FPS, 45)) {
        owned = !send_control(ENABLE, 0);
        g_warning("WhisperMode configuration failed%s", owned ? " and could not be reverted" : "");
    }
}
