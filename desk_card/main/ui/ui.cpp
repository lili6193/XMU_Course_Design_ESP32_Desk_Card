#include "ui.h"
#include "display.h"
#include "model.h"
#include <Arduino.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSans12pt7b.h>

U8G2_FOR_ADAFRUIT_GFX u8g2;

#define SCREEN_WIDTH        400
#define SCREEN_HEIGHT       300
#define STATUS_BAR_HEIGHT    30

namespace
{
//==================================================
// 天气类型
// Flask接口返回：sun / cloud / rain
// 同时兼容旧的中文测试数据
//==================================================
enum WeatherKind
{
    WEATHER_SUN,
    WEATHER_CLOUD,
    WEATHER_RAIN,
    WEATHER_UNKNOWN
};


WeatherKind getWeatherKind()
{
    if(
        ui.weather.equalsIgnoreCase("sun") ||
        ui.weather == "晴"
    )
    {
        return WEATHER_SUN;
    }

    if(
        ui.weather.equalsIgnoreCase("cloud") ||
        ui.weather == "多云" ||
        ui.weather == "阴"
    )
    {
        return WEATHER_CLOUD;
    }

    if(
        ui.weather.equalsIgnoreCase("rain") ||
        ui.weather == "雨"
    )
    {
        return WEATHER_RAIN;
    }

    return WEATHER_UNKNOWN;
}


String getWeatherText()
{
    switch(getWeatherKind())
    {
        case WEATHER_SUN:
            return "晴";

        case WEATHER_CLOUD:
            return "阴";

        case WEATHER_RAIN:
            return "雨";

        default:
            return "未知";
    }
}


//==================================================
// 时间解析
//==================================================
int parseTimeToMinutes(const String& value)
{
    if(
        value.length() < 5 ||
        value.charAt(2) != ':'
    )
    {
        return -1;
    }

    int hour = value.substring(0,2).toInt();
    int minute = value.substring(3,5).toInt();

    if(
        hour < 0 || hour > 23 ||
        minute < 0 || minute > 59
    )
    {
        return -1;
    }

    return hour * 60 + minute;
}


//==================================================
// UTF-8辅助
// 避免按字节截断中文造成方块或乱码
//==================================================
int utf8CharLength(uint8_t firstByte)
{
    if((firstByte & 0x80) == 0x00) return 1;
    if((firstByte & 0xE0) == 0xC0) return 2;
    if((firstByte & 0xF0) == 0xE0) return 3;
    if((firstByte & 0xF8) == 0xF0) return 4;

    return 1;
}


void removeLastUtf8Char(String& text)
{
    if(text.length() == 0)
    {
        return;
    }

    int index = text.length() - 1;

    while(
        index > 0 &&
        (static_cast<uint8_t>(text.charAt(index)) & 0xC0) == 0x80
    )
    {
        index--;
    }

    text.remove(index);
}


String fitUtf8Text(
    const String& text,
    int maxWidth,
    bool addEllipsis = true
)
{
    if(text.length() == 0)
    {
        return "";
    }

    if(
        u8g2.getUTF8Width(
            text.c_str()
        ) <= maxWidth
    )
    {
        return text;
    }

    String result;
    result.reserve(text.length());

    int byteIndex = 0;

    while(byteIndex < text.length())
    {
        int length = utf8CharLength(
            static_cast<uint8_t>(
                text.charAt(byteIndex)
            )
        );

        if(byteIndex + length > text.length())
        {
            length = 1;
        }

        String character = text.substring(
            byteIndex,
            byteIndex + length
        );

        String candidate = result + character;

        if(
            u8g2.getUTF8Width(
                candidate.c_str()
            ) > maxWidth
        )
        {
            break;
        }

        result += character;
        byteIndex += length;
    }

    if(addEllipsis)
    {
        const String dots = "...";

        while(
            result.length() > 0 &&
            u8g2.getUTF8Width(
                (result + dots).c_str()
            ) > maxWidth
        )
        {
            removeLastUtf8Char(result);
        }

        result += dots;
    }

    return result;
}


void splitUtf8TwoLines(
    const String& text,
    int maxWidth,
    String& line1,
    String& line2
)
{
    line1 = "";
    line2 = "";

    int byteIndex = 0;
    bool firstLineFinished = false;

    while(byteIndex < text.length())
    {
        int length = utf8CharLength(
            static_cast<uint8_t>(
                text.charAt(byteIndex)
            )
        );

        if(byteIndex + length > text.length())
        {
            length = 1;
        }

        String character = text.substring(
            byteIndex,
            byteIndex + length
        );

        if(!firstLineFinished)
        {
            String candidate = line1 + character;

            if(
                line1.length() > 0 &&
                u8g2.getUTF8Width(
                    candidate.c_str()
                ) > maxWidth
            )
            {
                firstLineFinished = true;
                continue;
            }

            line1 = candidate;
            byteIndex += length;
        }
        else
        {
            String candidate = line2 + character;

            if(
                line2.length() > 0 &&
                u8g2.getUTF8Width(
                    candidate.c_str()
                ) > maxWidth
            )
            {
                line2 = fitUtf8Text(
                    line2 + character,
                    maxWidth,
                    true
                );

                return;
            }

            line2 = candidate;
            byteIndex += length;
        }
    }
}


void drawCenteredU8g2Text(
    const String& text,
    int centerX,
    int baselineY
)
{
    int width = u8g2.getUTF8Width(
        text.c_str()
    );

    u8g2.setCursor(
        centerX - width / 2,
        baselineY
    );

    u8g2.print(text);
}


void drawCenteredAsciiText(
    const String& text,
    int centerX,
    int baselineY
)
{
    int16_t x1;
    int16_t y1;
    uint16_t width;
    uint16_t height;

    display.getTextBounds(
        text,
        0,
        baselineY,
        &x1,
        &y1,
        &width,
        &height
    );

    display.setCursor(
        centerX - static_cast<int>(width) / 2,
        baselineY
    );

    display.print(text);
}


//==================================================
// 天气图标
//==================================================
void drawSunnyIcon(int x,int y)
{
    // 中心太阳：红色核心 + 黑色双环
    display.fillCircle(x,y,6,GxEPD_RED);
    display.drawCircle(x,y,9,GxEPD_BLACK);
    display.drawCircle(x,y,10,GxEPD_BLACK);

    // 八方向光线
    display.drawLine(x,     y-15, x,     y-21, GxEPD_RED);
    display.drawLine(x,     y+15, x,     y+21, GxEPD_RED);
    display.drawLine(x-15,  y,    x-21,  y,    GxEPD_RED);
    display.drawLine(x+15,  y,    x+21,  y,    GxEPD_RED);

    display.drawLine(x-11,y-11,x-16,y-16,GxEPD_RED);
    display.drawLine(x+11,y-11,x+16,y-16,GxEPD_RED);
    display.drawLine(x-11,y+11,x-16,y+16,GxEPD_RED);
    display.drawLine(x+11,y+11,x+16,y+16,GxEPD_RED);
}


void drawCloudOutline(int x,int y)
{
    // 轻量的云朵轮廓，避免原来的大黑块
    display.drawCircle(x-10,y+2,7,GxEPD_BLACK);
    display.drawCircle(x,   y-4,10,GxEPD_BLACK);
    display.drawCircle(x+12,y+1,8,GxEPD_BLACK);

    // 白色遮挡内部交叉线
    display.fillRect(x-14,y+1,29,8,GxEPD_WHITE);

    // 云底和侧边重新勾勒
    display.drawLine(x-17,y+4,x-17,y+8,GxEPD_BLACK);
    display.drawLine(x-17,y+8,x+19,y+8,GxEPD_BLACK);
    display.drawLine(x+19,y+8,x+19,y+4,GxEPD_BLACK);
}


void drawCloudyIcon(int x,int y)
{
    // 后方的小太阳使“阴/多云”更易识别
    display.drawCircle(x-10,y-9,6,GxEPD_RED);
    display.drawLine(x-10,y-18,x-10,y-22,GxEPD_RED);
    display.drawLine(x-19,y-9,x-23,y-9,GxEPD_RED);
    display.drawLine(x-17,y-16,x-20,y-19,GxEPD_RED);

    drawCloudOutline(x+2,y+1);
}


void drawRainIcon(int x,int y)
{
    drawCloudOutline(x,y-3);

    // 雨滴使用红色斜线，增强三色屏层次
    display.drawLine(x-11,y+10,x-15,y+18,GxEPD_RED);
    display.drawLine(x-10,y+10,x-14,y+18,GxEPD_RED);

    display.drawLine(x,   y+10,x-4, y+18,GxEPD_RED);
    display.drawLine(x+1, y+10,x-3, y+18,GxEPD_RED);

    display.drawLine(x+11,y+10,x+7, y+18,GxEPD_RED);
    display.drawLine(x+12,y+10,x+8, y+18,GxEPD_RED);
}


void drawUnknownWeatherIcon(int x,int y)
{
    display.drawCircle(x,y,14,GxEPD_BLACK);
    display.setFont(&FreeSansBold12pt7b);
    display.setTextColor(GxEPD_RED);
    display.setCursor(x-4,y+7);
    display.print("?");
}


void drawTemperatureIconInternal(int x,int y)
{
    // 外轮廓
    display.drawRoundRect(
        x-4,
        y-17,
        9,
        28,
        4,
        GxEPD_BLACK
    );

    display.fillCircle(
        x,
        y+13,
        8,
        GxEPD_BLACK
    );

    display.fillCircle(
        x,
        y+13,
        5,
        GxEPD_RED
    );

    // 温度柱
    display.fillRect(
        x-1,
        y-8,
        3,
        21,
        GxEPD_RED
    );

    // 刻度
    display.drawLine(x+6,y-9,x+10,y-9,GxEPD_BLACK);
    display.drawLine(x+6,y-2,x+9, y-2,GxEPD_BLACK);
    display.drawLine(x+6,y+5,x+10,y+5,GxEPD_BLACK);
}


void drawCheckBox(
    int x,
    int y,
    bool checked
)
{
    if(checked)
    {
        display.fillRoundRect(
            x,
            y,
            13,
            13,
            2,
            GxEPD_BLACK
        );

        // 白色对勾
        display.drawLine(x+3,y+7,x+5,y+9,GxEPD_WHITE);
        display.drawLine(x+5,y+9,x+10,y+4,GxEPD_WHITE);
        display.drawLine(x+3,y+8,x+5,y+10,GxEPD_WHITE);
        display.drawLine(x+5,y+10,x+11,y+4,GxEPD_WHITE);
    }
    else
    {
        display.drawRoundRect(
            x,
            y,
            13,
            13,
            2,
            GxEPD_BLACK
        );
    }
}


} // namespace


//==================================================
// UI入口
//==================================================
void drawUI()
{
    display.fillScreen(GxEPD_WHITE);
    display.setTextColor(GxEPD_BLACK);
    display.setTextWrap(false);

    u8g2.setFontMode(1);
    u8g2.setForegroundColor(GxEPD_BLACK);
    u8g2.setBackgroundColor(GxEPD_WHITE);

    updatePageTitle();
    drawStatusBar();

    switch(ui.page)
    {
        case 0:
            drawDesk();
            break;

        case 1:
            drawCourse();
            break;

        case 2:
            drawCalendar();
            break;

        default:
            drawDesk();
            break;
    }
}


//==================================================
// 页面标题更新
//==================================================
void updatePageTitle()
{
    switch(ui.page)
    {
        case 0:
            ui.pageTitle = "电子桌牌";
            break;

        case 1:
            ui.pageTitle = "今日课程";
            break;

        case 2:
            ui.pageTitle = "电子日历";
            break;

        default:
            ui.pageTitle = "";
            break;
    }
}


//==================================================
// 状态栏
//==================================================
void drawStatusBar()
{
    // 状态栏下边界
    display.drawLine(
        0,
        STATUS_BAR_HEIGHT-1,
        SCREEN_WIDTH-1,
        STATUS_BAR_HEIGHT-1,
        GxEPD_BLACK
    );

    // 左侧页面标题
    u8g2.setFont(u8g2_font_wqy14_t_gb2312);
    u8g2.setForegroundColor(GxEPD_RED);
    u8g2.setCursor(6,20);
    u8g2.print(ui.pageTitle);

    // 中间时间
    display.setFont(&FreeSans9pt7b);
    display.setTextColor(GxEPD_BLACK);

    String timeText = ui.time.length() > 0
        ? ui.time
        : "--:--";

    drawCenteredAsciiText(
        timeText,
        205,
        20
    );

    // WiFi
    drawWifiIcon(306,3);

    // 电量数字
    display.setFont(&FreeSans9pt7b);
    display.setTextColor(
        ui.battery < 20
        ? GxEPD_RED
        : GxEPD_BLACK
    );
    display.setCursor(339,20);
    display.print(ui.battery);

    // 电池图标
    drawBatteryIcon(371,8);
}


//==================================================
// 电子桌牌页面
//==================================================
void drawDesk()
{
    if(
        !ui.bitmapReady ||
        ui.bitmapData == nullptr ||
        ui.bitmapWidth <= 0 ||
        ui.bitmapHeight <= 0
    )
    {
        // 空状态卡片
        display.drawRoundRect(
            70,
            95,
            260,
            105,
            12,
            GxEPD_BLACK
        );

        // 简洁的图片占位图标
        display.drawRoundRect(
            102,
            122,
            54,
            42,
            5,
            GxEPD_RED
        );
        display.fillCircle(116,135,4,GxEPD_RED);
        display.drawLine(108,157,124,143,GxEPD_RED);
        display.drawLine(124,143,136,152,GxEPD_RED);
        display.drawLine(136,152,150,139,GxEPD_RED);

        u8g2.setFont(u8g2_font_wqy14_t_gb2312);
        u8g2.setForegroundColor(GxEPD_BLACK);
        u8g2.setCursor(178,139);
        u8g2.print("暂无桌牌内容");

        display.setFont(&FreeSans9pt7b);
        display.setTextColor(GxEPD_BLACK);
        display.setCursor(178,164);
        display.print("Sync bitmap from server");

        return;
    }

    display.drawBitmap(
        0,
        STATUS_BAR_HEIGHT,
        ui.bitmapData,
        ui.bitmapWidth,
        ui.bitmapHeight,
        GxEPD_BLACK
    );
}

//============================
// HH:MM 转换为当天分钟数
// 转换失败返回 -1
//============================
int timeStringToMinutes(
    const String& timeText
)
{
    if(
        timeText.length() < 5 ||
        timeText.charAt(2) != ':'
    )
    {
        return -1;
    }

    int hour =
        timeText.substring(0,2).toInt();

    int minute =
        timeText.substring(3,5).toInt();

    if(
        hour < 0 ||
        hour > 23 ||
        minute < 0 ||
        minute > 59
    )
    {
        return -1;
    }

    return
        hour * 60 +
        minute;
}
//============================
// 判断课程状态
// 0：非当前课程
// 1：正在上课
//
// 支持：
// 08:00-09:40
// 22:00-00:00
// 23:00-01:30
//============================
int getCourseState(
    const Course& c
)
{
    int now =
        timeStringToMinutes(
            ui.time
        );

    int start =
        timeStringToMinutes(
            c.startTime
        );

    int end =
        timeStringToMinutes(
            c.endTime
        );

    // 时间尚未同步或课程时间无效
    if(
        now < 0 ||
        start < 0 ||
        end < 0
    )
    {
        return 0;
    }

    // 开始时间和结束时间完全相同
    // 视为无效课程，不当作全天课程
    if(start == end)
    {
        return 0;
    }

    //============================
    // 普通课程，不跨午夜
    // 例如 08:00-09:40
    //============================
    if(end > start)
    {
        if(
            now >= start &&
            now < end
        )
        {
            return 1;
        }

        return 0;
    }

    //============================
    // 跨午夜课程
    // 例如 22:00-00:00
    // 或 23:00-01:30
    //============================
    if(
        now >= start ||
        now < end
    )
    {
        return 1;
    }

    return 0;
}

//==================================================
// 获取今天课程数量
//==================================================
int getTodayCourseCount()
{
    int count = 0;

    for(int i=0;i<ui.courseCount;i++)
    {
        if(
            ui.courses[i].week ==
            ui.weekNumber
        )
        {
            count++;
        }
    }

    return count;
}


//==================================================
// 获取今日第index节课程
//==================================================
Course getTodayCourse(int index)
{
    int count = 0;

    for(int i=0;i<ui.courseCount;i++)
    {
        if(
            ui.courses[i].week ==
            ui.weekNumber
        )
        {
            if(count == index)
            {
                return ui.courses[i];
            }

            count++;
        }
    }

    Course emptyCourse;
    emptyCourse.week = 0;
    emptyCourse.startTime = "";
    emptyCourse.endTime = "";
    emptyCourse.name = "";
    emptyCourse.building = "";
    emptyCourse.room = "";

    return emptyCourse;
}


//============================
// 找今日下一节课程
// 返回的是“今日课程数组”中的索引
//============================
int getNextCourse()
{
    int now =
        timeStringToMinutes(
            ui.time
        );

    if(now < 0)
    {
        return -1;
    }

    int nextIndex = -1;
    int nearestStart = 24 * 60 + 1;

    int todayCount =
        getTodayCourseCount();

    for(
        int i=0;
        i<todayCount;
        i++
    )
    {
        Course c =
            getTodayCourse(i);

        int start =
            timeStringToMinutes(
                c.startTime
            );

        if(start < 0)
        {
            continue;
        }

        // 只寻找今天尚未开始的课程
        if(
            start > now &&
            start < nearestStart
        )
        {
            nearestStart = start;
            nextIndex = i;
        }
    }

    return nextIndex;
}
//==================================================
// 课程页面
//==================================================
void drawCourse()
{
    int todayCount = getTodayCourseCount();
    int nextCourse = getNextCourse();

    String weekText = ui.todayWeek.length() > 0
        ? ui.todayWeek
        : ui.week;

    if(weekText.length() == 0)
    {
        weekText = "星期--";
    }

    // 顶部星期标签
    display.drawRoundRect(
        16,
        40,
        82,
        25,
        6,
        GxEPD_RED
    );

    u8g2.setFont(u8g2_font_wqy14_t_gb2312);
    u8g2.setForegroundColor(GxEPD_RED);
    drawCenteredU8g2Text(
        weekText,
        57,
        58
    );

    // 页面主标题
    u8g2.setForegroundColor(GxEPD_BLACK);
    u8g2.setCursor(120,58);
    u8g2.print("课程表");

    // 今日课程数量
    display.setFont(&FreeSans9pt7b);
    display.setTextColor(GxEPD_BLACK);
    display.setCursor(310,58);
    display.print(todayCount);
    display.print(" courses");

    // 表头黑色条
    display.fillRoundRect(
        12,
        78,
        376,
        29,
        6,
        GxEPD_BLACK
    );

    u8g2.setForegroundColor(GxEPD_WHITE);
    u8g2.setCursor(22,99);
    u8g2.print("时间");

    u8g2.setCursor(135,99);
    u8g2.print("课程");

    u8g2.setCursor(260,99);
    u8g2.print("地点");

    if(todayCount == 0)
    {
        display.drawRoundRect(
            78,
            137,
            244,
            88,
            12,
            GxEPD_BLACK
        );

        // 小日历图标
        display.drawRoundRect(
            102,
            158,
            42,
            38,
            5,
            GxEPD_RED
        );
        display.fillRect(102,158,42,10,GxEPD_RED);
        display.drawLine(112,153,112,163,GxEPD_BLACK);
        display.drawLine(134,153,134,163,GxEPD_BLACK);

        u8g2.setForegroundColor(GxEPD_BLACK);
        u8g2.setCursor(170,174);
        u8g2.print("今日无课");

        display.setFont(&FreeSans9pt7b);
        display.setTextColor(GxEPD_BLACK);
        display.setCursor(170,199);
        display.print("No classes today");

        return;
    }

    const int maxRows = 5;
    int rowsToDraw = todayCount;

    if(rowsToDraw > maxRows)
    {
        rowsToDraw = maxRows;
    }

    const int firstBaselineY = 132;
    const int rowHeight = 34;

    for(int i=0;i<rowsToDraw;i++)
    {
        Course course = getTodayCourse(i);
        int state = getCourseState(course);
        int baselineY = firstBaselineY + i * rowHeight;
        int rowTop = baselineY - 20;

        bool current = state == 1;
        bool next = i == nextCourse;

        if(current)
        {
            display.fillRoundRect(
                12,
                rowTop,
                376,
                30,
                5,
                GxEPD_RED
            );
        }
        else if(next)
        {
            display.drawRoundRect(
                12,
                rowTop,
                376,
                30,
                5,
                GxEPD_RED
            );

            display.fillRoundRect(
                12,
                rowTop,
                5,
                30,
                2,
                GxEPD_RED
            );
        }
        else
        {
            display.drawLine(
                18,
                rowTop + 31,
                382,
                rowTop + 31,
                GxEPD_BLACK
            );
        }

        uint16_t textColor = current
            ? GxEPD_WHITE
            : GxEPD_BLACK;

        // 时间
        display.setFont(&FreeSans9pt7b);
        display.setTextColor(textColor);
        display.setCursor(22,baselineY);
        display.print(course.startTime);
        display.print("-");
        display.print(course.endTime);

        // 课程名称
        u8g2.setFont(u8g2_font_wqy14_t_gb2312);
        u8g2.setForegroundColor(textColor);
        u8g2.setCursor(135,baselineY);
        u8g2.print(
            fitUtf8Text(
                course.name,
                105,
                true
            )
        );

        // 楼栋
        u8g2.setCursor(255,baselineY);
        u8g2.print(
            fitUtf8Text(
                course.building,
                70,
                true
            )
        );

        // 教室编号
        display.setFont(&FreeSans9pt7b);
        display.setTextColor(textColor);
        display.setCursor(335,baselineY);
        display.print(course.room);
    }

    if(todayCount > maxRows)
    {
        display.setFont(&FreeSans9pt7b);
        display.setTextColor(GxEPD_RED);
        display.setCursor(315,294);
        display.print("+");
        display.print(todayCount - maxRows);
        display.print(" more");
    }
}


//==================================================
// 天气图标兼容原函数名
//==================================================
void drawSunny(int x,int y)
{
    drawSunnyIcon(x,y);
}


void drawCloudy(int x,int y)
{
    drawCloudyIcon(x,y);
}


void drawRain(int x,int y)
{
    drawRainIcon(x,y);
}


void drawTemperatureIcon(int x,int y)
{
    drawTemperatureIconInternal(x,y);
}


void drawWeatherIcon(int x,int y)
{
    switch(getWeatherKind())
    {
        case WEATHER_SUN:
            drawSunnyIcon(x,y);
            break;

        case WEATHER_CLOUD:
            drawCloudyIcon(x,y);
            break;

        case WEATHER_RAIN:
            drawRainIcon(x,y);
            break;

        default:
            drawUnknownWeatherIcon(x,y);
            break;
    }
}


//==================================================
// 获取未完成日程数量
//==================================================
int getRemainSchedule()
{
    int count = 0;

    for(int i=0;i<ui.scheduleCount;i++)
    {
        if(!ui.scheduleDone[i])
        {
            count++;
        }
    }

    return count;
}


//==================================================
// 日程文字：按真实像素宽度决定是否换行
// 最多两行，避免中文被按字节截断
//==================================================
void drawScheduleText(
    String text,
    int x,
    int y
)
{
    u8g2.setFont(u8g2_font_wqy14_t_gb2312);
    u8g2.setFontMode(1);
    u8g2.setForegroundColor(GxEPD_BLACK);

    const int maxWidth = 154;

    if(
        u8g2.getUTF8Width(
            text.c_str()
        ) <= maxWidth
    )
    {
        u8g2.setCursor(x,y);
        u8g2.print(text);
        return;
    }

    String line1;
    String line2;

    splitUtf8TwoLines(
        text,
        maxWidth,
        line1,
        line2
    );

    u8g2.setCursor(x,y-6);
    u8g2.print(line1);

    u8g2.setCursor(x,y+8);
    u8g2.print(line2);
}


//==================================================
// 电子日历页面
//==================================================
void drawCalendar()
{
    String dateText = ui.date.length() > 0
        ? ui.date
        : "---- -- --";

    String weekText = ui.week.length() > 0
        ? ui.week
        : ui.todayWeek;

    if(weekText.length() == 0)
    {
        weekText = "星期--";
    }

    // 日期
    display.setFont(&FreeSansBold12pt7b);
    display.setTextColor(GxEPD_BLACK);
    display.setCursor(18,58);
    display.print(dateText);

    // 星期
    u8g2.setFont(u8g2_font_wqy14_t_gb2312);
    u8g2.setForegroundColor(GxEPD_RED);
    drawCenteredU8g2Text(
        weekText,
        333,
        56
    );

    // 日期区域分割线
    display.drawLine(16,70,384,70,GxEPD_BLACK);
    display.drawLine(16,72,384,72,GxEPD_RED);

    // 天气卡片
    display.drawRoundRect(
        16,
        84,
        176,
        66,
        9,
        GxEPD_BLACK
    );

    drawWeatherIcon(54,116);

    u8g2.setFont(u8g2_font_wqy14_t_gb2312);
    u8g2.setForegroundColor(GxEPD_BLACK);
    u8g2.setCursor(96,121);
    u8g2.print(getWeatherText());

    display.setFont(&FreeSans9pt7b);
    display.setTextColor(GxEPD_BLACK);
    display.setCursor(96,141);
    display.print("Weather");

    // 温度卡片
    display.drawRoundRect(
        208,
        84,
        176,
        66,
        9,
        GxEPD_BLACK
    );

    drawTemperatureIconInternal(246,115);

    String temperatureText = ui.temperature.length() > 0
        ? ui.temperature
        : "--";

    display.setFont(&FreeSansBold12pt7b);
    display.setTextColor(GxEPD_BLACK);
    display.setCursor(280,122);
    display.print(temperatureText);

    int16_t x1;
    int16_t y1;
    uint16_t textWidth;
    uint16_t textHeight;

    display.getTextBounds(
        temperatureText,
        280,
        122,
        &x1,
        &y1,
        &textWidth,
        &textHeight
    );

    // 度数符号不用依赖额外字体，直接画圆
    int degreeX = 280 + textWidth + 5;
    display.drawCircle(degreeX,101,2,GxEPD_BLACK);

    display.setFont(&FreeSans9pt7b);
    display.setCursor(degreeX+6,122);
    display.print("C");

    display.setCursor(280,141);
    display.print("Temperature");

    // 今日安排标题
    u8g2.setFont(u8g2_font_wqy14_t_gb2312);
    u8g2.setForegroundColor(GxEPD_BLACK);
    u8g2.setCursor(18,178);
    u8g2.print("今日安排");

    // 剩余数量徽标
    display.drawRoundRect(
        292,
        157,
        92,
        25,
        8,
        GxEPD_RED
    );

    u8g2.setForegroundColor(GxEPD_RED);
    u8g2.setCursor(301,175);
    u8g2.print("剩余");

    display.setFont(&FreeSans9pt7b);
    display.setTextColor(GxEPD_RED);
    display.setCursor(342,175);
    display.print(getRemainSchedule());

    u8g2.setForegroundColor(GxEPD_RED);
    u8g2.setCursor(361,175);
    u8g2.print("项");

    display.drawLine(16,188,384,188,GxEPD_BLACK);

    if(ui.scheduleCount == 0)
    {
        // 空日程状态
        drawCheckBox(119,225,false);

        u8g2.setForegroundColor(GxEPD_BLACK);
        u8g2.setCursor(145,238);
        u8g2.print("今日暂无安排");

        return;
    }

    const int leftX = 18;
    const int rightX = 210;
    const int firstBaselineY = 213;
    const int rowStep = 24;

    for(int i=0;i<ui.scheduleCount;i++)
    {
        int x;
        int baselineY;

        // 保持原逻辑：前4项在左栏，第5项进入右栏
        if(i < 4)
        {
            x = leftX;
            baselineY = firstBaselineY + i * rowStep;
        }
        else
        {
            x = rightX;
            baselineY = firstBaselineY + (i-4) * rowStep;
        }

        drawCheckBox(
            x,
            baselineY-12,
            ui.scheduleDone[i]
        );

        drawScheduleText(
            ui.schedule[i],
            x+20,
            baselineY
        );
    }
}


//==================================================
// WiFi图标
//==================================================
void drawWifiIcon(int x,int y)
{
    const int centerX = x + 10;
    const int centerY = y + 16;

    uint16_t color = ui.wifiConnected
        ? GxEPD_BLACK
        : GxEPD_RED;

    // 用完整圆 + 白色遮罩形成上半弧
    display.drawCircle(
        centerX,
        centerY,
        10,
        color
    );

    display.drawCircle(
        centerX,
        centerY,
        6,
        color
    );

    display.fillRect(
        x-2,
        centerY,
        25,
        9,
        GxEPD_WHITE
    );

    display.fillCircle(
        centerX,
        centerY,
        2,
        color
    );

    if(!ui.wifiConnected)
    {
        // 断开斜线加粗
        display.drawLine(
            x+1,
            y+4,
            x+20,
            y+23,
            GxEPD_RED
        );

        display.drawLine(
            x+2,
            y+4,
            x+21,
            y+23,
            GxEPD_RED
        );
    }
}


//==================================================
// 电池图标
//==================================================
void drawBatteryIcon(int x,int y)
{
    int battery = ui.battery;

    if(battery < 0) battery = 0;
    if(battery > 100) battery = 100;

    uint16_t levelColor = battery < 20
        ? GxEPD_RED
        : GxEPD_BLACK;

    // 外框
    display.drawRoundRect(
        x,
        y,
        24,
        12,
        3,
        GxEPD_BLACK
    );

    // 正极
    display.fillRoundRect(
        x+24,
        y+3,
        3,
        6,
        1,
        GxEPD_BLACK
    );

    // 电量填充区最大宽度18
    int levelWidth = battery * 18 / 100;

    if(levelWidth > 0)
    {
        display.fillRoundRect(
            x+3,
            y+3,
            levelWidth,
            6,
            2,
            levelColor
        );
    }
}