#include "xiaozhi_manager.h"

#include <Arduino.h>
#include <WiFi.h>

#include <cstring>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_err.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include "esp_mcp_engine.h"
#include "esp_xiaozhi_chat.h"
#include "esp_xiaozhi_info.h"

#include "xiaozhi_audio.h"


static const char* TAG =
    "xiaozhi_manager";


//==================================================
// 连接任务与重连参数
//==================================================

#define XIAOZHI_CONNECT_TASK_STACK_SIZE    (24 * 1024)
#define XIAOZHI_CONNECT_TASK_PRIORITY      5
#define XIAOZHI_RECONNECT_DELAY_MS         10000


static TaskHandle_t connectTaskHandle =
    nullptr;


//==================================================
// 小智对象
//==================================================

static esp_xiaozhi_chat_handle_t chatHandle =
    0;

static esp_mcp_t* mcpEngine =
    nullptr;


//==================================================
// 状态
//==================================================

static volatile bool initialized =
    false;

static volatile bool connected =
    false;

static volatile bool audioChannelOpen =
    false;

static volatile bool connecting =
    false;

static volatile bool reconnectRequested =
    false;

static volatile bool manualDisconnect =
    false;

static unsigned long reconnectAtMs =
    0;


//==================================================
// 激活信息
//==================================================

static char activationCode[32] =
    {0};

static char activationMessage[256] =
    {0};


//==================================================
// 内部工具
//==================================================

static void printInternalHeap(
    const char* title
)
{
    Serial.println();
    Serial.print(title);
    Serial.println(":");

    Serial.print("INTERNAL FREE:");
    Serial.print(
        static_cast<unsigned>(
            heap_caps_get_free_size(
                MALLOC_CAP_INTERNAL |
                MALLOC_CAP_8BIT
            )
        )
    );
    Serial.println(" BYTES");

    Serial.print("LARGEST BLOCK:");
    Serial.print(
        static_cast<unsigned>(
            heap_caps_get_largest_free_block(
                MALLOC_CAP_INTERNAL |
                MALLOC_CAP_8BIT
            )
        )
    );
    Serial.println(" BYTES");
}


static void copyText(
    char* destination,
    size_t destinationSize,
    const char* source
)
{
    if(
        destination == nullptr ||
        destinationSize == 0
    )
    {
        return;
    }

    destination[0] =
        '\0';

    if(source == nullptr)
    {
        return;
    }

    strncpy(
        destination,
        source,
        destinationSize - 1
    );

    destination[
        destinationSize - 1
    ] =
        '\0';
}


static void scheduleReconnect(
    unsigned long delayMs
)
{
    reconnectRequested =
        true;

    reconnectAtMs =
        millis() +
        delayMs;
}


static void destroyChatResources(
    bool callStop
)
{
    xiaozhiAudioResetSession();

    if(chatHandle != 0)
    {
        if(callStop)
        {
            esp_xiaozhi_chat_stop(
                chatHandle
            );
        }

        esp_xiaozhi_chat_deinit(
            chatHandle
        );

        chatHandle =
            0;
    }

    if(mcpEngine != nullptr)
    {
        esp_mcp_destroy(
            mcpEngine
        );

        mcpEngine =
            nullptr;
    }

    connected =
        false;

    audioChannelOpen =
        false;
}


//==================================================
// 服务端音频回调
//==================================================

static void incomingAudioCallback(
    const uint8_t* data,
    int length,
    void* context
)
{
    (void)context;

    xiaozhiAudioPushIncoming(
        data,
        length
    );
}


//==================================================
// 小智协议事件
//==================================================

static void protocolEventCallback(
    esp_xiaozhi_chat_event_t event,
    void* eventData,
    void* context
)
{
    (void)context;

    switch(event)
    {
        case ESP_XIAOZHI_CHAT_EVENT_CHAT_TEXT:
        {
            auto* textData =
                static_cast<
                    esp_xiaozhi_chat_text_data_t*
                >(
                    eventData
                );

            if(
                textData != nullptr &&
                textData->text != nullptr
            )
            {
                Serial.print("XIAOZHI TEXT: ");
                Serial.println(textData->text);
            }

            break;
        }

        case ESP_XIAOZHI_CHAT_EVENT_CHAT_TTS_STATE:
        {
            auto* ttsData =
                static_cast<
                    esp_xiaozhi_chat_tts_state_t*
                >(
                    eventData
                );

            if(ttsData == nullptr)
            {
                break;
            }

            if(
                ttsData->state ==
                ESP_XIAOZHI_CHAT_TTS_STATE_START
            )
            {
                Serial.println("XIAOZHI TTS START");
            }
            else if(
                ttsData->state ==
                ESP_XIAOZHI_CHAT_TTS_STATE_STOP
            )
            {
                Serial.println("XIAOZHI TTS STOP");
            }
            else if(
                ttsData->state ==
                ESP_XIAOZHI_CHAT_TTS_STATE_SENTENCE_START
            )
            {
                Serial.print("XIAOZHI TTS SENTENCE: ");
                Serial.println(
                    ttsData->text != nullptr
                    ?
                    ttsData->text
                    :
                    ""
                );
            }

            break;
        }

        case ESP_XIAOZHI_CHAT_EVENT_CHAT_EMOJI:
        {
            const char* emotion =
                static_cast<const char*>(
                    eventData
                );

            Serial.print("XIAOZHI EMOTION: ");
            Serial.println(
                emotion != nullptr
                ?
                emotion
                :
                ""
            );

            break;
        }

        case ESP_XIAOZHI_CHAT_EVENT_CHAT_ERROR:
        {
            auto* errorInfo =
                static_cast<
                    esp_xiaozhi_chat_error_info_t*
                >(
                    eventData
                );

            if(errorInfo != nullptr)
            {
                ESP_LOGE(
                    TAG,
                    "CHAT ERROR: code=%s source=%s",
                    esp_err_to_name(
                        errorInfo->code
                    ),
                    errorInfo->source != nullptr
                    ?
                    errorInfo->source
                    :
                    "unknown"
                );
            }

            break;
        }

        case ESP_XIAOZHI_CHAT_EVENT_CHAT_SYSTEM_CMD:
        {
            const char* command =
                static_cast<const char*>(
                    eventData
                );

            Serial.print("XIAOZHI SYSTEM COMMAND: ");
            Serial.println(
                command != nullptr
                ?
                command
                :
                ""
            );

            break;
        }

        default:
            break;
    }
}


//==================================================
// 传输事件
//==================================================

static void transportEventHandler(
    void* argument,
    esp_event_base_t eventBase,
    int32_t eventId,
    void* eventData
)
{
    (void)argument;
    (void)eventBase;
    (void)eventData;

    switch(eventId)
    {
        case ESP_XIAOZHI_CHAT_EVENT_CONNECTED:
        {
            connected =
                true;

            reconnectRequested =
                false;

            Serial.println(
                "XIAOZHI SERVER CONNECTED"
            );

            break;
        }

        case ESP_XIAOZHI_CHAT_EVENT_DISCONNECTED:
        {
            connected =
                false;

            audioChannelOpen =
                false;

            xiaozhiAudioResetSession();

            Serial.println(
                "XIAOZHI SERVER DISCONNECTED"
            );

            if(
                !manualDisconnect &&
                !connecting
            )
            {
                scheduleReconnect(
                    XIAOZHI_RECONNECT_DELAY_MS
                );

                Serial.println(
                    "XIAOZHI RECONNECT IN 10 SECONDS"
                );
            }

            break;
        }

        case ESP_XIAOZHI_CHAT_EVENT_AUDIO_CHANNEL_OPENED:
        {
            audioChannelOpen =
                true;

            xiaozhiAudioSetChannelOpen(
                true
            );

            Serial.println(
                "XIAOZHI AUDIO CHANNEL OPENED"
            );

            break;
        }

        case ESP_XIAOZHI_CHAT_EVENT_AUDIO_CHANNEL_CLOSED:
        {
            audioChannelOpen =
                false;

            xiaozhiAudioSetChannelOpen(
                false
            );

            Serial.println(
                "XIAOZHI AUDIO CHANNEL CLOSED"
            );

            break;
        }

        default:
            break;
    }
}


//==================================================
// 初始化
//==================================================

bool xiaozhiInit()
{
    if(initialized)
    {
        return true;
    }

    Serial.println();
    Serial.println("====================================");
    Serial.println(" Stage 7: XiaoZhi Cloud");
    Serial.println("====================================");

    esp_err_t result =
        esp_event_handler_register(
            ESP_XIAOZHI_CHAT_EVENTS,
            ESP_EVENT_ANY_ID,
            transportEventHandler,
            nullptr
        );

    if(
        result != ESP_OK &&
        result != ESP_ERR_INVALID_STATE
    )
    {
        ESP_LOGE(
            TAG,
            "EVENT REGISTER FAILED: %s",
            esp_err_to_name(
                result
            )
        );

        return false;
    }

    initialized =
        true;

    Serial.println(
        "XIAOZHI COMPONENT INIT OK"
    );

    return true;
}


//==================================================
// 同步创建并启动聊天对象
//==================================================

bool xiaozhiConnect()
{
    if(!initialized)
    {
        if(!xiaozhiInit())
        {
            return false;
        }
    }

    if(
        WiFi.status() !=
        WL_CONNECTED
    )
    {
        Serial.println(
            "XIAOZHI CONNECT FAILED: WIFI OFF"
        );

        return false;
    }

    if(chatHandle != 0)
    {
        Serial.println(
            "XIAOZHI CHAT ALREADY STARTED"
        );

        return true;
    }

    Serial.println();
    Serial.println(
        "XIAOZHI GET DEVICE INFO..."
    );

    esp_xiaozhi_chat_info_t info =
        {};

    esp_err_t result =
        esp_xiaozhi_chat_get_info(
            &info
        );

    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "GET INFO FAILED: %s",
            esp_err_to_name(
                result
            )
        );

        esp_xiaozhi_chat_free_info(
            &info
        );

        return false;
    }

    if(info.has_activation_code)
    {
        copyText(
            activationCode,
            sizeof(activationCode),
            info.activation_code
        );

        Serial.println();
        Serial.println("====================================");
        Serial.print("XIAOZHI ACTIVATION CODE: ");
        Serial.println(activationCode);
        Serial.println("====================================");
    }

    copyText(
        activationMessage,
        sizeof(activationMessage),
        info.activation_message
    );

    if(activationMessage[0] != '\0')
    {
        Serial.print("ACTIVATION MESSAGE: ");
        Serial.println(activationMessage);
    }

    Serial.print("MQTT CONFIG: ");
    Serial.println(
        info.has_mqtt_config
        ?
        "YES"
        :
        "NO"
    );

    Serial.print("WEBSOCKET CONFIG: ");
    Serial.println(
        info.has_websocket_config
        ?
        "YES"
        :
        "NO"
    );

    result =
        esp_mcp_create(
            &mcpEngine
        );

    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "MCP CREATE FAILED: %s",
            esp_err_to_name(
                result
            )
        );

        esp_xiaozhi_chat_free_info(
            &info
        );

        mcpEngine =
            nullptr;

        return false;
    }

    Serial.println(
        "XIAOZHI MCP ENGINE CREATED"
    );

    esp_xiaozhi_chat_config_t config =
        ESP_XIAOZHI_CHAT_DEFAULT_CONFIG();

    config.audio_callback =
        incomingAudioCallback;

    config.audio_callback_ctx =
        nullptr;

    config.event_callback =
        protocolEventCallback;

    config.event_callback_ctx =
        nullptr;

    config.mcp_engine =
        mcpEngine;

    /*
     * MCP 的生命周期由本模块管理。
     */
    config.owns_mcp_engine =
        false;

    config.has_mqtt_config =
        info.has_mqtt_config;

    config.has_websocket_config =
        info.has_websocket_config;

    result =
        esp_xiaozhi_chat_init(
            &config,
            &chatHandle
        );

    esp_xiaozhi_chat_free_info(
        &info
    );

    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "CHAT INIT FAILED: %s",
            esp_err_to_name(
                result
            )
        );

        destroyChatResources(
            false
        );

        return false;
    }

    result =
        esp_xiaozhi_chat_start(
            chatHandle
        );

    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "CHAT START FAILED: %s",
            esp_err_to_name(
                result
            )
        );

        destroyChatResources(
            false
        );

        return false;
    }

    Serial.println(
        "XIAOZHI CHAT START OK"
    );

    return true;
}


//==================================================
// 专用连接任务
//==================================================

static void xiaozhiConnectTask(
    void* parameter
)
{
    (void)parameter;

    Serial.println();
    Serial.println("====================================");
    Serial.println(" XIAOZHI CONNECT TASK START");
    Serial.println(" STACK SIZE: 24576 BYTES");
    Serial.println("====================================");

    Serial.print("STACK FREE BEFORE:");
    Serial.print(
        static_cast<unsigned>(
            uxTaskGetStackHighWaterMark(
                nullptr
            )
        )
    );
    Serial.println(" BYTES");

    printInternalHeap(
        "HEAP BEFORE TLS"
    );

    bool result =
        xiaozhiConnect();

    printInternalHeap(
        "HEAP AFTER TLS"
    );

    Serial.print("STACK MINIMUM FREE:");
    Serial.print(
        static_cast<unsigned>(
            uxTaskGetStackHighWaterMark(
                nullptr
            )
        )
    );
    Serial.println(" BYTES");

    connecting =
        false;

    connectTaskHandle =
        nullptr;

    if(result)
    {
        Serial.println(
            "XIAOZHI CONNECT TASK OK"
        );
    }
    else
    {
        Serial.println(
            "XIAOZHI CONNECT TASK FAILED"
        );

        if(
            WiFi.status() ==
            WL_CONNECTED
        )
        {
            scheduleReconnect(
                XIAOZHI_RECONNECT_DELAY_MS
            );
        }
    }

    vTaskDelete(
        nullptr
    );
}


//==================================================
// 异步连接
//==================================================

bool xiaozhiConnectAsync()
{
    if(
        WiFi.status() !=
        WL_CONNECTED
    )
    {
        Serial.println(
            "XIAOZHI ASYNC FAILED: WIFI OFF"
        );

        return false;
    }

    if(connected)
    {
        return true;
    }

    if(connecting)
    {
        return true;
    }

    if(chatHandle != 0)
    {
        Serial.println(
            "XIAOZHI CHAT ALREADY STARTED"
        );

        return true;
    }

    connecting =
        true;

    BaseType_t result =
        xTaskCreate(
            xiaozhiConnectTask,
            "xiaozhi_conn",
            XIAOZHI_CONNECT_TASK_STACK_SIZE,
            nullptr,
            XIAOZHI_CONNECT_TASK_PRIORITY,
            &connectTaskHandle
        );

    if(result != pdPASS)
    {
        connecting =
            false;

        connectTaskHandle =
            nullptr;

        Serial.println(
            "CREATE XIAOZHI CONNECT TASK FAILED"
        );

        scheduleReconnect(
            XIAOZHI_RECONNECT_DELAY_MS
        );

        return false;
    }

    Serial.println(
        "XIAOZHI CONNECT TASK CREATED"
    );

    return true;
}


//==================================================
// 主循环后台任务：断线重连
//==================================================

void xiaozhiTask()
{
    if(!reconnectRequested)
    {
        return;
    }

    if(
        static_cast<int32_t>(
            millis() -
            reconnectAtMs
        )
        <
        0
    )
    {
        return;
    }

    if(
        WiFi.status() !=
        WL_CONNECTED
    )
    {
        return;
    }

    if(connecting)
    {
        return;
    }

    reconnectRequested =
        false;

    Serial.println(
        "XIAOZHI RECONNECTING..."
    );

    manualDisconnect =
        true;

    destroyChatResources(
        true
    );

    manualDisconnect =
        false;

    if(!xiaozhiConnectAsync())
    {
        scheduleReconnect(
            XIAOZHI_RECONNECT_DELAY_MS
        );
    }
}


//==================================================
// 主动断开
//==================================================

void xiaozhiDisconnect()
{
    reconnectRequested =
        false;

    manualDisconnect =
        true;

    destroyChatResources(
        true
    );

    manualDisconnect =
        false;

    connecting =
        false;

    Serial.println(
        "XIAOZHI CHAT STOPPED"
    );
}


//==================================================
// 状态
//==================================================

bool xiaozhiIsConnecting()
{
    return connecting;
}


bool xiaozhiIsInitialized()
{
    return initialized;
}


bool xiaozhiIsConnected()
{
    return connected;
}


bool xiaozhiIsAudioChannelOpen()
{
    return audioChannelOpen;
}


const char* xiaozhiGetActivationCode()
{
    return activationCode;
}


const char* xiaozhiGetActivationMessage()
{
    return activationMessage;
}


//==================================================
// 对话控制
//==================================================

bool xiaozhiStartConversation()
{
    if(
        !connected ||
        chatHandle == 0
    )
    {
        Serial.println(
            "XIAOZHI START FAILED: NOT CONNECTED"
        );

        return false;
    }

    /*
     * TLS 建立完成并释放连接任务栈后，
     * 第一次对话才创建 Opus 音频任务。
     */
    if(!xiaozhiAudioIsInitialized())
    {
        Serial.println();
        Serial.println(
            "XIAOZHI LAZY AUDIO INIT..."
        );

        printInternalHeap(
            "HEAP BEFORE AUDIO"
        );

        if(!xiaozhiAudioInit())
        {
            Serial.println(
                "XIAOZHI AUDIO INIT FAILED"
            );

            printInternalHeap(
                "HEAP AFTER AUDIO FAILURE"
            );

            return false;
        }

        printInternalHeap(
            "HEAP AFTER AUDIO"
        );

        Serial.println(
            "XIAOZHI AUDIO INIT OK"
        );
    }

    return
        xiaozhiAudioStartListening(
            chatHandle
        );
}


bool xiaozhiStopConversation()
{
    return
        xiaozhiAudioStopListening();
}


bool xiaozhiConversationActive()
{
    return
        xiaozhiAudioIsListening();
}
