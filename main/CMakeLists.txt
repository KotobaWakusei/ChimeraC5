idf_component_register(
    SRCS "chimera_main.c"
    REQUIRES chimera_core mod_scan mod_ble_scan mod_deauth mod_beacon mod_evilportal mod_monitor mod_ble_spam webui nvs_flash sysmon
)