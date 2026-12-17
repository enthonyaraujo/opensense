# Compile the packaged implementation against a fake ACPI transport.
# Match symbols rather than line numbers. Missing functions fail the test build.
/^ #define ACER_WMID_.*GAMING_FAN_.*METHODID/p
/^ #define ACER_WMID_GET_GAMING_SYS_INFO_METHODID/p
/^ enum acer_wmi_predator_v4_sys_info_command {/,/^ };/p
/^ enum acer_wmi_predator_v4_sensor_id {/,/^};/p
/^ static acpi_status acer_fan_ack(/,/^ }$/p
/^ WMI_gaming_execute_u64(/i\
static acpi_status
/^ WMI_gaming_execute_u64(/,/^ }$/p
/^ static int cpu_fan_speed;/,/^ static bool fan_state_valid;/p
/^ static acpi_status acer_set_fan_speed(int cpu, int gpu)$/, /^ }$/p
/^ static const enum acer_wmi_predator_v4_sensor_id acer_wmi_temp_channel_to_sensor_id\[/,/^ static int acer_wmi_hwmon_read_string(/{
    /^ static int acer_wmi_hwmon_read_string(/!p
}
/^ static umode_t acer_wmi_hwmon_is_visible(/,/^ }$/p
