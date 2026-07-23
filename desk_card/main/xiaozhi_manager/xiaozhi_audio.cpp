#include "xiaozhi_audio.h"

#include <Arduino.h>

#include <stdlib.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include "esp_audio_enc.h"
#include "esp_audio_dec.h"
#include "esp_opus_enc.h"
#include "esp_opus_dec.h"

#include "audio_manager.h"


//==================================================
// 小智音频格式
//==================================================

#define XIAOZHI_AUDIO_SAMPLE_RATE       16000
#define XIAOZHI_AUDIO_CHANNELS          1
#define XIAOZHI_AUDIO_BITS              16
#define XIAOZHI_AUDIO_FRAME_MS          60
#define XIAOZHI_AUDIO_BITRATE           24000

/*
 * 当前工程已经实测：
 * 12 KB TX 会栈溢出；
 * 48 KB TX + 24 KB RX 会导致第二个任务创建失败。
 *
 * 这里使用兼顾 Opus 和当前内部 RAM 的配置。
 */
#define XIAOZHI_TX_TASK_STACK_PREFERRED    (36 * 1024)
#define XIAOZHI_RX_TASK_STACK_PREFERRED    (20 * 1024)

#define XIAOZHI_TX_TASK_STACK_FALLBACK     (32 * 1024)
#define XIAOZHI_RX_TASK_STACK_FALLBACK     (18 * 1024)

#define XIAOZHI_AUDIO_TASK_PRIORITY        6
#define XIAOZHI_RX_QUEUE_LENGTH         6

#define XIAOZHI_MAX_OPUS_PACKET         2048
#define XIAOZHI_RX_PCM_BUFFER_SIZE      4096


static const char* TAG =
    "xiaozhi_audio";


//==================================================
// Opus 句柄和帧参数
//==================================================

static void* opusEncoder =
    nullptr;

static void* opusDecoder =
    nullptr;

static int encoderInputSize =
    0;

static int encoderOutputSize =
    0;


//==================================================
// FreeRTOS 对象
//==================================================

static TaskHandle_t txTaskHandle =
    nullptr;

static TaskHandle_t rxTaskHandle =
    nullptr;

static QueueHandle_t rxQueue =
    nullptr;

static uint32_t txTaskStackSize =
    XIAOZHI_TX_TASK_STACK_PREFERRED;

static uint32_t rxTaskStackSize =
    XIAOZHI_RX_TASK_STACK_PREFERRED;


//==================================================
// 共享缓冲区
//
// 两个任务创建成功以后再申请。
// 这样不会先用小块内存切碎任务栈需要的大连续块。
//==================================================

static uint8_t* txPcmBuffer =
    nullptr;

static uint8_t* txOpusBuffer =
    nullptr;

static uint8_t* rxPcmBuffer =
    nullptr;

static size_t txOpusBufferSize =
    0;


//==================================================
// 状态
//==================================================

static volatile bool initialized =
    false;

static volatile bool initializing =
    false;

static volatile bool listening =
    false;

static volatile bool audioChannelOpen =
    false;

static volatile bool stopTasksRequested =
    false;

static esp_xiaozhi_chat_handle_t activeChatHandle =
    0;


//==================================================
// 服务端音频包
//==================================================

struct IncomingAudioPacket
{
    uint8_t* data;
    size_t length;
};


//==================================================
// 工具函数
//==================================================

static void printHeapState(
    const char* title
)
{
    ESP_LOGI(
        TAG,
        "%s: free=%u, largest=%u",
        title,
        static_cast<unsigned>(
            heap_caps_get_free_size(
                MALLOC_CAP_INTERNAL |
                MALLOC_CAP_8BIT
            )
        ),
        static_cast<unsigned>(
            heap_caps_get_largest_free_block(
                MALLOC_CAP_INTERNAL |
                MALLOC_CAP_8BIT
            )
        )
    );
}


static void clearIncomingQueue()
{
    if(rxQueue == nullptr)
    {
        return;
    }

    IncomingAudioPacket packet =
        {};

    while(
        xQueueReceive(
            rxQueue,
            &packet,
            0
        )
        ==
        pdTRUE
    )
    {
        free(
            packet.data
        );

        packet.data =
            nullptr;

        packet.length =
            0;
    }
}


static void closeCodecResources()
{
    if(opusEncoder != nullptr)
    {
        esp_opus_enc_close(
            opusEncoder
        );

        opusEncoder =
            nullptr;
    }

    if(opusDecoder != nullptr)
    {
        esp_opus_dec_close(
            opusDecoder
        );

        opusDecoder =
            nullptr;
    }

    encoderInputSize =
        0;

    encoderOutputSize =
        0;
}


static void freeAudioBuffers()
{
    free(
        txPcmBuffer
    );

    txPcmBuffer =
        nullptr;

    free(
        txOpusBuffer
    );

    txOpusBuffer =
        nullptr;

    free(
        rxPcmBuffer
    );

    rxPcmBuffer =
        nullptr;

    txOpusBufferSize =
        0;
}


static void cleanupInitializationFailure()
{
    listening =
        false;

    audioChannelOpen =
        false;

    activeChatHandle =
        0;

    initialized =
        false;

    stopTasksRequested =
        true;

    /*
     * 初始化失败时，任务尚未开始编码或解码，
     * 可以直接删除。
     */
    if(txTaskHandle != nullptr)
    {
        vTaskDelete(
            txTaskHandle
        );

        txTaskHandle =
            nullptr;
    }

    if(rxTaskHandle != nullptr)
    {
        vTaskDelete(
            rxTaskHandle
        );

        rxTaskHandle =
            nullptr;
    }

    clearIncomingQueue();

    if(rxQueue != nullptr)
    {
        vQueueDelete(
            rxQueue
        );

        rxQueue =
            nullptr;
    }

    freeAudioBuffers();

    closeCodecResources();

    stopTasksRequested =
        false;

    initializing =
        false;
}


//==================================================
// Opus 编码器
//==================================================

static bool initOpusEncoder()
{
    esp_opus_enc_config_t config =
        ESP_OPUS_ENC_CONFIG_DEFAULT();

    config.sample_rate =
        XIAOZHI_AUDIO_SAMPLE_RATE;

    config.channel =
        XIAOZHI_AUDIO_CHANNELS;

    config.bits_per_sample =
        XIAOZHI_AUDIO_BITS;

    config.bitrate =
        XIAOZHI_AUDIO_BITRATE;

    config.frame_duration =
        ESP_OPUS_ENC_FRAME_DURATION_60_MS;

    config.application_mode =
        ESP_OPUS_ENC_APPLICATION_VOIP;

    /*
     * 复杂度 0 可明显降低 ESP32-S3 的实时计算和栈压力。
     */
    config.complexity =
        0;

    config.enable_fec =
        false;

    config.enable_dtx =
        false;

    config.enable_vbr =
        false;

    esp_audio_err_t result =
        esp_opus_enc_open(
            &config,
            sizeof(config),
            &opusEncoder
        );

    if(result != ESP_AUDIO_ERR_OK)
    {
        ESP_LOGE(
            TAG,
            "OPUS encoder open failed: %d",
            static_cast<int>(
                result
            )
        );

        opusEncoder =
            nullptr;

        return false;
    }

    result =
        esp_opus_enc_get_frame_size(
            opusEncoder,
            &encoderInputSize,
            &encoderOutputSize
        );

    if(
        result != ESP_AUDIO_ERR_OK ||
        encoderInputSize <= 0 ||
        encoderOutputSize <= 0
    )
    {
        ESP_LOGE(
            TAG,
            "OPUS encoder frame query failed"
        );

        closeCodecResources();

        return false;
    }

    ESP_LOGI(
        TAG,
        "OPUS encoder ready, PCM=%d, OPUS=%d",
        encoderInputSize,
        encoderOutputSize
    );

    return true;
}


//==================================================
// Opus 解码器
//==================================================

static bool initOpusDecoder()
{
    esp_opus_dec_cfg_t config =
        ESP_OPUS_DEC_CONFIG_DEFAULT();

    config.sample_rate =
        XIAOZHI_AUDIO_SAMPLE_RATE;

    config.channel =
        XIAOZHI_AUDIO_CHANNELS;

    config.frame_duration =
        ESP_OPUS_DEC_FRAME_DURATION_60_MS;

    config.self_delimited =
        false;

    esp_audio_err_t result =
        esp_opus_dec_open(
            &config,
            sizeof(config),
            &opusDecoder
        );

    if(result != ESP_AUDIO_ERR_OK)
    {
        ESP_LOGE(
            TAG,
            "OPUS decoder open failed: %d",
            static_cast<int>(
                result
            )
        );

        opusDecoder =
            nullptr;

        return false;
    }

    ESP_LOGI(
        TAG,
        "OPUS decoder ready"
    );

    return true;
}


//==================================================
// 麦克风采集、编码和上传任务
//==================================================

static void audioTransmitTask(
    void* parameter
)
{
    (void)parameter;

    ESP_LOGI(
        TAG,
        "Audio TX task created, stack=%u bytes",
        static_cast<unsigned>(
            txTaskStackSize
        )
    );

    /*
     * xiaozhiAudioInit() 分配完所有资源后，
     * 才将 initialized 设为 true。
     */
    while(
        !initialized &&
        !stopTasksRequested
    )
    {
        vTaskDelay(
            pdMS_TO_TICKS(
                10
            )
        );
    }

    if(stopTasksRequested)
    {
        txTaskHandle =
            nullptr;

        vTaskDelete(
            nullptr
        );

        return;
    }

    ESP_LOGI(
        TAG,
        "Audio TX task started, minimum free stack=%u",
        static_cast<unsigned>(
            uxTaskGetStackHighWaterMark(
                nullptr
            )
        )
    );

    unsigned errorCount =
        0;

    uint32_t encodedFrameCount =
        0;

    while(!stopTasksRequested)
    {
        if(
            !listening ||
            activeChatHandle == 0 ||
            !audioChannelOpen
        )
        {
            vTaskDelay(
                pdMS_TO_TICKS(
                    20
                )
            );

            continue;
        }

        size_t requiredSamples =
            static_cast<size_t>(
                encoderInputSize
            )
            /
            sizeof(int16_t);

        size_t samplesRead =
            0;

        bool readResult =
            audioReadPcm16(
                reinterpret_cast<int16_t*>(
                    txPcmBuffer
                ),
                requiredSamples,
                &samplesRead,
                100
            );

        if(
            !readResult ||
            samplesRead != requiredSamples
        )
        {
            continue;
        }

        esp_audio_enc_in_frame_t inputFrame =
            {};

        inputFrame.buffer =
            txPcmBuffer;

        inputFrame.len =
            encoderInputSize;

        esp_audio_enc_out_frame_t outputFrame =
            {};

        outputFrame.buffer =
            txOpusBuffer;

        outputFrame.len =
            txOpusBufferSize;

        esp_audio_err_t encodeResult =
            esp_opus_enc_process(
                opusEncoder,
                &inputFrame,
                &outputFrame
            );

        if(
            encodeResult !=
            ESP_AUDIO_ERR_OK
        )
        {
            errorCount++;

            if(
                errorCount == 1 ||
                errorCount % 20 == 0
            )
            {
                ESP_LOGW(
                    TAG,
                    "OPUS encode failed: %d",
                    static_cast<int>(
                        encodeResult
                    )
                );
            }

            continue;
        }

        if(outputFrame.encoded_bytes == 0)
        {
            continue;
        }

        esp_err_t sendResult =
            esp_xiaozhi_chat_send_audio_data(
                activeChatHandle,
                reinterpret_cast<const char*>(
                    txOpusBuffer
                ),
                outputFrame.encoded_bytes
            );

        if(sendResult != ESP_OK)
        {
            errorCount++;

            if(
                errorCount == 1 ||
                errorCount % 20 == 0
            )
            {
                ESP_LOGW(
                    TAG,
                    "Audio send failed: %s",
                    esp_err_to_name(
                        sendResult
                    )
                );
            }
        }
        else
        {
            errorCount =
                0;

            encodedFrameCount++;

            if(
                encodedFrameCount % 100 ==
                0
            )
            {
                ESP_LOGI(
                    TAG,
                    "TX frames=%lu, minimum free stack=%u",
                    static_cast<unsigned long>(
                        encodedFrameCount
                    ),
                    static_cast<unsigned>(
                        uxTaskGetStackHighWaterMark(
                            nullptr
                        )
                    )
                );
            }
        }
    }

    txTaskHandle =
        nullptr;

    vTaskDelete(
        nullptr
    );
}


//==================================================
// 服务端音频解码和播放任务
//==================================================

static void audioReceiveTask(
    void* parameter
)
{
    (void)parameter;

    ESP_LOGI(
        TAG,
        "Audio RX task created, stack=%u bytes",
        static_cast<unsigned>(
            rxTaskStackSize
        )
    );

    while(
        !initialized &&
        !stopTasksRequested
    )
    {
        vTaskDelay(
            pdMS_TO_TICKS(
                10
            )
        );
    }

    if(stopTasksRequested)
    {
        rxTaskHandle =
            nullptr;

        vTaskDelete(
            nullptr
        );

        return;
    }

    ESP_LOGI(
        TAG,
        "Audio RX task started, minimum free stack=%u",
        static_cast<unsigned>(
            uxTaskGetStackHighWaterMark(
                nullptr
            )
        )
    );

    uint32_t decodedPacketCount =
        0;

    while(!stopTasksRequested)
    {
        IncomingAudioPacket packet =
            {};

        if(
            xQueueReceive(
                rxQueue,
                &packet,
                pdMS_TO_TICKS(
                    200
                )
            )
            !=
            pdTRUE
        )
        {
            continue;
        }

        if(
            packet.data == nullptr ||
            packet.length == 0
        )
        {
            free(
                packet.data
            );

            continue;
        }

        esp_audio_dec_in_raw_t input =
            {};

        input.buffer =
            packet.data;

        input.len =
            packet.length;

        input.consumed =
            0;

        input.frame_recover =
            ESP_AUDIO_DEC_RECOVERY_NONE;

        esp_audio_dec_out_frame_t output =
            {};

        output.buffer =
            rxPcmBuffer;

        output.len =
            XIAOZHI_RX_PCM_BUFFER_SIZE;

        esp_audio_dec_info_t info =
            {};

        esp_audio_err_t decodeResult =
            esp_opus_dec_decode(
                opusDecoder,
                &input,
                &output,
                &info
            );

        if(
            decodeResult ==
            ESP_AUDIO_ERR_OK
            &&
            output.decoded_size > 0
        )
        {
            size_t sampleCount =
                output.decoded_size /
                sizeof(int16_t);

            if(
                !audioWritePcm16(
                    reinterpret_cast<int16_t*>(
                        rxPcmBuffer
                    ),
                    sampleCount,
                    1000
                )
            )
            {
                ESP_LOGW(
                    TAG,
                    "PCM playback failed"
                );
            }

            decodedPacketCount++;

            if(
                decodedPacketCount % 100 ==
                0
            )
            {
                ESP_LOGI(
                    TAG,
                    "RX packets=%lu, minimum free stack=%u",
                    static_cast<unsigned long>(
                        decodedPacketCount
                    ),
                    static_cast<unsigned>(
                        uxTaskGetStackHighWaterMark(
                            nullptr
                        )
                    )
                );
            }
        }
        else
        {
            ESP_LOGW(
                TAG,
                "OPUS decode failed: %d, len=%u",
                static_cast<int>(
                    decodeResult
                ),
                static_cast<unsigned>(
                    packet.length
                )
            );
        }

        free(
            packet.data
        );
    }

    rxTaskHandle =
        nullptr;

    vTaskDelete(
        nullptr
    );
}


//==================================================
// 延迟初始化音频链路
//==================================================

bool xiaozhiAudioInit()
{
    if(initialized)
    {
        return true;
    }

    if(initializing)
    {
        ESP_LOGW(
            TAG,
            "Audio initialization is already running"
        );

        return false;
    }

    initializing =
        true;

    stopTasksRequested =
        false;

    printHeapState(
        "Audio init begin"
    );

    if(!audioIsReady())
    {
        ESP_LOGE(
            TAG,
            "Audio manager is not ready"
        );

        cleanupInitializationFailure();

        return false;
    }

    if(!initOpusEncoder())
    {
        cleanupInitializationFailure();

        return false;
    }

    if(!initOpusDecoder())
    {
        cleanupInitializationFailure();

        return false;
    }

    rxQueue =
        xQueueCreate(
            XIAOZHI_RX_QUEUE_LENGTH,
            sizeof(
                IncomingAudioPacket
            )
        );

    if(rxQueue == nullptr)
    {
        ESP_LOGE(
            TAG,
            "RX queue creation failed"
        );

        cleanupInitializationFailure();

        return false;
    }

    /*
     * 先申请两个大任务栈。
     * 首先使用更稳妥的 36 KB / 20 KB；
     * 如果当前堆碎片导致创建失败，会自动回退到
     * 32 KB / 18 KB，而不是泄漏资源后要求再次重启。
     */
    auto createAudioTasks =
        [](
            uint32_t txStack,
            uint32_t rxStack
        )
        -> bool
        {
            txTaskStackSize =
                txStack;

            rxTaskStackSize =
                rxStack;

            BaseType_t txResult =
                xTaskCreatePinnedToCore(
                    audioTransmitTask,
                    "xz_audio_tx",
                    txTaskStackSize,
                    nullptr,
                    XIAOZHI_AUDIO_TASK_PRIORITY,
                    &txTaskHandle,
                    1
                );

            if(txResult != pdPASS)
            {
                txTaskHandle =
                    nullptr;

                return false;
            }

            BaseType_t rxResult =
                xTaskCreatePinnedToCore(
                    audioReceiveTask,
                    "xz_audio_rx",
                    rxTaskStackSize,
                    nullptr,
                    XIAOZHI_AUDIO_TASK_PRIORITY,
                    &rxTaskHandle,
                    1
                );

            if(rxResult != pdPASS)
            {
                if(txTaskHandle != nullptr)
                {
                    vTaskDelete(
                        txTaskHandle
                    );

                    txTaskHandle =
                        nullptr;
                }

                rxTaskHandle =
                    nullptr;

                return false;
            }

            return true;
        };

    bool tasksCreated =
        createAudioTasks(
            XIAOZHI_TX_TASK_STACK_PREFERRED,
            XIAOZHI_RX_TASK_STACK_PREFERRED
        );

    if(!tasksCreated)
    {
        ESP_LOGW(
            TAG,
            "Preferred audio stacks failed; retry fallback"
        );

        vTaskDelay(
            pdMS_TO_TICKS(
                20
            )
        );

        tasksCreated =
            createAudioTasks(
                XIAOZHI_TX_TASK_STACK_FALLBACK,
                XIAOZHI_RX_TASK_STACK_FALLBACK
            );
    }

    if(!tasksCreated)
    {
        ESP_LOGE(
            TAG,
            "Audio task creation failed in both configurations"
        );

        cleanupInitializationFailure();

        return false;
    }

    ESP_LOGI(
        TAG,
        "Audio tasks allocated: TX=%u RX=%u",
        static_cast<unsigned>(
            txTaskStackSize
        ),
        static_cast<unsigned>(
            rxTaskStackSize
        )
    );

    /*
     * 大任务栈创建成功后，再申请几个较小的工作缓冲区。
     */
    txOpusBufferSize =
        static_cast<size_t>(
            encoderOutputSize
        );

    if(
        txOpusBufferSize <
        XIAOZHI_MAX_OPUS_PACKET
    )
    {
        txOpusBufferSize =
            XIAOZHI_MAX_OPUS_PACKET;
    }

    txPcmBuffer =
        static_cast<uint8_t*>(
            heap_caps_malloc(
                static_cast<size_t>(
                    encoderInputSize
                ),
                MALLOC_CAP_INTERNAL |
                MALLOC_CAP_8BIT
            )
        );

    txOpusBuffer =
        static_cast<uint8_t*>(
            heap_caps_malloc(
                txOpusBufferSize,
                MALLOC_CAP_INTERNAL |
                MALLOC_CAP_8BIT
            )
        );

    rxPcmBuffer =
        static_cast<uint8_t*>(
            heap_caps_malloc(
                XIAOZHI_RX_PCM_BUFFER_SIZE,
                MALLOC_CAP_INTERNAL |
                MALLOC_CAP_8BIT
            )
        );

    if(
        txPcmBuffer == nullptr ||
        txOpusBuffer == nullptr ||
        rxPcmBuffer == nullptr
    )
    {
        ESP_LOGE(
            TAG,
            "Audio buffer allocation failed"
        );

        cleanupInitializationFailure();

        return false;
    }

    initialized =
        true;

    initializing =
        false;

    printHeapState(
        "Audio init success"
    );

    Serial.println(
        "XIAOZHI OPUS AUDIO READY"
    );

    return true;
}


//==================================================
// 开始监听
//==================================================

bool xiaozhiAudioStartListening(
    esp_xiaozhi_chat_handle_t chatHandle
)
{
    if(
        !initialized ||
        chatHandle == 0 ||
        opusEncoder == nullptr
    )
    {
        return false;
    }

    if(listening)
    {
        return true;
    }

    activeChatHandle =
        chatHandle;

    /*
     * 新一轮对话前丢弃上一次尚未播放的旧语音包。
     */
    clearIncomingQueue();

    if(!audioChannelOpen)
    {
        esp_xiaozhi_chat_audio_t audio =
            {};

        audio.format =
            "opus";

        audio.sample_rate =
            XIAOZHI_AUDIO_SAMPLE_RATE;

        audio.channels =
            XIAOZHI_AUDIO_CHANNELS;

        audio.frame_duration =
            XIAOZHI_AUDIO_FRAME_MS;

        esp_err_t openResult =
            esp_xiaozhi_chat_open_audio_channel(
                chatHandle,
                &audio,
                nullptr,
                0
            );

        if(openResult != ESP_OK)
        {
            ESP_LOGE(
                TAG,
                "Open audio channel failed: %s",
                esp_err_to_name(
                    openResult
                )
            );

            activeChatHandle =
                0;

            return false;
        }

        /*
         * 请求已经成功提交。
         * AUDIO_CHANNEL_OPENED 事件到达时会再次同步状态。
         */
        audioChannelOpen =
            true;
    }

    esp_opus_enc_reset(
        opusEncoder
    );

    /*
     * 如果 AI 正在回答，先请求打断。
     */
    esp_xiaozhi_chat_send_abort_speaking(
        chatHandle,
        ESP_XIAOZHI_CHAT_ABORT_SPEAKING_REASON_WAKE_WORD_DETECTED
    );

    esp_err_t result =
        esp_xiaozhi_chat_send_start_listening(
            chatHandle,
            ESP_XIAOZHI_CHAT_LISTENING_MODE_MANUAL
        );

    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Start listening failed: %s",
            esp_err_to_name(
                result
            )
        );

        listening =
            false;

        return false;
    }

    listening =
        true;

    Serial.println(
        "XIAOZHI LISTENING START"
    );

    return true;
}


//==================================================
// 停止监听
//==================================================

bool xiaozhiAudioStopListening()
{
    if(
        !initialized ||
        activeChatHandle == 0
    )
    {
        return false;
    }

    if(!listening)
    {
        return true;
    }

    /*
     * 先阻止 TX 任务继续上传新帧。
     */
    listening =
        false;

    esp_err_t result =
        esp_xiaozhi_chat_send_stop_listening(
            activeChatHandle
        );

    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Stop listening failed: %s",
            esp_err_to_name(
                result
            )
        );

        return false;
    }

    Serial.println(
        "XIAOZHI LISTENING STOP"
    );

    return true;
}


//==================================================
// 接收服务端 Opus 音频
//==================================================

void xiaozhiAudioPushIncoming(
    const uint8_t* data,
    int length
)
{
    if(
        !initialized ||
        rxQueue == nullptr ||
        data == nullptr ||
        length <= 0 ||
        length >
        XIAOZHI_MAX_OPUS_PACKET
    )
    {
        return;
    }

    IncomingAudioPacket packet =
        {};

    packet.data =
        static_cast<uint8_t*>(
            malloc(
                static_cast<size_t>(
                    length
                )
            )
        );

    if(packet.data == nullptr)
    {
        ESP_LOGW(
            TAG,
            "Incoming audio allocation failed"
        );

        return;
    }

    memcpy(
        packet.data,
        data,
        static_cast<size_t>(
            length
        )
    );

    packet.length =
        static_cast<size_t>(
            length
        );

    if(
        xQueueSend(
            rxQueue,
            &packet,
            0
        )
        ==
        pdTRUE
    )
    {
        return;
    }

    /*
     * 队列满时丢弃最旧包，防止延迟不断积累。
     */
    IncomingAudioPacket oldPacket =
        {};

    if(
        xQueueReceive(
            rxQueue,
            &oldPacket,
            0
        )
        ==
        pdTRUE
    )
    {
        free(
            oldPacket.data
        );
    }

    if(
        xQueueSend(
            rxQueue,
            &packet,
            0
        )
        !=
        pdTRUE
    )
    {
        free(
            packet.data
        );
    }
}


//==================================================
// 状态
//==================================================

bool xiaozhiAudioIsListening()
{
    return listening;
}


bool xiaozhiAudioIsInitialized()
{
    return initialized;
}


void xiaozhiAudioSetChannelOpen(
    bool opened
)
{
    audioChannelOpen =
        opened;

    if(!opened)
    {
        listening =
            false;
    }
}


void xiaozhiAudioResetSession()
{
    listening =
        false;

    audioChannelOpen =
        false;

    activeChatHandle =
        0;

    clearIncomingQueue();

    /*
     * 不在网络事件回调中直接 reset 解码器，
     * 避免和 RX 任务并发访问同一个解码器。
     * 编码器会在下一次开始监听前重置。
     */
}
