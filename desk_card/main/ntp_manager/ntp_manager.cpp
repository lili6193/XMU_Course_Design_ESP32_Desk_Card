#include "ntp_manager.h"

#include <Arduino.h>
#include <time.h>

#include "model.h"


//==================================================
// NTP服务器
//==================================================

#define NTP_SERVER_1    "ntp.aliyun.com"
#define NTP_SERVER_2    "ntp1.aliyun.com"
#define NTP_SERVER_3    "pool.ntp.org"


//==================================================
// 中国标准时间
//
// POSIX时区字符串中的符号方向与常规UTC写法相反：
// CST-8 表示 UTC+8
//
// 中国不使用夏令时。
//==================================================

#define CHINA_TIME_ZONE "CST-8"


//==================================================
// 时间有效年份
//
// 用于防止系统时间仍停留在1970年时被写入UI。
//==================================================

#define MIN_VALID_YEAR  2024


//==================================================
// 模块状态
//==================================================

static bool timeValid =
    false;


static bool ntpInitialized =
    false;


//==================================================
// 星期文本
//==================================================

static const char* weekText[7] =
{
    "星期日",
    "星期一",
    "星期二",
    "星期三",
    "星期四",
    "星期五",
    "星期六"
};


//==================================================
// 强制应用中国时区
//
// 即使其他组件修改过TZ环境变量，
// 再次读取时间前也会恢复为UTC+8。
//==================================================

static void applyChinaTimeZone()
{
    setenv(
        "TZ",
        CHINA_TIME_ZONE,
        1
    );


    tzset();
}


//==================================================
// 检查时间结构是否有效
//==================================================

static bool isTimeInfoValid(
    const struct tm& timeInfo
)
{
    int year =
        timeInfo.tm_year +
        1900;


    return
        year >=
        MIN_VALID_YEAR;
}


//==================================================
// 将时间结构写入UI模型
//==================================================

static void updateUiFromTimeInfo(
    const struct tm& timeInfo
)
{
    //==================================================
    // 时间 HH:MM
    //==================================================

    char timeBuffer[6] =
        {0};


    strftime(
        timeBuffer,
        sizeof(timeBuffer),
        "%H:%M",
        &timeInfo
    );


    ui.time =
        String(
            timeBuffer
        );


    //==================================================
    // 日期 YYYY-MM-DD
    //==================================================

    char dateBuffer[11] =
        {0};


    strftime(
        dateBuffer,
        sizeof(dateBuffer),
        "%Y-%m-%d",
        &timeInfo
    );


    ui.date =
        String(
            dateBuffer
        );


    //==================================================
    // 星期
    //==================================================

    int weekIndex =
        timeInfo.tm_wday;


    if(
        weekIndex < 0 ||
        weekIndex > 6
    )
    {
        weekIndex =
            0;
    }


    ui.week =
        weekText[
            weekIndex
        ];


    ui.todayWeek =
        ui.week;


    /*
     * 课程数据采用：
     *
     * 周一 = 1
     * 周二 = 2
     * ...
     * 周六 = 6
     * 周日 = 7
     */
    if(timeInfo.tm_wday == 0)
    {
        ui.weekNumber =
            7;
    }
    else
    {
        ui.weekNumber =
            timeInfo.tm_wday;
    }
}


//==================================================
// 打印当前UI时间
//==================================================

static void printCurrentTime()
{
    Serial.print(
        "TIME:"
    );

    Serial.println(
        ui.time
    );


    Serial.print(
        "DATE:"
    );

    Serial.println(
        ui.date
    );


    Serial.print(
        "WEEK:"
    );

    Serial.println(
        ui.week
    );
}


//==================================================
// NTP初始化
//==================================================

void ntpInit()
{
    /*
     * 先明确设置时区。
     */
    applyChinaTimeZone();


    /*
     * 使用configTzTime，而不是数字偏移configTime。
     *
     * 这样所有localtime/getLocalTime调用都会按照
     * 中国标准时间UTC+8转换。
     */
    configTzTime(
        CHINA_TIME_ZONE,
        NTP_SERVER_1,
        NTP_SERVER_2,
        NTP_SERVER_3
    );


    /*
     * 再次应用时区，避免Arduino Core或其他组件
     * 在初始化过程中改变TZ环境变量。
     */
    applyChinaTimeZone();


    ntpInitialized =
        true;


    Serial.println(
        "NTP INIT OK"
    );


    Serial.print(
        "TIME ZONE:"
    );

    Serial.println(
        "UTC+8"
    );
}


//==================================================
// 同步网络时间
//==================================================

bool ntpSync()
{
    if(!ntpInitialized)
    {
        ntpInit();
    }


    Serial.println(
        "NTP SYNC..."
    );


    /*
     * 每次读取前重新应用UTC+8时区，
     * 防止其他网络组件覆盖TZ配置。
     */
    applyChinaTimeZone();


    struct tm timeInfo =
        {};


    /*
     * 最多等待10秒。
     *
     * 第一次联网时，5秒可能来不及完成DNS和NTP请求，
     * 因此这里调整为10秒。
     */
    if(
        !getLocalTime(
            &timeInfo,
            10000
        )
    )
    {
        Serial.println(
            "NTP FAILED"
        );


        timeValid =
            false;


        return false;
    }


    if(
        !isTimeInfoValid(
            timeInfo
        )
    )
    {
        Serial.println(
            "NTP FAILED: INVALID YEAR"
        );


        timeValid =
            false;


        return false;
    }


    /*
     * 直接使用本次成功获取的timeInfo更新UI，
     * 不再重复调用一次getLocalTime()。
     */
    updateUiFromTimeInfo(
        timeInfo
    );


    timeValid =
        true;


    printCurrentTime();


    Serial.println(
        "NTP SYNC OK"
    );


    return true;
}


//==================================================
// 使用系统时钟更新UI
//
// NTP成功同步后，ESP32系统时钟会自行运行。
// 因此后续刷新页面时不需要每次访问NTP服务器。
//==================================================

void ntpUpdateUI()
{
    if(!ntpInitialized)
    {
        return;
    }


    applyChinaTimeZone();


    struct tm timeInfo =
        {};


    if(
        !getLocalTime(
            &timeInfo,
            1000
        )
    )
    {
        return;
    }


    if(
        !isTimeInfoValid(
            timeInfo
        )
    )
    {
        return;
    }


    updateUiFromTimeInfo(
        timeInfo
    );


    timeValid =
        true;
}


//==================================================
// 判断时间是否有效
//==================================================

bool ntpIsValid()
{
    return timeValid;
}