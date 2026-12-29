idf_component_register(
    SRCS "chimera_main.c"
    REQUIRES chimera_core mod_scan mod_ble_scan webui nvs_flash sysmon
)