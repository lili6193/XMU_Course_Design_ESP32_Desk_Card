#include "http_manager.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <WiFiClient.h>


#define SERVER_URL \
"http://10.174.216.254:5000/api/test"


void httpTest()
{


    WiFiClient client;

    HTTPClient http;
    
    
    http.begin(
        client,
        SERVER_URL
    );


    int code =
        http.GET();



    if(code>0)
    {

        String payload =
            http.getString();


        Serial.println(
            "HTTP OK"
        );


        Serial.println(
            payload
        );

    }
    else
    {

        Serial.println(
            "HTTP ERROR"
        );

    }


    http.end();

}