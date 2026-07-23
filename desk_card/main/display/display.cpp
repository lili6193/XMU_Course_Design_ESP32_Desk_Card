#include "display.h"


#include <Arduino.h>

#include <SPI.h>


#include "ui.h"



#define SPI_SCK     17
#define SPI_MOSI    18
#define SPI_MISO    -1


#define SPI_CS       9
#define SPI_DC       3
#define SPI_RST      8
#define SPI_BUSY    10



SPIClass hspi(HSPI);



GxEPD2_3C<
    GxEPD2_420c_GDEY042Z98,
    GxEPD2_420c_GDEY042Z98::HEIGHT
>
display(
    GxEPD2_420c_GDEY042Z98(
        SPI_CS,
        SPI_DC,
        SPI_RST,
        SPI_BUSY
    )
);



void displayInit()
{


    pinMode(
        SPI_CS,
        OUTPUT
    );


    pinMode(
        SPI_DC,
        OUTPUT
    );


    pinMode(
        SPI_RST,
        OUTPUT
    );


    pinMode(
        SPI_BUSY,
        INPUT
    );



    hspi.begin(
        SPI_SCK,
        SPI_MISO,
        SPI_MOSI,
        SPI_CS
    );



    display.epd2.selectSPI(
        hspi,
        SPISettings(
            4000000,
            MSBFIRST,
            SPI_MODE0
        )
    );



    display.init(
        115200
    );

    u8g2.begin(
        display
    );



    display.setRotation(0);


    display.setFullWindow();



    Serial.println(
        "EPAPER READY"
    );


}



void displayRefresh()
{


    display.firstPage();


    do
    {

        drawUI();


    }
    while(
        display.nextPage()
    );


}