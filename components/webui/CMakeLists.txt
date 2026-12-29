idf_component_register(
    SRCS "webui.c"
    INCLUDE_DIRS "include"
    EMBED_FILES "www/index.html" "www/style.css" "www/app.js"
    REQUIRES chimera_core chimera_settings mod_scan mod_ble_scan mod_deauth mod_beacon mod_evilportal mod_monitor mod_ble_spam radio_core sysmon
    PRIV_REQUIRES esp_http_server esp_wifi esp_hw_support
)