#ifndef UI_H
#define UI_H

#include <U8g2_for_Adafruit_GFX.h>

extern U8G2_FOR_ADAFRUIT_GFX u8g2;

void drawUI();
void drawStatusBar();
void drawDesk();
void drawCourse();
void drawCalendar();
void drawWifiIcon(int x,int y);
void drawBatteryIcon(int x,int y);
void updatePageTitle();


#endif