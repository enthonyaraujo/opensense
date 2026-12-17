/* Exercise the actual patched fan code without loading a module or touching ACPI. */
#include <glib.h>
#include <stdbool.h>
#include <string.h>

typedef guint8 u8;
typedef guint32 u32;
typedef guint64 u64;
typedef int acpi_status;
typedef gsize acpi_size;
typedef unsigned int umode_t;
enum { AE_OK, AE_ERROR, AE_BAD_PARAMETER, AE_BAD_DATA };
enum { ACPI_TYPE_INTEGER = 1, ACPI_TYPE_BUFFER };
enum hwmon_sensor_types { hwmon_temp, hwmon_fan };
struct acpi_buffer { acpi_size length; void *pointer; };
union acpi_object {
    int type;
    struct { int type; u64 value; } integer;
    struct { int type; u32 length; u8 *pointer; } buffer;
};
static struct { bool phn14_sensors; } model, *quirks = &model;
#define ACPI_FAILURE(status) ((status) != AE_OK)
#define ACPI_ALLOCATE_BUFFER 0
#define WMID_GUID4 NULL
#define BIT(n) (1ULL << (n))
#define ARRAY_SIZE(a) ((int)G_N_ELEMENTS(a))
static GMutex acer_fan_lock;
#define guard(type) g_autoptr(GMutexLocker) lock = g_mutex_locker_new
#define pr_warn_ratelimited(...) ((void)0)
#define kfree(ptr) ((void)(ptr))

static u32 get_unaligned_le32(const void *p) {
    u32 v;
    memcpy(&v, p, sizeof(v));
    return GUINT32_FROM_LE(v);
}

static u64 get_unaligned_le64(const void *p) {
    u64 v;
    memcpy(&v, p, sizeof(v));
    return GUINT64_FROM_LE(v);
}

static union acpi_object ack = {.integer = {ACPI_TYPE_INTEGER, 0}};
static union acpi_object *reply = &ack;
static unsigned int calls, reject_at;
static u32 methods[3];
static u64 inputs[3];

static acpi_status wmi_evaluate_method(const char *guid, int instance, u32 method,
                                       struct acpi_buffer *in, struct acpi_buffer *out) {
    (void)guid;
    (void)instance;
    g_assert_cmpuint(calls, <, G_N_ELEMENTS(inputs));
    methods[calls] = method;
    inputs[calls++] = *(u64 *)in->pointer;
    ack.integer.value = calls == reject_at ? 1 : 0;
    out->pointer = reply;
    return AE_OK;
}

#include "driver-fans.inc"

static void test_commands(void) {
    static const struct {
        int cpu, gpu;
        unsigned int count;
        u64 input[3];
    } cases[] = {
        {0, 0, 1, {0x410009}},
        {100, 100, 1, {0x820009}},
        {0, 75, 3, {0x10001, 0xc00008, 0x4b04}},
        {65, 0, 3, {0x400008, 0x30001, 0x4101}},
        {50, 100, 3, {0xc30009, 0x3201, 0x6404}},
    };
    for (unsigned i = 0; i < G_N_ELEMENTS(cases); i++) {
        for (reject_at = 0; reject_at <= cases[i].count; reject_at++) {
            calls = 0;
            acpi_status status = acer_set_fan_speed(cases[i].cpu, cases[i].gpu);
            g_assert_cmpint(status, ==, reject_at ? AE_ERROR : AE_OK);
            g_assert_cmpuint(calls, ==, reject_at ? reject_at : cases[i].count);
            g_assert_cmpint(fan_state_valid, ==, !reject_at);
            if (!reject_at) {
                g_assert_cmpint(cpu_fan_speed, ==, cases[i].cpu);
                g_assert_cmpint(gpu_fan_speed, ==, cases[i].gpu);
            }
            for (unsigned j = 0; j < calls; j++) {
                g_assert_cmpuint(inputs[j], ==, cases[i].input[j]);
                g_assert_cmpuint(methods[j], ==, inputs[j] > 0xffff ? 14 : 16);
            }
        }
    }
    calls = reject_at = 0;
    g_assert_cmpint(acer_set_fan_speed(-1, 70), ==, AE_BAD_PARAMETER);
    g_assert_cmpint(acer_set_fan_speed(70, 101), ==, AE_BAD_PARAMETER);
    g_assert_cmpuint(calls, ==, 0);
}

static void test_replies(void) {
    u8 bytes[] = {0, 1, 0, 0};
    union acpi_object buf = {.buffer = {ACPI_TYPE_BUFFER, sizeof(bytes), bytes}};
    g_assert_cmpint(acer_fan_ack(&buf), ==, AE_OK);
    bytes[0] = 2;
    g_assert_cmpint(acer_fan_ack(&buf), ==, AE_ERROR);
    buf.buffer.length = 0;
    g_assert_cmpint(acer_fan_ack(&buf), ==, AE_BAD_DATA);

    calls = reject_at = 0;
    u64 rpm;
    reply = NULL;
    g_assert_cmpint(acer_set_fan_speed(0, 0), ==, AE_BAD_DATA);
    g_assert_false(fan_state_valid);
    g_assert_cmpint(WMI_gaming_execute_u64(5, 0x801, &rpm), ==, AE_BAD_DATA);
    reply = &ack;
    g_assert_cmpint(WMI_gaming_execute_u64(5, 0x801, &rpm), ==, AE_OK);
    g_assert_cmpuint(rpm, ==, 0);
}

static void test_channels(void) {
    const int ids[] = {2, 6, 8, 9};
    g_assert_cmpstr(acer_fan_labels[2], ==, "SYS2");
    g_assert_cmpstr(acer_fan_labels[3], ==, "GPU2");
    for (int phn = 0; phn <= 1; phn++) {
        model.phn14_sensors = phn;
        for (int bit = 0; bit < 16; bit++) {
            u64 sensors = BIT(bit);
            for (int i = 0; i < 4; i++) {
                bool present = phn ? i < 2 && bit == i : bit == ids[i] - 1;
                g_assert_cmpuint(acer_wmi_hwmon_is_visible(&sensors, hwmon_fan, 0, i),
                                 ==, present ? 0444 : 0);
            }
        }
    }
}

int main(int argc, char **argv) {
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/driver/fan/commands", test_commands);
    g_test_add_func("/driver/fan/replies", test_replies);
    g_test_add_func("/driver/fan/channels", test_channels);
    return g_test_run();
}
