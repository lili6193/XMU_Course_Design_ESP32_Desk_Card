#include "wifi_manager.h"
#include "ntp_manager.h"
#include <Arduino.h>
#include <WiFi.h>
#include "model.h"
#include "wifi_config.h"
#include "xiaozhi_manager.h"


static bool wifiEnable=false;

void wifiInit()
{
    WiFi.mode(WIFI_STA);
    Serial.println("WIFI INIT OK");
}


bool wifiConnect()
{
    Serial.println();
    Serial.println("WIFI CONNECTING");
    Serial.print("SSID:");
    Serial.println(WIFI_SSID);

    WiFi.begin(WIFI_SSID,WIFI_PASSWORD);

    int count=0;
    while(WiFi.status()!=WL_CONNECTED)
    {
        delay(500);
        Serial.print(".");
        count++;
        if(count>20)
        {
            Serial.println("WIFI TIMEOUT");
            ui.wifiConnected=false;
            return false;
        }
    }


    Serial.println();
    Serial.println("WIFI CONNECTED");
    Serial.print("IP:");
    Serial.println(WiFi.localIP());




    wifiEnable=true;
    ui.wifiConnected=true;
    
    ntpInit();
    delay(6000);
    ntpSync();
    Serial.println("START XIAOZHI CLOUD");
    xiaozhiConnectAsync();
    return true;

}





void wifiDisconnect()
{


    WiFi.disconnect(
        true
    );


    wifiEnable=false;


    ui.wifiConnected=false;



    Serial.println(
        "WIFI DISCONNECT"
    );


}





void wifiToggle()
{


    if(
        wifiEnable
    )
    {

        wifiDisconnect();

    }
    else
    {

        wifiConnect();

    }


}





bool wifiIsConnected()
{


    return
    WiFi.status()==WL_CONNECTED;


}