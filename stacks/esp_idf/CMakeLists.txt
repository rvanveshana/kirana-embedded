# ESP-IDF CMake component template linking a KiranaLang static library (libkirana_app.a)
# with dead-code stripping so unused Wi-Fi/BLE/FreeRTOS symbols take 0 bytes.
idf_component_register(
    SRCS "kirana_espidf_bridge.c"
    INCLUDE_DIRS "../../hal/include"
    REQUIRES driver esp_wifi bt nvs_flash freertos
)

add_prebuilt_library(kirana_app "${CMAKE_CURRENT_LIST_DIR}/libkirana_app.a")
target_link_libraries(${COMPONENT_LIB} PRIVATE kirana_app)
