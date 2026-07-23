idf_component_register(

    SRCS
        "src/GxEPD2_EPD.cpp"
        "src/gdey3c/GxEPD2_420c_GDEY042Z98.cpp"

    INCLUDE_DIRS
        "src"

    REQUIRES
        Adafruit_GFX
        Adafruit_BusIO
        espressif__arduino-esp32
)