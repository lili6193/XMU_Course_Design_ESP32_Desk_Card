#ifndef MODEL_H
#define MODEL_H


#include <Arduino.h>

struct Course
{
    int week;

    String startTime;

    String endTime;

    String name;

    String building;

    String room;
};

struct DisplayModel
{


    //=================
    // 状态栏
    //=================

    String pageTitle;

    String time;

    bool wifiConnected;

    int battery;



    // 当前页面

    int page;



    //=================
    // 电子桌牌
    //=================

    String name;

    String organization;



    //=================
    // 课程表
    //=================
    String todayWeek;
    int weekNumber;
    Course courses[20];
    int courseCount;



    //=================
    // 电子日历
    //=================

    String date;

    String week;


    String weather;

    String temperature;


    String schedule[5];
    bool scheduleDone[5];
    int scheduleCount;

    bool bitmapReady;

    int bitmapWidth;

    int bitmapHeight;

    const uint8_t* bitmapData;


};



extern DisplayModel ui;

// bitmap状态



#endif