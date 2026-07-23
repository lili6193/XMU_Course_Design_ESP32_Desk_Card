#include <Arduino.h>
#include "audio_manager.h"
#include "battery_manager.h"
#include "display.h"
#include "input.h"
#include "ntp_manager.h"
#include "wifi_manager.h"
#include "xiaozhi_audio.h"
#include "xiaozhi_button.h"
#include "xiaozhi_manager.h"

extern "C"

void app_main()
{
    initArduino();

    Serial.begin(115200);

    delay(500);

    Serial.println("Desk Card Start");

    displayInit();
    inputInit();
    batteryInit();
    batteryUpdate();
    wifiInit();

    /*
     * 必须执行：
     * 初始化 INMP441 与 NS4168 对应的 I2S 硬件。
     */
    if(!audioInit())
    {
        Serial.println("AUDIO HARDWARE INIT FAILED");
    }

    /*
     * 不要在这里调用 xiaozhiAudioInit()。
     * 它会在第一次开始对话时延迟初始化，
     * 避开 TLS 握手阶段的内存峰值。
     */

    xiaozhiButtonInit();
    if(!xiaozhiInit())
    {
        Serial.println("XIAOZHI COMPONENT INIT FAILED");
    }

    displayRefresh();

    while(true)
    {
        // GPIO0、GPIO40
        inputTask();
        // 小智断线重连
        xiaozhiTask();
        // GPIO39
        xiaozhiButtonTask();
        delay(20);
    }
}
