#pragma once

#include <glib.h>

/* The control interface may be absent even on systems with working NVML. */
gboolean whisper_available(void);
void whisper_sync(gboolean quiet, gboolean awake);
