idf_build_get_property(target IDF_TARGET)

if("${CONFIG_EXAMPLE_IPV4}" STREQUAL y)
    set(tcp_client_ip tcp_client_v4.c)
else()
    set(tcp_client_ip tcp_client_v6.c)
endif()

idf_component_register(
        SRCS "i2s_driver.c" "main.c"
        "${tcp_client_ip}"
        "filesystem_manager.c"
        "i2c_manager.c"
        "aic3204_driver.c"
        "xu316_driver.c"
        "button_handler.c"
        "led_controller.c"
        "wav_decoder.c"
        "i2s_driver.c"
        "audio_playback.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES
        unity
        nvs_flash
        esp_netif
        driver
        spiffs
        led_strip
        protocol_examples_common
)
