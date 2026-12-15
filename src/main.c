#include <gtk/gtk.h>
#include <math.h>
#include <string.h>
#include <unistd.h>
#include "backend.h"

#define HISTORY 120
#define PI 3.141592653589793
typedef struct {
    SenseBackend backend;
    SenseSample sample;
    GtkWidget *window, *status, *model, *power, *message;
    GtkWidget *gauge[2], *chart[2], *metric[2], *range[2];
    GtkWidget *mode[3], *sliders[2], *apply_fans, *profile, *apply_profile;
    GtkStringList *profiles;
    char choices[256];
    int temps[2][HISTORY], loads[2][HISTORY];
    unsigned head, count, timer;
    gboolean nvidia;
} App;
typedef struct { App *app; int index; } DrawData;
static const char css[] =
"window.sense {background:#121214;color:#e8e8eb;}"
".brand {font-size:25px;font-weight:800;letter-spacing:5px;color:#e7e7ea;}"
".subtle {color:#a4a4aa;font-size:12px;}"
".panel {background:#1a1a1d;border:1px solid #434347;border-radius:5px;padding:12px;}"
".section {background:linear-gradient(to right,#39393e,#242427);border-left:3px solid #e23a42;padding:7px 12px;font-weight:700;font-size:13px;color:#ebebee;}"
"button {border-radius:4px;min-height:28px;}"
"button.mode {background:#222225;border:1px solid #36363a;color:#c4c4c9;padding:7px 12px;}"
"button.mode:checked {background:#352023;border-color:#d63d44;color:#ff666b;}"
"button.action {background:#a72930;color:white;border:1px solid #ce3b43;}"
"button:disabled {opacity:0.48;}"
".device {font-size:13px;font-weight:bold;color:#d6d6da;}"
".metric {font-size:15px;font-weight:bold;color:#f35b60;}"
".message {font-size:12px;color:#e6a45d;}"
"scale trough highlight {background:#d63a42;}";

static GtkWidget *label(const char *v,const char *klass) {
    GtkWidget *w=gtk_label_new(v);
    if(klass) gtk_widget_add_css_class(w,klass);
    gtk_label_set_xalign(GTK_LABEL(w),0);
    return w;
}
static GtkWidget *box(GtkOrientation o,int spacing) { return gtk_box_new(o,spacing); }
static void add(GtkWidget *b,GtkWidget *w) { gtk_box_append(GTK_BOX(b),w); }
static GtkWidget *panel(const char *title) {
    GtkWidget *b=box(GTK_ORIENTATION_VERTICAL,10);
    gtk_widget_add_css_class(b,"panel");
    add(b,label(title,"section"));
    return b;
}
static GtkWidget *button(const char *title,const char *klass) {
    GtkWidget *w=gtk_button_new_with_label(title);
    if(klass) gtk_widget_add_css_class(w,klass);
    return w;
}
static void msg(App *a,const char *v) { gtk_label_set_text(GTK_LABEL(a->message),v); }
static void result(App *a,gboolean ok,GError *error) {
    msg(a,ok?"Setting confirmed by driver.":error?error->message:"Operation failed.");
    g_clear_error(&error);
}
static void text_at(cairo_t *cr,double x,double y,const char *s,double size,double r,double g,double b,gboolean bold) {
    cairo_set_source_rgb(cr,r,g,b);
    cairo_select_font_face(cr,"Sans",CAIRO_FONT_SLANT_NORMAL,bold?CAIRO_FONT_WEIGHT_BOLD:CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr,size);
    cairo_text_extents_t e; cairo_text_extents(cr,s,&e);
    cairo_move_to(cr,x-e.width/2-e.x_bearing,y-e.height/2-e.y_bearing);
    cairo_show_text(cr,s);
}
static void gauge_draw(GtkDrawingArea *area,cairo_t *cr,int w,int h,gpointer data) {
    (void)area;
    DrawData *d=data; App *a=d->app; int i=d->index;
    double scale=MIN(w/190.0,h/170.0);
    cairo_translate(cr,w/2.0,h/2.0);
    cairo_scale(cr,scale,scale);
    int rpm=a->sample.rpm[i], pct=a->sample.fan[i];
    cairo_set_source_rgb(cr,.075,.075,.085); cairo_arc(cr,0,0,65,0,2*PI); cairo_fill(cr);
    for(int j=0;j<32;j++) {
        cairo_save(cr); cairo_rotate(cr,j*2*PI/32);
        gboolean hot=pct>0 && j*100<32*pct;
        cairo_set_source_rgb(cr,hot?.82:.37,hot?.16:.37,hot?.20:.40);
        cairo_set_line_width(cr,2.5); cairo_set_line_cap(cr,CAIRO_LINE_CAP_ROUND);
        cairo_move_to(cr,0,-57); cairo_curve_to(cr,6,-65,15,-69,18,-78);
        cairo_stroke(cr); cairo_restore(cr);
    }
    cairo_set_source_rgb(cr,.12,.12,.14); cairo_arc(cr,0,0,52,0,2*PI); cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr,.54,.15,.18); cairo_set_line_width(cr,2); cairo_stroke(cr);
    char buf[32]; if(rpm>=0) g_snprintf(buf,sizeof(buf),"%d",rpm); else g_strlcpy(buf,"—",sizeof(buf));
    text_at(cr,0,-5,buf,29,.96,.96,.97,TRUE);
    text_at(cr,0,19,"RPM",10,.65,.65,.68,FALSE);
}
static void chart_draw(GtkDrawingArea *area,cairo_t *cr,int w,int h,gpointer data) {
    (void)area;
    DrawData *d=data; App *a=d->app; int i=d->index;
    double x0=1,y0=1,cw=MAX(1,w-2),ch=MAX(1,h-2);
    cairo_set_source_rgb(cr,.055,.055,.065); cairo_paint(cr);
    cairo_set_line_width(cr,1); cairo_set_source_rgb(cr,.16,.13,.15);
    for(int j=0;j<=12;j++){double x=x0+cw*j/12;cairo_move_to(cr,x,y0);cairo_line_to(cr,x,y0+ch);}
    for(int j=0;j<=4;j++){double y=y0+ch*j/4;cairo_move_to(cr,x0,y);cairo_line_to(cr,x0+cw,y);}
    cairo_stroke(cr);
    for(int series=0;series<2;series++) {
        int *values=series?a->loads[i]:a->temps[i];
        cairo_set_source_rgb(cr,series?.94:.94,series?.62:.22,series?.27:.27);
        cairo_set_line_width(cr,1.6);
        gboolean started=FALSE;
        for(unsigned j=0;j<a->count;j++) {
            unsigned idx=(a->head+HISTORY-a->count+j)%HISTORY;
            int val=values[idx]; if(val<0){started=FALSE;continue;}
            double x=x0+cw*(HISTORY-a->count+j)/(HISTORY-1);
            double y=y0+ch*(1.0-CLAMP(val,0,series?100:120)/(series?100.0:120.0));
            if(started)cairo_line_to(cr,x,y);else cairo_move_to(cr,x,y);
            started=TRUE;
            if(j+1==a->count){cairo_stroke(cr);cairo_arc(cr,x,y,1.5,0,2*PI);cairo_fill(cr);}
        }
        cairo_stroke(cr);
    }
}
static GtkWidget *drawing(App *a,int i,gboolean gauge) {
    GtkWidget *w=gtk_drawing_area_new();
    DrawData *d=g_new(DrawData,1);*d=(DrawData){a,i};
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(w),gauge?gauge_draw:chart_draw,d,g_free);
    gtk_drawing_area_set_content_width(GTK_DRAWING_AREA(w),gauge?190:320);
    gtk_drawing_area_set_content_height(GTK_DRAWING_AREA(w),gauge?170:80);
    gtk_widget_set_hexpand(w,TRUE);
    gtk_widget_set_tooltip_text(w,gauge?"Actual RPM from Acer hwmon":"Last 120 samples; red: temperature (0–120°C), amber: utilization (0–100%)");
    return w;
}
static void sync_profiles(App *a) {
    SenseSample *s=&a->sample;
    if(strcmp(a->choices,s->choices)) {
        g_strlcpy(a->choices,s->choices,sizeof(a->choices));
        guint n=g_list_model_get_n_items(G_LIST_MODEL(a->profiles));
        gtk_string_list_splice(a->profiles,0,n,NULL);
        g_auto(GStrv) tokens=g_strsplit_set(s->choices," \t\n",-1);
        for(int i=0;tokens[i];i++) if(*tokens[i]) gtk_string_list_append(a->profiles,tokens[i]);
        for(guint i=0;i<g_list_model_get_n_items(G_LIST_MODEL(a->profiles));i++)
            if(!g_strcmp0(gtk_string_list_get_string(a->profiles,i),s->profile)) gtk_drop_down_set_selected(GTK_DROP_DOWN(a->profile),i);
    }
    gtk_widget_set_sensitive(a->profile,s->profile_writable && *s->choices);
    gtk_widget_set_sensitive(a->apply_profile,s->profile_writable && *s->choices);
}
static gboolean refresh(gpointer data) {
    App *a=data;
    if(!gtk_widget_get_mapped(a->window)) return G_SOURCE_CONTINUE;
    sense_read(&a->backend,&a->sample);
    SenseSample *s=&a->sample;
    gtk_label_set_text(GTK_LABEL(a->model),s->model);
    gtk_label_set_text(GTK_LABEL(a->status),s->driver?(s->fan_writable?"DRIVER CONNECTED":"DRIVER CONNECTED · READ ONLY"):"LINUWU-SENSE NOT DETECTED");
    char b[192],bat[32];
    if(s->battery>=0)g_snprintf(bat,sizeof(bat),"%d%%",s->battery);else g_strlcpy(bat,"—",sizeof(bat));
    g_snprintf(b,sizeof(b),"%s · Battery %s · Active profile: %s",s->ac==1?"AC":s->ac==0?"Battery":"Power unknown",bat,*s->profile?s->profile:"—");
    gtk_label_set_text(GTK_LABEL(a->power),b);
    for(int i=0;i<2;i++) {
        a->temps[i][a->head]=s->temp[i]; a->loads[i][a->head]=s->load[i];
        gtk_widget_queue_draw(a->gauge[i]); gtk_widget_queue_draw(a->chart[i]);
        char t[24],l[24],f[24];
        if(s->temp[i]>=0)g_snprintf(t,sizeof(t),"%d°C",s->temp[i]);else g_strlcpy(t,"— °C",sizeof(t));
        if(s->load[i]>=0)g_snprintf(l,sizeof(l),"%d%%",s->load[i]);else g_strlcpy(l,"— %",sizeof(l));
        g_snprintf(b,sizeof(b),"%s  /  %s",t,l);gtk_label_set_text(GTK_LABEL(a->metric[i]),b);
        int lo=G_MAXINT,hi=-1;
        unsigned n=MIN(a->count+1,HISTORY);
        for(unsigned j=0;j<n;j++){int v=a->temps[i][(a->head+HISTORY-j)%HISTORY];if(v>=0){lo=MIN(lo,v);hi=MAX(hi,v);}}
        if(hi>=0)g_snprintf(b,sizeof(b),"Min %d°C  ·  Max %d°C",lo,hi);else g_strlcpy(b,"Min —  ·  Max —",sizeof(b));
        gtk_label_set_text(GTK_LABEL(a->range[i]),b);
        if(s->fan[i]==0)g_strlcpy(f,"Auto",sizeof(f));else if(s->fan[i]>0)g_snprintf(f,sizeof(f),"%d%%",s->fan[i]);else g_strlcpy(f,"Unavailable",sizeof(f));
        gtk_widget_set_tooltip_text(a->sliders[i],f);
    }
    a->head=(a->head+1)%HISTORY; a->count=MIN(a->count+1,HISTORY);
    int active=s->fan[0]<0 || s->fan[1]<0?-1:s->fan[0]==0 && s->fan[1]==0?0:s->fan[0]==100 && s->fan[1]==100?1:2;
    for(int i=0;i<3;i++){
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->mode[i]),active==i);
        gtk_widget_set_sensitive(a->mode[i],s->fan_writable);
    }
    for(int i=0;i<2;i++)gtk_widget_set_sensitive(a->sliders[i],s->fan_writable);
    gtk_widget_set_sensitive(a->apply_fans,s->fan_writable);
    sync_profiles(a);
    return G_SOURCE_CONTINUE;
}
static void set_fans(App *a,int cpu,int gpu) {
    GError *e=NULL; gboolean ok=sense_set_fans(cpu,gpu,&e);result(a,ok,e);refresh(a);
}
static void auto_clicked(GtkButton *w,gpointer data){(void)w;set_fans(data,0,0);}
static void max_clicked(GtkButton *w,gpointer data){(void)w;set_fans(data,100,100);}
static void custom_clicked(GtkButton *w,gpointer data){
    (void)w;App *a=data;
    msg(a,"Set both custom speeds, then press Apply. No change has been made.");
}
static void apply_fans(GtkButton *w,gpointer data) {
    (void)w;App *a=data;
    set_fans(a,(int)gtk_range_get_value(GTK_RANGE(a->sliders[0])),(int)gtk_range_get_value(GTK_RANGE(a->sliders[1])));
}
static void apply_profile(GtkButton *w,gpointer data) {
    (void)w; App *a=data; guint i=gtk_drop_down_get_selected(GTK_DROP_DOWN(a->profile));
    if(i==GTK_INVALID_LIST_POSITION) return;
    GError *e=NULL; gboolean ok=sense_set_profile(gtk_string_list_get_string(a->profiles,i),&e);result(a,ok,e);refresh(a);
}
typedef struct {App *a;const char *name;GtkWidget *choice,*status;gboolean usb;} Setting;
static void option_clicked(GtkButton *w,gpointer data) {
    (void)w; Setting *s=data;
    guint i=gtk_drop_down_get_selected(GTK_DROP_DOWN(s->choice));if(i==GTK_INVALID_LIST_POSITION)return;
    GError *e=NULL;gboolean ok=sense_set_option(s->name,s->usb?(int)i*10:(int)i,&e);
    gtk_label_set_text(GTK_LABEL(s->status),ok?"Confirmed":e?e->message:"Failed");
    g_clear_error(&e);
}
static void settings(GtkButton *w,gpointer data) {
    (void)w; App *a=data;
    GtkWidget *win=gtk_window_new();
    gtk_widget_add_css_class(win,"sense");
    gtk_window_set_title(GTK_WINDOW(win),"OpenSense · Settings");
    gtk_window_set_transient_for(GTK_WINDOW(win),GTK_WINDOW(a->window));
    gtk_window_set_modal(GTK_WINDOW(win),TRUE);
    gtk_window_set_default_size(GTK_WINDOW(win),550,420);
    GtkWidget *root=box(GTK_ORIENTATION_VERTICAL,12);
    gtk_widget_set_margin_top(root,18);gtk_widget_set_margin_bottom(root,18);
    gtk_widget_set_margin_start(root,18);gtk_widget_set_margin_end(root,18);
    gtk_window_set_child(GTK_WINDOW(win),root);
    add(root,label("HARDWARE SETTINGS","section"));
    const char *names[]={"battery_limiter","backlight_timeout","usb_charging","boot_animation_sound","lcd_override"};
    const char *titles[]={"Battery limit (80%)","Keyboard light timeout","USB charging cutoff","Boot animation sound","LCD override"};
    for(int i=0;i<5;i++){
        GtkWidget *row=box(GTK_ORIENTATION_HORIZONTAL,8),*title=label(titles[i],NULL);
        gtk_widget_set_hexpand(title,TRUE);add(row,title);
        int value=sense_get_option(names[i]);
        if(value<0){add(row,label("Unavailable","subtle"));add(root,row);continue;}
        const char *toggle[]={"Off","On",NULL},*usb[]={"Off","10%","20%","30%",NULL};
        GtkWidget *choice=gtk_drop_down_new_from_strings(i==2?usb:toggle);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(choice),i==2?(guint)value/10:(guint)value);
        GtkWidget *apply=button("Apply","action");add(row,choice);add(row,apply);add(root,row);
        GtkWidget *status=label(sense_option_writable(names[i])?"":"Read only","subtle");gtk_label_set_wrap(GTK_LABEL(status),TRUE);add(root,status);
        Setting *s=g_new(Setting,1);*s=(Setting){a,names[i],choice,status,i==2};
        g_object_set_data_full(G_OBJECT(apply),"setting",s,g_free);
        g_signal_connect(apply,"clicked",G_CALLBACK(option_clicked),s);
        gtk_widget_set_sensitive(choice,sense_option_writable(names[i]));gtk_widget_set_sensitive(apply,sense_option_writable(names[i]));
    }
    add(root,label(a->nvidia?"NVIDIA monitoring enabled (may wake GPU).":"NVIDIA monitoring disabled. Start with --nvidia to enable.","subtle"));
    gtk_window_present(GTK_WINDOW(win));
}
static GtkWidget *fan_panel(App *a) {
    GtkWidget *p=panel("FAN CONTROL"),*body=box(GTK_ORIENTATION_HORIZONTAL,18),*modes=box(GTK_ORIENTATION_VERTICAL,9);
    gtk_widget_set_size_request(modes,145,-1);
    const char *names[]={"Auto","Max","Custom"};
    GCallback callbacks[]={G_CALLBACK(auto_clicked),G_CALLBACK(max_clicked),G_CALLBACK(custom_clicked)};
    for(int i=0;i<3;i++){
        a->mode[i]=gtk_toggle_button_new_with_label(names[i]);gtk_widget_add_css_class(a->mode[i],"mode");
        g_signal_connect(a->mode[i],"clicked",callbacks[i],a);add(modes,a->mode[i]);
    }
    add(modes,label("Firmware control","subtle"));add(body,modes);
    for(int i=0;i<2;i++){
        GtkWidget *col=box(GTK_ORIENTATION_VERTICAL,4),*title=label(i?"GPU FAN":"CPU FAN","device");
        gtk_label_set_xalign(GTK_LABEL(title),.5);add(col,title);
        a->gauge[i]=drawing(a,i,TRUE);add(col,a->gauge[i]);
        a->sliders[i]=gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,50,100,1);
        gtk_scale_set_draw_value(GTK_SCALE(a->sliders[i]),TRUE);
        gtk_range_set_value(GTK_RANGE(a->sliders[i]),70);
        gtk_widget_set_tooltip_text(a->sliders[i],"Custom speed percent; apply explicitly");
        add(col,a->sliders[i]);gtk_widget_set_hexpand(col,TRUE);add(body,col);
    }
    add(p,body);
    GtkWidget *foot=box(GTK_ORIENTATION_HORIZONTAL,8),*hint=label("Custom range: 50–100% · Auto restores firmware control","subtle");
    gtk_widget_set_hexpand(hint,TRUE);add(foot,hint);
    a->apply_fans=button("Apply custom","action");g_signal_connect(a->apply_fans,"clicked",G_CALLBACK(apply_fans),a);add(foot,a->apply_fans);add(p,foot);
    return p;
}
static GtkWidget *power_panel(App *a) {
    GtkWidget *p=panel("POWER PLAN");
    gtk_widget_set_size_request(p,220,-1);
    a->power=label("Reading power state…","subtle");gtk_label_set_wrap(GTK_LABEL(a->power),TRUE);gtk_label_set_max_width_chars(GTK_LABEL(a->power),27);add(p,a->power);
    add(p,label("Thermal profile","device"));
    a->profiles=gtk_string_list_new(NULL);
    a->profile=gtk_drop_down_new(G_LIST_MODEL(a->profiles),NULL);add(p,a->profile);
    a->apply_profile=button("Apply profile","action");g_signal_connect(a->apply_profile,"clicked",G_CALLBACK(apply_profile),a);add(p,a->apply_profile);
    GtkWidget *hint=label("Available modes are determined by the firmware.","subtle");gtk_label_set_wrap(GTK_LABEL(hint),TRUE);gtk_label_set_max_width_chars(GTK_LABEL(hint),26);add(p,hint);
    return p;
}
static GtkWidget *monitor_panel(App *a) {
    GtkWidget *p=panel("MONITORING");gtk_widget_set_hexpand(p,TRUE);
    add(p,label("Temperature (°C)  /  Utilization (%) · Last 120 samples","subtle"));
    for(int i=0;i<2;i++){
        GtkWidget *head=box(GTK_ORIENTATION_HORIZONTAL,8),*name=label(i?"GPU":"CPU","device");
        gtk_widget_set_hexpand(name,TRUE);add(head,name);
        a->range[i]=label("Min —  ·  Max —","subtle");add(head,a->range[i]);add(p,head);
        GtkWidget *row=box(GTK_ORIENTATION_HORIZONTAL,12);
        a->chart[i]=drawing(a,i,FALSE);add(row,a->chart[i]);
        a->metric[i]=label("— °C / — %","metric");gtk_widget_set_size_request(a->metric[i],120,-1);add(row,a->metric[i]);add(p,row);
    }
    return p;
}
static gboolean close_window(GtkWindow *w,gpointer data){
    (void)w;App *a=data;if(a->timer){g_source_remove(a->timer);a->timer=0;}a->window=NULL;return FALSE;
}
static void activate(GtkApplication *application,gpointer data) {
    App *a=data;if(a->window){gtk_window_present(GTK_WINDOW(a->window));return;}
    GtkCssProvider *cssp=gtk_css_provider_new();
    gtk_css_provider_load_from_data(cssp,css,-1);
    gtk_style_context_add_provider_for_display(gdk_display_get_default(),GTK_STYLE_PROVIDER(cssp),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(cssp);
    a->window=gtk_application_window_new(application);
    gtk_window_set_title(GTK_WINDOW(a->window),"OpenSense");
    gtk_window_set_default_size(GTK_WINDOW(a->window),1000,640);
    gtk_widget_add_css_class(a->window,"sense");
    g_signal_connect(a->window,"close-request",G_CALLBACK(close_window),a);
    GtkWidget *scroll=gtk_scrolled_window_new();gtk_window_set_child(GTK_WINDOW(a->window),scroll);
    GtkWidget *root=box(GTK_ORIENTATION_VERTICAL,12);
    gtk_widget_set_margin_top(root,16);gtk_widget_set_margin_bottom(root,16);gtk_widget_set_margin_start(root,18);gtk_widget_set_margin_end(root,18);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),root);
    GtkWidget *header=box(GTK_ORIENTATION_HORIZONTAL,12),*brand=label("OPENSENSE","brand");
    gtk_widget_set_hexpand(brand,TRUE);add(header,brand);
    GtkWidget *gear=button("Settings",NULL);g_signal_connect(gear,"clicked",G_CALLBACK(settings),a);add(header,gear);add(root,header);
    GtkWidget *meta=box(GTK_ORIENTATION_HORIZONTAL,8);
    a->model=label("Detecting hardware…","subtle");gtk_widget_set_hexpand(a->model,TRUE);add(meta,a->model);
    a->status=label("Checking driver…","subtle");add(meta,a->status);add(root,meta);
    add(root,fan_panel(a));
    GtkWidget *lower=box(GTK_ORIENTATION_HORIZONTAL,12);add(lower,power_panel(a));add(lower,monitor_panel(a));add(root,lower);
    a->message=label("No hardware changes are made at startup.","message");gtk_label_set_wrap(GTK_LABEL(a->message),TRUE);add(root,a->message);
    add(root,label("Independent frontend for Linuwu-Sense · Linux","subtle"));
    a->choices[0]='\0';a->head=0;a->count=0;
    gtk_window_present(GTK_WINDOW(a->window));refresh(a);a->timer=g_timeout_add_seconds(1,refresh,a);
}
int main(int argc,char **argv) {
    if(geteuid()==0){g_printerr("Run OpenSense as a regular user, not root.\n");return 1;}
    App a={0};
    for(int i=1;i<argc;i++) if(!strcmp(argv[i],"--nvidia")){
        a.nvidia=TRUE;for(int j=i;j<argc;j++)argv[j]=argv[j+1];argc--;i--;
    }
    sense_init(&a.backend,a.nvidia);
    GtkApplication *app=gtk_application_new("io.github.enthonyaraujo.opensense",G_APPLICATION_DEFAULT_FLAGS);
    g_signal_connect(app,"activate",G_CALLBACK(activate),&a);
    int result_code=g_application_run(G_APPLICATION(app),argc,argv);
    if(a.timer)g_source_remove(a.timer);
    sense_close(&a.backend);g_object_unref(app);
    return result_code;
}
