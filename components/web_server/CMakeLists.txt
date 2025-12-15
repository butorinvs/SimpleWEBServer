idf_component_register(
    SRCS "web_server.c" "web_page.c" "favicon.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES freertos
    REQUIRES wifi_module esp_http_server
)
