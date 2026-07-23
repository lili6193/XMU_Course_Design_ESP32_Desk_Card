#ifndef USER_DATA_H
#define USER_DATA_H


// 获取用户、天气、日程、课程
bool updateAllData();


// 下载 400×270 Bitmap
bool updateBitmapData();


// NTP + HTTP数据 + Bitmap统一同步
bool syncServerData();


#endif