idf_component_register(
    SRCS 
        "main.c" 
        "csi_manager.c" 
        "key_extraction.c" 
        "cascade.c" 
        "secure_messaging.c"
    INCLUDE_DIRS "."
    REQUIRES 
        nvs_flash 
        esp_wifi 
        esp_netif 
        esp_event 
        lwip 
        mbedtls
        freertos
)

# Disable unused function warnings for this component
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-unused-function -Wno-unused-variable)