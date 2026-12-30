idf_component_register(
    SRCS "webui.c"
    INCLUDE_DIRS "include"
    EMBED_FILES "www/index.html" "www/style.css" "www/app.js" "www/chimera_ctl.py" "www/desktop_readme.txt"
    REQUIRES chimera_core chimera_settings mod_scan mod_ble_scan mod_deauth mod_beacon mod_evilportal mod_probeflood mod_authflood mod_monitor mod_ble_spam mod_ble_extra mod_spectrum radio_core sysmon
    PRIV_REQUIRES esp_http_server esp_wifi esp_hw_support
)