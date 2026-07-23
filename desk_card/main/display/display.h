#ifndef DISPLAY_H
#define DISPLAY_H


#include <GxEPD2_3C.h>


// 提供外部访问

extern GxEPD2_3C<
    GxEPD2_420c_GDEY042Z98,
    GxEPD2_420c_GDEY042Z98::HEIGHT
> display;



// 初始化屏幕

void displayInit();



// 开始刷新

void displayRefresh();



#endif