#ifndef BATTERY_MANAGER_H
#define BATTERY_MANAGER_H


// 初始化ADC、电池采样控制GPIO
bool batteryInit();


// 执行一次完整采样，并更新 ui.battery
bool batteryUpdate();


// 是否至少成功采样过一次
bool batteryIsReady();


// 最近一次ADC原始值
int batteryGetRaw();


// 最近一次ADC引脚电压，单位mV
int batteryGetAdcVoltageMv();


// 最近一次还原后的电池电压，单位mV
int batteryGetVoltageMv();


// 最近一次电量百分比
int batteryGetPercent();


#endif