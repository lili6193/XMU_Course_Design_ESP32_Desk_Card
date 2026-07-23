#ifndef NTP_MANAGER_H
#define NTP_MANAGER_H


// 初始化NTP及中国标准时间时区
void ntpInit();


// 等待网络时间同步，并更新UI
bool ntpSync();


// 使用系统当前时间更新UI
// 不会主动等待网络同步
void ntpUpdateUI();


// 当前是否至少成功同步过一次
bool ntpIsValid();


#endif