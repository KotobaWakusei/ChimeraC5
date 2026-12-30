idf_component_register(
    SRCS "chimera_main.c"
    REQUIRES chimera_core chimera_buttons mod_scan mod_ble_scan mod_deauth mod_beacon mod_evilportal mod_probeflood mod_authflood mod_monitor mod_ble_spam mod_ble_extra mod_spectrum webui nvs_flash sysmon
)
