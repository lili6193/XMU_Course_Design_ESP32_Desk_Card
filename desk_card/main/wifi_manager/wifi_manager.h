#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H


#include <Arduino.h>


void wifiInit();


bool wifiConnect();


void wifiDisconnect();


void wifiToggle();


bool wifiIsConnected();



#endif