#include "backend.h"
static void parse(void) {
    int a,b;
    g_assert_true(sense_parse_fans("50,100\n",&a,&b));
    g_assert_cmpint(a,==,50); g_assert_cmpint(b,==,100);
    g_assert_true(sense_parse_fans("0,0",&a,&b));
    g_assert_false(sense_parse_fans("50,",&a,&b));
    g_assert_false(sense_parse_fans("50,101",&a,&b));
    g_assert_false(sense_parse_fans("50,70x",&a,&b));
    g_assert_false(sense_parse_fans("-1,70",&a,&b));
}
static void policy(void) {
    g_assert_true(sense_valid_fan(0)); g_assert_true(sense_valid_fan(50));
    g_assert_true(sense_valid_fan(100)); g_assert_false(sense_valid_fan(49));
    g_assert_false(sense_valid_fan(101));
    GError *e=NULL;
    g_assert_false(sense_set_fans(1,100,&e)); g_assert_nonnull(e); g_clear_error(&e);
    g_assert_false(sense_set_option("battery_calibration",1,&e)); g_assert_nonnull(e); g_clear_error(&e);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    g_test_add_func("/sense/fans/parse",parse);
    g_test_add_func("/sense/fans/policy",policy);
    return g_test_run();
}
