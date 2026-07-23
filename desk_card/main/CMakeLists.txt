idf_component_register(
    SRCS
        "main.cpp"
        "display/display.cpp"
        "ui/ui.cpp"
        "model/model.cpp"
        "input/input.cpp"
        "wifi_manager/wifi_manager.cpp"
        "ntp_manager/ntp_manager.cpp"
        "http_manager/http_manager.cpp"
        "http_data/user_data.cpp"
        "battery_manager/battery_manager.cpp"
        "audio_manager/audio_manager.cpp"
        "xiaozhi_manager/xiaozhi_button.cpp"
        "xiaozhi_manager/xiaozhi_manager.cpp"
        "xiaozhi_manager/xiaozhi_audio.cpp"

    INCLUDE_DIRS
        "."
        "display"
        "ui"
        "model"
        "input"
        "wifi_manager"
        "config"
        "ntp_manager"
        "http_manager"
        "http_data"
        "battery_manager"
        "audio_manager"
        "xiaozhi_manager"

    REQUIRES
        esp_adc
        esp_driver_gpio
        esp_driver_spi
        esp_driver_i2s

        esp_wifi
        esp_netif
        nvs_flash
        esp-tls
        mbedtls

        GxEPD2
        Adafruit_GFX
        Adafruit_BusIO
        U8g2_for_Adafruit_GFX
        esp_xiaozhi
        esp_audio_codec

    PRIV_REQUIRES
        espressif__arduino-esp32
        ArduinoJson
)