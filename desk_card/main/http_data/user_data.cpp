#include "user_data.h"

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

#include "model.h"


//==================================================
// 服务器地址
//==================================================

#define SERVER_BASE_URL \
    "http://10.174.216.254:5000"


#define ALL_API \
    SERVER_BASE_URL "/api/all"


#define BITMAP_API \
    SERVER_BASE_URL "/api/bitmap"


//==================================================
// Bitmap固定参数
//==================================================

#define BITMAP_WIDTH_VALUE     400
#define BITMAP_HEIGHT_VALUE    270

#define BITMAP_SIZE_VALUE \
    (BITMAP_WIDTH_VALUE * BITMAP_HEIGHT_VALUE / 8)


// 400 × 270 ÷ 8 = 13500字节
static uint8_t bitmapBuffer[
    BITMAP_SIZE_VALUE
];


//==================================================
// HTTP GET JSON
//==================================================

static bool httpGetJson(
    const char* url,
    JsonDocument& doc
)
{
    if(
        WiFi.status() != WL_CONNECTED
    )
    {
        Serial.println(
            "HTTP JSON FAILED: WIFI OFF"
        );

        return false;
    }


    WiFiClient client;
    HTTPClient http;


    Serial.println();
    Serial.println("HTTP GET:");
    Serial.println(url);


    if(
        !http.begin(
            client,
            url
        )
    )
    {
        Serial.println(
            "HTTP BEGIN FAILED"
        );

        return false;
    }


    http.setConnectTimeout(
        5000
    );

    http.setTimeout(
        8000
    );


    int code =
        http.GET();


    if(code != HTTP_CODE_OK)
    {
        Serial.print(
            "HTTP ERROR:"
        );

        Serial.println(
            code
        );

        http.end();

        return false;
    }


    String payload =
        http.getString();


    DeserializationError error =
        deserializeJson(
            doc,
            payload
        );


    http.end();


    if(error)
    {
        Serial.print(
            "JSON ERROR:"
        );

        Serial.println(
            error.c_str()
        );

        return false;
    }


    return true;
}


//==================================================
// 清空课程尾部旧数据
//==================================================

static void clearUnusedCourses(
    int beginIndex
)
{
    for(
        int i=beginIndex;
        i<20;
        i++
    )
    {
        ui.courses[i].week = 0;

        ui.courses[i].startTime = "";

        ui.courses[i].endTime = "";

        ui.courses[i].name = "";

        ui.courses[i].building = "";

        ui.courses[i].room = "";
    }
}


//==================================================
// 清空日程尾部旧数据
//==================================================

static void clearUnusedSchedule(
    int beginIndex
)
{
    for(
        int i=beginIndex;
        i<5;
        i++
    )
    {
        ui.schedule[i] = "";

        ui.scheduleDone[i] = false;
    }
}


//==================================================
// 获取服务器全部JSON数据
//==================================================

bool updateAllData()
{
    JsonDocument doc;


    if(
        !httpGetJson(
            ALL_API,
            doc
        )
    )
    {
        Serial.println(
            "ALL DATA UPDATE FAILED"
        );

        return false;
    }


    //==================================================
    // 用户信息
    //==================================================

    JsonObject user =
        doc["user"].as<JsonObject>();


    ui.name =
        user["name"] |
        "";


    ui.organization =
        user["organization"] |
        "";


    //==================================================
    // 天气
    //==================================================

    JsonObject weather =
        doc["weather"].as<JsonObject>();


    ui.weather =
        weather["weather"] |
        "";


    ui.temperature =
        weather["temperature"] |
        "--";


    //==================================================
    // 日程
    // 服务器格式：
    // {
    //     "text":"完成课程设计",
    //     "done":false
    // }
    //==================================================

    ui.scheduleCount = 0;


    JsonArray scheduleArray =
        doc["schedule"].as<JsonArray>();


    for(
        JsonObject item :
        scheduleArray
    )
    {
        if(
            ui.scheduleCount >= 5
        )
        {
            break;
        }


        const char* text =
            item["text"] |
            "";


        if(
            text[0] == '\0'
        )
        {
            continue;
        }


        int index =
            ui.scheduleCount;


        ui.schedule[index] =
            String(text);


        ui.scheduleDone[index] =
            item["done"] |
            false;


        ui.scheduleCount++;
    }


    clearUnusedSchedule(
        ui.scheduleCount
    );


    //==================================================
    // 课程
    //==================================================

    ui.courseCount = 0;


    JsonArray courseArray =
        doc["course"].as<JsonArray>();


    for(
        JsonObject item :
        courseArray
    )
    {
        if(
            ui.courseCount >= 20
        )
        {
            break;
        }


        const char* courseName =
            item["name"] |
            "";


        if(
            courseName[0] == '\0'
        )
        {
            continue;
        }


        Course& course =
            ui.courses[
                ui.courseCount
            ];


        course.week =
            item["week"] |
            1;


        course.startTime =
            item["startTime"] |
            "";


        course.endTime =
            item["endTime"] |
            "";


        course.name =
            courseName;


        course.building =
            item["building"] |
            "";


        course.room =
            item["room"] |
            "";


        ui.courseCount++;
    }


    clearUnusedCourses(
        ui.courseCount
    );


    //==================================================
    // 串口输出
    //==================================================

    Serial.println();
    Serial.println(
        "===== ALL DATA UPDATE OK ====="
    );


    Serial.print("USER:");
    Serial.println(ui.name);


    Serial.print("ORGANIZATION:");
    Serial.println(ui.organization);


    Serial.print("WEATHER:");
    Serial.println(ui.weather);


    Serial.print("TEMPERATURE:");
    Serial.println(ui.temperature);


    Serial.print("SCHEDULE COUNT:");
    Serial.println(ui.scheduleCount);


    Serial.print("COURSE COUNT:");
    Serial.println(ui.courseCount);


    return true;
}


//==================================================
// 下载Bitmap
//==================================================

bool updateBitmapData()
{
    if(
        WiFi.status() != WL_CONNECTED
    )
    {
        Serial.println(
            "BITMAP FAILED: WIFI OFF"
        );

        return false;
    }


    WiFiClient client;
    HTTPClient http;


    Serial.println();
    Serial.println(
        "BITMAP DOWNLOAD..."
    );


    if(
        !http.begin(
            client,
            BITMAP_API
        )
    )
    {
        Serial.println(
            "BITMAP HTTP BEGIN FAILED"
        );

        return false;
    }


    http.setConnectTimeout(
        5000
    );

    http.setTimeout(
        15000
    );


    int code =
        http.GET();


    if(code != HTTP_CODE_OK)
    {
        Serial.print(
            "BITMAP HTTP ERROR:"
        );

        Serial.println(
            code
        );

        http.end();

        return false;
    }


    int contentLength =
        http.getSize();


    Serial.print(
        "BITMAP CONTENT LENGTH:"
    );

    Serial.println(
        contentLength
    );


    if(
        contentLength > 0 &&
        contentLength != BITMAP_SIZE_VALUE
    )
    {
        Serial.print(
            "BITMAP SIZE ERROR, EXPECT:"
        );

        Serial.println(
            BITMAP_SIZE_VALUE
        );

        http.end();

        return false;
    }


    WiFiClient* stream =
        http.getStreamPtr();


    int totalRead = 0;


    unsigned long lastReceiveTime =
        millis();


    while(
        totalRead <
        BITMAP_SIZE_VALUE
    )
    {
        int availableBytes =
            stream->available();


        if(
            availableBytes > 0
        )
        {
            int remain =
                BITMAP_SIZE_VALUE -
                totalRead;


            int readLength =
                availableBytes;


            if(
                readLength >
                remain
            )
            {
                readLength =
                    remain;
            }


            int result =
                stream->readBytes(
                    bitmapBuffer +
                    totalRead,
                    readLength
                );


            if(
                result > 0
            )
            {
                totalRead +=
                    result;


                lastReceiveTime =
                    millis();
            }
        }
        else
        {
            if(
                !stream->connected()
            )
            {
                break;
            }


            if(
                millis() -
                lastReceiveTime >
                5000
            )
            {
                Serial.println(
                    "BITMAP RECEIVE TIMEOUT"
                );

                break;
            }


            delay(10);
        }
    }


    http.end();


    if(
        totalRead !=
        BITMAP_SIZE_VALUE
    )
    {
        Serial.print(
            "BITMAP READ ERROR:"
        );

        Serial.print(
            totalRead
        );

        Serial.print(
            "/"
        );

        Serial.println(
            BITMAP_SIZE_VALUE
        );


        ui.bitmapReady =
            false;


        return false;
    }


    ui.bitmapData =
        bitmapBuffer;


    ui.bitmapWidth =
        BITMAP_WIDTH_VALUE;


    ui.bitmapHeight =
        BITMAP_HEIGHT_VALUE;


    ui.bitmapReady =
        true;


    Serial.print(
        "BITMAP DOWNLOAD OK:"
    );

    Serial.print(
        totalRead
    );

    Serial.println(
        " BYTES"
    );


    return true;
}


//==================================================
// 同步服务器全部数据
//==================================================

bool syncServerData()
{
    Serial.println();
    Serial.println(
        "========== SERVER SYNC =========="
    );


    bool dataResult =
        updateAllData();


    bool bitmapResult =
        updateBitmapData();


    Serial.print(
        "JSON:"
    );

    Serial.println(
        dataResult ?
        "OK" :
        "FAILED"
    );


    Serial.print(
        "BITMAP:"
    );

    Serial.println(
        bitmapResult ?
        "OK" :
        "FAILED"
    );


    Serial.println(
        "========== SYNC FINISH =========="
    );


    return
        dataResult &&
        bitmapResult;
}