#pragma once
#include <glib.h>

#define SENSE_UNKNOWN (-1)
typedef struct {
    int rpm[2], fan[2], temp[2], load[2];
    int ac, battery;
    gboolean driver, fan_writable, profile_writable;
    char profile[64], choices[256], model[128];
} SenseSample;
typedef struct {
    guint64 total, idle;
    gboolean have_cpu;
    gboolean nvidia;
    void *nvlib, *nvdevice;
    gboolean nv_initialized;
} SenseBackend;

void sense_init(SenseBackend *b, gboolean nvidia);
void sense_close(SenseBackend *b);
void sense_read(SenseBackend *b, SenseSample *s);
gboolean sense_parse_fans(const char *value, int *cpu, int *gpu);
gboolean sense_valid_fan(int value);
gboolean sense_set_fans(int cpu, int gpu, GError **error);
gboolean sense_set_profile(const char *profile, GError **error);
int sense_get_option(const char *name);
gboolean sense_option_writable(const char *name);
gboolean sense_set_option(const char *name, int value, GError **error);
