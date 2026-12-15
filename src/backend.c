#define _POSIX_C_SOURCE 200809L
#include "backend.h"
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <dlfcn.h>

#define BASE "/sys/module/linuwu_sense/drivers/platform:acer-wmi/acer-wmi"
#define PROFILE "/sys/firmware/acpi/platform_profile"
#define CHOICES "/sys/firmware/acpi/platform_profile_choices"
static char *read_text(const char *path) {
    char *v = NULL;
    if (!g_file_get_contents(path, &v, NULL, NULL)) return NULL;
    return g_strstrip(v);
}
static int number(const char *path) {
    g_autofree char *v = read_text(path);
    if (!v || !*v) return -1;
    char *end;
    errno = 0;
    gint64 x = g_ascii_strtoll(v, &end, 10);
    return !errno && !*end && x >= 0 && x <= G_MAXINT ? (int)x : -1;
}
static int in_dir(const char *dir, const char *name) {
    g_autofree char *p = g_build_filename(dir, name, NULL);
    return number(p);
}
static char *attribute(const char *name) {
    const char *dirs[] = {BASE "/nitro_sense", BASE "/predator_sense", NULL};
    for (int i=0; dirs[i]; i++) {
        char *p = g_build_filename(dirs[i], name, NULL);
        if (g_file_test(p, G_FILE_TEST_EXISTS)) return p;
        g_free(p);
    }
    return NULL;
}
static gboolean writable(const char *p) {
    return p && access(p, W_OK) == 0;
}
static gboolean write_value(const char *p, const char *value, GError **error) {
    if (!p || !writable(p) || geteuid() == 0) {
        g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_ACCES,
            "Control unavailable or permission denied. Use the driver's documented permissions; do not run as root.");
        return FALSE;
    }
    int fd = open(p, O_WRONLY | O_CLOEXEC);
    if (fd < 0) {
        g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(errno), "%s", g_strerror(errno));
        return FALSE;
    }
    size_t len = strlen(value);
    ssize_t n;
    do { n = write(fd, value, len); } while (n < 0 && errno == EINTR);
    int saved = errno;
    close(fd);
    if (n != (ssize_t)len) {
        g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_FAILED, "Write failed: %s", n < 0 ? g_strerror(saved) : "short write");
        return FALSE;
    }
    return TRUE;
}
gboolean sense_parse_fans(const char *v, int *cpu, int *gpu) {
    if (!v) return FALSE;
    char *end;
    errno = 0;
    gint64 a = g_ascii_strtoll(v, &end, 10);
    if (errno || end == v || *end != ',' || a < 0 || a > 100) return FALSE;
    const char *start = end + 1;
    errno = 0;
    gint64 b = g_ascii_strtoll(start, &end, 10);
    if (errno || end == start || b < 0 || b > 100) return FALSE;
    while (g_ascii_isspace(*end)) end++;
    if (*end) return FALSE;
    *cpu = (int)a; *gpu = (int)b;
    return TRUE;
}
gboolean sense_valid_fan(int v) { return v == 0 || (v >= 50 && v <= 100); }
gboolean sense_set_fans(int cpu, int gpu, GError **error) {
    if (!sense_valid_fan(cpu) || !sense_valid_fan(gpu)) {
        g_set_error_literal(error, G_FILE_ERROR, G_FILE_ERROR_INVAL, "Use Auto or 50–100%.");
        return FALSE;
    }
    g_autofree char *p = attribute("fan_speed");
    g_autofree char *v = g_strdup_printf("%d,%d\n", cpu, gpu);
    if (!write_value(p,v,error)) return FALSE;
    g_autofree char *actual = read_text(p);
    int a,b;
    if (!sense_parse_fans(actual,&a,&b) || a != cpu || b != gpu) {
        g_set_error_literal(error,G_FILE_ERROR,G_FILE_ERROR_FAILED,"Fan setting was not confirmed by the driver.");
        return FALSE;
    }
    return TRUE;
}
gboolean sense_set_profile(const char *profile, GError **error) {
    g_autofree char *v = read_text(CHOICES);
    g_auto(GStrv) tokens = g_strsplit_set(v ? v : "", " \t\n", -1);
    if (!profile || !*profile || !g_strv_contains((const gchar *const *)tokens, profile)) {
        g_set_error_literal(error,G_FILE_ERROR,G_FILE_ERROR_INVAL,"Unsupported thermal profile.");
        return FALSE;
    }
    g_autofree char *input = g_strconcat(profile,"\n",NULL);
    if (!write_value(PROFILE,input,error)) return FALSE;
    g_autofree char *actual = read_text(PROFILE);
    if (g_strcmp0(actual,profile)) {
        g_set_error_literal(error,G_FILE_ERROR,G_FILE_ERROR_FAILED,"Profile was not confirmed.");
        return FALSE;
    }
    return TRUE;
}
static gboolean allowed_option(const char *name) {
    return name && (!strcmp(name,"battery_limiter") || !strcmp(name,"backlight_timeout") ||
        !strcmp(name,"usb_charging") || !strcmp(name,"boot_animation_sound") || !strcmp(name,"lcd_override"));
}
int sense_get_option(const char *name) {
    if (!allowed_option(name)) return -1;
    g_autofree char *p=attribute(name);
    return p ? number(p) : -1;
}
gboolean sense_option_writable(const char *name) {
    if (!allowed_option(name)) return FALSE;
    g_autofree char *p=attribute(name);
    return writable(p);
}
gboolean sense_set_option(const char *name,int value,GError **error) {
    if (!allowed_option(name) || (!strcmp(name,"usb_charging") ?
        !(value==0 || value==10 || value==20 || value==30) : !(value==0 || value==1))) {
        g_set_error_literal(error,G_FILE_ERROR,G_FILE_ERROR_INVAL,"Invalid setting.");
        return FALSE;
    }
    g_autofree char *p=attribute(name);
    g_autofree char *v=g_strdup_printf("%d\n",value);
    if (!write_value(p,v,error)) return FALSE;
    if (sense_get_option(name)!=value) {
        g_set_error_literal(error,G_FILE_ERROR,G_FILE_ERROR_FAILED,"Setting was not confirmed.");
        return FALSE;
    }
    return TRUE;
}
static void cpu_load(SenseBackend *b, SenseSample *s) {
    g_autofree char *v=read_text("/proc/stat");
    unsigned long long u,n,sy,id,wa,irq,soft,st;
    if (!v || sscanf(v,"cpu %llu %llu %llu %llu %llu %llu %llu %llu",&u,&n,&sy,&id,&wa,&irq,&soft,&st)!=8) return;
    guint64 idle=id+wa, total=u+n+sy+idle+irq+soft+st;
    if (b->have_cpu && total>b->total && idle>=b->idle && idle-b->idle<=total-b->total)
        s->load[0]=(int)(100.0*(1.0-(double)(idle-b->idle)/(double)(total-b->total)));
    b->total=total; b->idle=idle; b->have_cpu=TRUE;
}
static void hwmon(SenseSample *s) {
    GDir *dir=g_dir_open("/sys/class/hwmon",0,NULL);
    if (!dir) return;
    int fallback=-1;
    const char *entry;
    while ((entry=g_dir_read_name(dir))) {
        g_autofree char *p=g_build_filename("/sys/class/hwmon",entry,NULL);
        g_autofree char *np=g_build_filename(p,"name",NULL);
        g_autofree char *name=read_text(np);
        if (!name) continue;
        if (!strcmp(name,"acer")) {
            s->rpm[0]=in_dir(p,"fan1_input"); s->rpm[1]=in_dir(p,"fan2_input");
            for (int i=0;i<2;i++) {
                int t=in_dir(p,i?"temp2_input":"temp1_input");
                if (t>=0 && t<=150000) s->temp[i]=t/1000;
            }
        } else if (!strcmp(name,"coretemp") || !strcmp(name,"k10temp")) {
            for (int i=1;i<=64;i++) {
                g_autofree char *lf=g_strdup_printf("temp%d_label",i);
                g_autofree char *lp=g_build_filename(p,lf,NULL);
                g_autofree char *label=read_text(lp);
                if (label && (g_str_has_prefix(label,"Package id") || !strcmp(label,"Tctl"))) {
                    g_autofree char *f=g_strdup_printf("temp%d_input",i);
                    int t=in_dir(p,f);
                    if (t>=0 && t<=150000) fallback=MAX(fallback,t/1000);
                }
            }
        }
    }
    g_dir_close(dir);
    if (s->temp[0]<0) s->temp[0]=fallback;
}
static void power(SenseSample *s) {
    GDir *dir=g_dir_open("/sys/class/power_supply",0,NULL);
    if (!dir) return;
    const char *entry;
    while ((entry=g_dir_read_name(dir))) {
        g_autofree char *p=g_build_filename("/sys/class/power_supply",entry,NULL);
        g_autofree char *tp=g_build_filename(p,"type",NULL);
        g_autofree char *t=read_text(tp);
        if (!t) continue;
        if (!strcmp(t,"Mains") || !strcmp(t,"USB_C")) {
            int n=in_dir(p,"online"); if (n==0 || n==1) s->ac=MAX(s->ac,n);
        } else if (!strcmp(t,"Battery")) {
            int n=in_dir(p,"capacity"); if(n>=0 && n<=100) s->battery=n;
        }
    }
    g_dir_close(dir);
}
/* NVML is opt-in because opening a sleeping dGPU can wake it. No hard dependency. */
typedef int (*NvInit)(void);
typedef int (*NvHandle)(unsigned int,void **);
typedef int (*NvTemp)(void *,unsigned int,unsigned int *);
typedef struct { unsigned int gpu,memory; } NvUtil;
typedef int (*NvLoad)(void *,NvUtil *);
static void nvidia(SenseBackend *b,SenseSample *s) {
    if (!b->nvdevice) return;
    NvTemp temp=NULL; NvLoad load=NULL;
    void *sym=dlsym(b->nvlib,"nvmlDeviceGetTemperature"); memcpy(&temp,&sym,sizeof(temp));
    sym=dlsym(b->nvlib,"nvmlDeviceGetUtilizationRates"); memcpy(&load,&sym,sizeof(load));
    unsigned int t; NvUtil u;
    if (temp && temp(b->nvdevice,0,&t)==0 && t<=150) s->temp[1]=(int)t;
    if (load && load(b->nvdevice,&u)==0 && u.gpu<=100) s->load[1]=(int)u.gpu;
}
void sense_init(SenseBackend *b,gboolean enable) {
    *b=(SenseBackend){0}; b->nvidia=enable;
    if (!enable) return;
    b->nvlib=dlopen("libnvidia-ml.so.1",RTLD_LAZY|RTLD_LOCAL);
    if (!b->nvlib) return;
    NvInit init=NULL; NvHandle handle=NULL;
    void *sym=dlsym(b->nvlib,"nvmlInit_v2"); memcpy(&init,&sym,sizeof(init));
    sym=dlsym(b->nvlib,"nvmlDeviceGetHandleByIndex_v2"); memcpy(&handle,&sym,sizeof(handle));
    if (init && init()==0) {
        b->nv_initialized=TRUE;
        if (handle && handle(0,&b->nvdevice)!=0) b->nvdevice=NULL;
    }
}
void sense_close(SenseBackend *b) {
    if (b->nvlib) {
        NvInit shutdown=NULL;
        void *sym=dlsym(b->nvlib,"nvmlShutdown"); memcpy(&shutdown,&sym,sizeof(shutdown));
        if (b->nv_initialized && shutdown) shutdown();
        dlclose(b->nvlib);
    }
    *b=(SenseBackend){0};
}
void sense_read(SenseBackend *b,SenseSample *s) {
    *s=(SenseSample){.rpm={-1,-1},.fan={-1,-1},.temp={-1,-1},.load={-1,-1},.ac=-1,.battery=-1};
    s->driver=g_file_test(BASE "/nitro_sense",G_FILE_TEST_IS_DIR) || g_file_test(BASE "/predator_sense",G_FILE_TEST_IS_DIR);
    g_autofree char *p=attribute("fan_speed");
    g_autofree char *fans=p?read_text(p):NULL;
    sense_parse_fans(fans,&s->fan[0],&s->fan[1]);
    s->fan_writable=writable(p);
    s->profile_writable=writable(PROFILE);
    g_autofree char *v=read_text(PROFILE), *c=read_text(CHOICES), *m=read_text("/sys/class/dmi/id/product_name");
    g_strlcpy(s->profile,v?v:"",sizeof(s->profile));
    g_strlcpy(s->choices,c?c:"",sizeof(s->choices));
    g_strlcpy(s->model,m?m:"Unknown model",sizeof(s->model));
    cpu_load(b,s); hwmon(s); power(s); nvidia(b,s);
}
