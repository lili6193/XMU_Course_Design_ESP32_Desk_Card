#include "input.h"
#include "wifi_manager.h"
#include "http_manager.h"
#include "model.h"
#include "display.h"
#include <Arduino.h>
#include "user_data.h"
#include "ntp_manager.h"
#include <WiFi.h>
#include "battery_manager.h"

#define KEY_PAGE_PIN 0
#define KEY_FUNC_PIN 40

//============================
// IO0 页面按键
//============================
unsigned long lastPagePressTime = 0;


//============================
// IO40 功能按键
//============================
static bool funcLastState = HIGH;
static unsigned long funcPressTime = 0;
static bool funcPressed = false;
#define LONG_PRESS_TIME 2000


void inputInit()
{
    pinMode(KEY_PAGE_PIN,INPUT_PULLUP);
    pinMode(KEY_FUNC_PIN,INPUT_PULLUP);
    Serial.println("INPUT INIT OK");
}


void inputTask()
{
    //================================================
    // IO0 页面切换
    //================================================
    static bool pageLastState = HIGH;
    bool pageState =digitalRead(KEY_PAGE_PIN);

    if(pageLastState == HIGH && pageState == LOW){
        if(millis()-lastPagePressTime > 200){
            ui.page++;
            if(ui.page >=3){
                ui.page=0;
            }
            Serial.print("PAGE:");
            Serial.println(ui.page);
            
            displayRefresh();

            lastPagePressTime =millis();
        }
    }
    pageLastState =pageState;

    //================================================
    // IO40 功能键
    //================================================
    bool funcState =digitalRead(KEY_FUNC_PIN);
    //按下
    if(funcLastState==HIGH && funcState==LOW){
        funcPressTime =millis();
        funcPressed=true;

        Serial.println("FUNC KEY DOWN");
    }

    //松开
    if(funcLastState==LOW &&funcState==HIGH &&funcPressed)
    {
        unsigned long duration =millis()-funcPressTime;
        funcPressed=false;
        if( duration >= LONG_PRESS_TIME)
        {
            Serial.println("FUNC LONG");

            wifiToggle();
            // 后续接wifiToggle()
            displayRefresh();

        }else{
            Serial.println(
                "FUNC SHORT"
            );
            
            
            if(
                WiFi.status() ==
                WL_CONNECTED
            )
            {
                ntpSync();
            
                syncServerData();
            }
            else
            {
                Serial.println(
                    "REFRESH WITHOUT WIFI"
                );
            }
            
            // 无论有没有WiFi，都可以采样电池
            batteryUpdate();
            displayRefresh();
        }

    }



    funcLastState =
        funcState;



}