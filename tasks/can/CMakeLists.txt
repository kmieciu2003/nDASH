idf_component_register(SRCS "can_task.c"
                    INCLUDE_DIRS "."
                    REQUIRES freertos esp_driver_twai esp_driver_gpio esp_timer board config signals vag)

# NDASH_SOURCE build option (top-level CMakeLists.txt).
if(NDASH_SOURCE STREQUAL "R32")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE NDASH_SOURCE_R32=1)
endif()
