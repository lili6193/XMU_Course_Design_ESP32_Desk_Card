#include "xiaozhi_button.h"

#include <Arduino.h>

#include "audio_manager.h"
#include "xiaozhi_manager.h"


#define XIAOZHI_BUTTON_PIN       39
#define BUTTON_ACTIVE_LEVEL      LOW
#define BUTTON_DEBOUNCE_MS       30
#define BUTTON_LONG_PRESS_MS     1200


static bool lastRawState =
    HIGH;

static bool stableState =
    HIGH;

static unsigned long lastChangeTime =
    0;

static unsigned long pressStartTime =
    0;


//==================================================
// 短按：开始 / 停止一次语音对话
//==================================================

static void handleShortPress()
{
    Serial.println("XIAOZHI KEY SHORT");

    if(xiaozhiIsConnecting())
    {
        Serial.println("XIAOZHI IS CONNECTING");
        return;
    }

    if(!xiaozhiIsConnected())
    {
        Serial.println("XIAOZHI NOT CONNECTED");

        /*
         * 不播放本地提示音。
         * 避免网络异常时反复滴响。
         */
        return;
    }

    if(xiaozhiConversationActive())
    {
        Serial.println("STOP XIAOZHI LISTENING...");

        if(xiaozhiStopConversation())
        {
            Serial.println("WAITING FOR AI RESPONSE");
        }
        else
        {
            Serial.println("STOP CONVERSATION FAILED");
        }

        return;
    }

    Serial.println("START XIAOZHI LISTENING...");

    if(xiaozhiStartConversation())
    {
        /*
         * xiaozhi_audio.cpp 已经打印：
         * XIAOZHI LISTENING START
         */
        Serial.println("PLEASE SPEAK");
    }
    else
    {
        Serial.println("START CONVERSATION FAILED");
    }
}


//==================================================
// 长按：音量 +10
//
// 超过 100 后回到 20。
// 不播放任何提示音。
//==================================================

static void handleLongPress()
{
    uint8_t currentVolume =
        audioGetOutputVolume();

    uint16_t calculatedVolume =
        static_cast<uint16_t>(
            currentVolume
        )
        +
        10;

    uint8_t newVolume =
        calculatedVolume > 100
        ?
        20
        :
        static_cast<uint8_t>(
            calculatedVolume
        );

    audioSetOutputVolume(
        newVolume
    );

    Serial.println("XIAOZHI KEY LONG");
}


//==================================================
// 初始化 GPIO39
//==================================================

void xiaozhiButtonInit()
{
    pinMode(
        XIAOZHI_BUTTON_PIN,
        INPUT_PULLUP
    );

    delay(20);

    lastRawState =
        digitalRead(
            XIAOZHI_BUTTON_PIN
        );

    stableState =
        lastRawState;

    lastChangeTime =
        millis();

    Serial.println();
    Serial.println("====================================");
    Serial.println(" XIAOZHI BUTTON INIT");
    Serial.println("====================================");
    Serial.println("XIAOZHI BUTTON GPIO:39");

    Serial.print("INITIAL LEVEL:");
    Serial.println(stableState);

    Serial.println("SHORT PRESS: START / STOP CHAT");
    Serial.println("LONG PRESS : VOLUME +10");
    Serial.println("====================================");
}


//==================================================
// GPIO39 轮询
//==================================================

void xiaozhiButtonTask()
{
    bool rawState =
        digitalRead(
            XIAOZHI_BUTTON_PIN
        );

    unsigned long now =
        millis();

    if(rawState != lastRawState)
    {
        lastRawState =
            rawState;

        lastChangeTime =
            now;
    }

    if(
        now - lastChangeTime >=
        BUTTON_DEBOUNCE_MS
        &&
        rawState != stableState
    )
    {
        stableState =
            rawState;

        if(
            stableState ==
            BUTTON_ACTIVE_LEVEL
        )
        {
            pressStartTime =
                now;

            Serial.println();
            Serial.println("XIAOZHI KEY DOWN");
            Serial.println("XIAOZHI BUTTON PRESSED");
        }
        else
        {
            unsigned long pressDuration =
                now -
                pressStartTime;

            Serial.println("XIAOZHI KEY UP");

            Serial.print("PRESS TIME:");
            Serial.print(pressDuration);
            Serial.println(" ms");

            if(
                pressDuration >=
                BUTTON_LONG_PRESS_MS
            )
            {
                handleLongPress();
            }
            else
            {
                handleShortPress();
            }
        }
    }
}
