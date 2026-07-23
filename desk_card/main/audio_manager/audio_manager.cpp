#include "audio_manager.h"

#include <Arduino.h> 
#include <math.h>
#include <stddef.h>
#include <stdint.h>


#include "driver/gpio.h"
#include "driver/i2s_std.h"

#include "esp_err.h"
#include "esp_log.h"


//==================================================
// 引脚配置
//==================================================

// INMP441 麦克风
#define MIC_WS_GPIO          GPIO_NUM_4
#define MIC_BCLK_GPIO        GPIO_NUM_5
#define MIC_DATA_GPIO        GPIO_NUM_6


// NS4168 功放
#define SPK_DATA_GPIO        GPIO_NUM_7
#define SPK_BCLK_GPIO        GPIO_NUM_15
#define SPK_LRCLK_GPIO       GPIO_NUM_16


//==================================================
// 音频参数
// 与后续小智保持一致
//==================================================

#define AUDIO_INPUT_SAMPLE_RATE \
    AUDIO_MANAGER_SAMPLE_RATE

#define AUDIO_OUTPUT_SAMPLE_RATE \
    AUDIO_MANAGER_SAMPLE_RATE


// 麦克风每次读取的32位采样数量
#define MIC_READ_SAMPLE_COUNT       256


// 扬声器写入块大小
#define SPEAKER_CHUNK_FRAMES        240


static const char* TAG =
    "audio_manager";


//==================================================
// I2S句柄
//==================================================

static i2s_chan_handle_t micRxHandle =
    nullptr;


static i2s_chan_handle_t speakerTxHandle =
    nullptr;


//==================================================
// 模块状态
//==================================================

static bool audioReady =
    false;


static uint8_t outputVolume =
    35;


//==================================================
// 麦克风初始化
// I2S0 RX
//==================================================

static bool initMicrophone()
{
    i2s_chan_config_t channelConfig =
        I2S_CHANNEL_DEFAULT_CONFIG(
            I2S_NUM_0,
            I2S_ROLE_MASTER
        );


    // DMA参数
    channelConfig.dma_desc_num =
        6;

    channelConfig.dma_frame_num =
        240;


    esp_err_t result =
        i2s_new_channel(
            &channelConfig,
            nullptr,
            &micRxHandle
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Create microphone channel failed: %s",
            esp_err_to_name(result)
        );

        micRxHandle =
            nullptr;

        return false;
    }


    i2s_std_clk_config_t clockConfig =
        I2S_STD_CLK_DEFAULT_CONFIG(
            AUDIO_INPUT_SAMPLE_RATE
        );


    /*
     * INMP441输出24位数据。
     *
     * 使用32位I2S槽接收，
     * 后续把高16位转换为测试音量。
     */
    i2s_std_slot_config_t slotConfig =
        I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_32BIT,
            I2S_SLOT_MODE_STEREO
        );


    /*
     * INMP441 L/R 接地，
     * 使用左声道。
     */
    slotConfig.slot_mask =
        I2S_STD_SLOT_LEFT;


    i2s_std_config_t standardConfig =
    {};


    standardConfig.clk_cfg =
        clockConfig;


    standardConfig.slot_cfg =
        slotConfig;


    standardConfig.gpio_cfg.mclk =
        I2S_GPIO_UNUSED;


    standardConfig.gpio_cfg.bclk =
        MIC_BCLK_GPIO;


    standardConfig.gpio_cfg.ws =
        MIC_WS_GPIO;


    standardConfig.gpio_cfg.dout =
        I2S_GPIO_UNUSED;


    standardConfig.gpio_cfg.din =
        MIC_DATA_GPIO;


    standardConfig.gpio_cfg
        .invert_flags
        .mclk_inv =
        false;


    standardConfig.gpio_cfg
        .invert_flags
        .bclk_inv =
        false;


    standardConfig.gpio_cfg
        .invert_flags
        .ws_inv =
        false;


    result =
        i2s_channel_init_std_mode(
            micRxHandle,
            &standardConfig
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Microphone standard mode failed: %s",
            esp_err_to_name(result)
        );

        i2s_del_channel(
            micRxHandle
        );

        micRxHandle =
            nullptr;

        return false;
    }


    result =
        i2s_channel_enable(
            micRxHandle
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Enable microphone failed: %s",
            esp_err_to_name(result)
        );

        i2s_del_channel(
            micRxHandle
        );

        micRxHandle =
            nullptr;

        return false;
    }


    ESP_LOGI(
        TAG,
        "Microphone ready: WS=%d BCLK=%d DATA=%d",
        MIC_WS_GPIO,
        MIC_BCLK_GPIO,
        MIC_DATA_GPIO
    );


    return true;
}


//==================================================
// 扬声器初始化
// I2S1 TX
//==================================================

static bool initSpeaker()
{
    i2s_chan_config_t channelConfig =
        I2S_CHANNEL_DEFAULT_CONFIG(
            I2S_NUM_1,
            I2S_ROLE_MASTER
        );


    channelConfig.dma_desc_num =
        6;

    channelConfig.dma_frame_num =
        240;


    esp_err_t result =
        i2s_new_channel(
            &channelConfig,
            &speakerTxHandle,
            nullptr
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Create speaker channel failed: %s",
            esp_err_to_name(result)
        );

        speakerTxHandle =
            nullptr;

        return false;
    }


    i2s_std_clk_config_t clockConfig =
        I2S_STD_CLK_DEFAULT_CONFIG(
            AUDIO_OUTPUT_SAMPLE_RATE
        );


    i2s_std_slot_config_t slotConfig =
        I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(
            I2S_DATA_BIT_WIDTH_16BIT,
            I2S_SLOT_MODE_STEREO
        );


    slotConfig.slot_mask =
        I2S_STD_SLOT_BOTH;


    i2s_std_config_t standardConfig =
    {};


    standardConfig.clk_cfg =
        clockConfig;


    standardConfig.slot_cfg =
        slotConfig;


    standardConfig.gpio_cfg.mclk =
        I2S_GPIO_UNUSED;


    standardConfig.gpio_cfg.bclk =
        SPK_BCLK_GPIO;


    standardConfig.gpio_cfg.ws =
        SPK_LRCLK_GPIO;


    standardConfig.gpio_cfg.dout =
        SPK_DATA_GPIO;


    standardConfig.gpio_cfg.din =
        I2S_GPIO_UNUSED;


    standardConfig.gpio_cfg
        .invert_flags
        .mclk_inv =
        false;


    standardConfig.gpio_cfg
        .invert_flags
        .bclk_inv =
        false;


    standardConfig.gpio_cfg
        .invert_flags
        .ws_inv =
        false;


    result =
        i2s_channel_init_std_mode(
            speakerTxHandle,
            &standardConfig
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Speaker standard mode failed: %s",
            esp_err_to_name(result)
        );

        i2s_del_channel(
            speakerTxHandle
        );

        speakerTxHandle =
            nullptr;

        return false;
    }


    result =
        i2s_channel_enable(
            speakerTxHandle
        );


    if(result != ESP_OK)
    {
        ESP_LOGE(
            TAG,
            "Enable speaker failed: %s",
            esp_err_to_name(result)
        );

        i2s_del_channel(
            speakerTxHandle
        );

        speakerTxHandle =
            nullptr;

        return false;
    }


    ESP_LOGI(
        TAG,
        "Speaker ready: BCLK=%d LRCLK=%d DATA=%d",
        SPK_BCLK_GPIO,
        SPK_LRCLK_GPIO,
        SPK_DATA_GPIO
    );


    return true;
}


//==================================================
// 初始化音频
//==================================================

bool audioInit()
{
    if(audioReady)
    {
        return true;
    }


    Serial.println();
    Serial.println(
        "===================================="
    );

    Serial.println(
        " Stage 6: XiaoZhi Audio Test"
    );

    Serial.println(
        "===================================="
    );


    if(!initMicrophone())
    {
        Serial.println(
            "MIC INIT FAILED"
        );

        return false;
    }


    if(!initSpeaker())
    {
        Serial.println(
            "SPEAKER INIT FAILED"
        );

        return false;
    }


    audioReady =
        true;


    Serial.println(
        "AUDIO INIT OK"
    );


    Serial.println(
        "MIC: GPIO4 / GPIO5 / GPIO6"
    );


    Serial.println(
        "SPK: GPIO7 / GPIO15 / GPIO16"
    );


    Serial.println(
        "SAMPLE RATE: 24000 Hz"
    );


    Serial.println(
        "===================================="
    );


    return true;
}


//==================================================
// 读取麦克风音量
//==================================================

bool audioReadMicLevel(
    int* level
)
{
    if(
        level == nullptr ||
        !audioReady ||
        micRxHandle == nullptr
    )
    {
        return false;
    }


    int32_t samples[
        MIC_READ_SAMPLE_COUNT
    ];


    size_t bytesRead =
        0;


    esp_err_t result =
        i2s_channel_read(
            micRxHandle,
            samples,
            sizeof(samples),
            &bytesRead,
            100
        );


    if(
        result != ESP_OK &&
        result != ESP_ERR_TIMEOUT
    )
    {
        ESP_LOGE(
            TAG,
            "Microphone read failed: %s",
            esp_err_to_name(result)
        );

        return false;
    }


    if(bytesRead == 0)
    {
        *level = 0;

        return true;
    }


    size_t sampleCount =
        bytesRead /
        sizeof(int32_t);


    int32_t peak =
        0;


    for(
        size_t i = 0;
        i < sampleCount;
        i++
    )
    {
        /*
         * INMP441有效数据位于32位槽的高位。
         * 转换为近似16位数据用于音量显示。
         */
        int32_t sample16 =
            samples[i] >> 16;


        int32_t magnitude =
            sample16 >= 0
            ?
            sample16
            :
            -sample16;


        if(magnitude > peak)
        {
            peak =
                magnitude;
        }
    }


    /*
     * 这里不是专业dB值，
     * 只用于判断麦克风是否有输入。
     */
    int calculatedLevel =
        static_cast<int>(
            (
                static_cast<int64_t>(peak) *
                100
            )
            /
            12000
        );


    if(calculatedLevel < 0)
    {
        calculatedLevel = 0;
    }


    if(calculatedLevel > 100)
    {
        calculatedLevel = 100;
    }


    *level =
        calculatedLevel;


    return true;
}


//==================================================
// 播放正弦测试音
//==================================================

bool audioPlayTone(
    uint16_t frequencyHz,
    uint16_t durationMs,
    uint8_t volume
)
{
    if(
        !audioReady ||
        speakerTxHandle == nullptr ||
        frequencyHz == 0 ||
        durationMs == 0
    )
    {
        return false;
    }


    if(volume > 100)
    {
        volume = 100;
    }


    int16_t stereoFrames[
        SPEAKER_CHUNK_FRAMES * 2
    ];


    const float twoPi =
        6.28318530718f;


    const float phaseStep =
        (
            twoPi *
            static_cast<float>(
                frequencyHz
            )
        )
        /
        static_cast<float>(
            AUDIO_OUTPUT_SAMPLE_RATE
        );


    const int32_t amplitude =
        (
            26000 *
            static_cast<int32_t>(
                volume
            )
        )
        /
        100;


    uint32_t totalFrames =
        (
            static_cast<uint32_t>(
                AUDIO_OUTPUT_SAMPLE_RATE
            )
            *
            durationMs
        )
        /
        1000;


    float phase =
        0.0f;


    while(totalFrames > 0)
    {
        uint32_t chunkFrames =
            totalFrames >
            SPEAKER_CHUNK_FRAMES
            ?
            SPEAKER_CHUNK_FRAMES
            :
            totalFrames;


        for(
            uint32_t i = 0;
            i < chunkFrames;
            i++
        )
        {
            int16_t sample =
                static_cast<int16_t>(
                    sinf(phase) *
                    amplitude
                );


            // 左右声道写入相同数据
            stereoFrames[i * 2] =
                sample;


            stereoFrames[i * 2 + 1] =
                sample;


            phase +=
                phaseStep;


            if(phase >= twoPi)
            {
                phase -=
                    twoPi;
            }
        }


        size_t bytesWritten =
            0;


        size_t bytesToWrite =
            chunkFrames *
            2 *
            sizeof(int16_t);


        esp_err_t result =
            i2s_channel_write(
                speakerTxHandle,
                stereoFrames,
                bytesToWrite,
                &bytesWritten,
                1000
            );


        if(
            result != ESP_OK ||
            bytesWritten != bytesToWrite
        )
        {
            ESP_LOGE(
                TAG,
                "Speaker write failed: %s, %u/%u",
                esp_err_to_name(result),
                static_cast<unsigned>(
                    bytesWritten
                ),
                static_cast<unsigned>(
                    bytesToWrite
                )
            );

            return false;
        }


        totalFrames -=
            chunkFrames;
    }


    // 发送一小段静音，减少结束时爆音

    for(
        size_t i = 0;
        i <
        SPEAKER_CHUNK_FRAMES * 2;
        i++
    )
    {
        stereoFrames[i] = 0;
    }


    size_t silenceWritten =
        0;


    i2s_channel_write(
        speakerTxHandle,
        stereoFrames,
        sizeof(stereoFrames),
        &silenceWritten,
        1000
    );


    return true;
}


//==================================================
// 音量
//==================================================

void audioSetOutputVolume(
    uint8_t volume
)
{
    if(volume > 100)
    {
        volume = 100;
    }


    outputVolume =
        volume;


    Serial.print(
        "AUDIO VOLUME:"
    );

    Serial.println(
        outputVolume
    );
}


uint8_t audioGetOutputVolume()
{
    return outputVolume;
}


bool audioIsReady()
{
    return audioReady;
}

//==================================================
// 读取单声道16位PCM
//==================================================

bool audioReadPcm16(
    int16_t* buffer,
    size_t sampleCount,
    size_t* samplesRead,
    uint32_t timeoutMs
)
{
    if(samplesRead != nullptr)
    {
        *samplesRead = 0;
    }


    if(
        buffer == nullptr ||
        sampleCount == 0 ||
        !audioReady ||
        micRxHandle == nullptr
    )
    {
        return false;
    }


    constexpr size_t RAW_CHUNK_SIZE =
        240;


    int32_t rawBuffer[
        RAW_CHUNK_SIZE
    ];


    size_t completed =
        0;


    while(completed < sampleCount)
    {
        size_t remaining =
            sampleCount -
            completed;


        size_t currentCount =
            remaining >
            RAW_CHUNK_SIZE
            ?
            RAW_CHUNK_SIZE
            :
            remaining;


        size_t bytesRead =
            0;


        esp_err_t result =
            i2s_channel_read(
                micRxHandle,
                rawBuffer,
                currentCount *
                sizeof(int32_t),
                &bytesRead,
                timeoutMs
            );


        if(
            result != ESP_OK &&
            result != ESP_ERR_TIMEOUT
        )
        {
            ESP_LOGE(
                TAG,
                "PCM read failed: %s",
                esp_err_to_name(result)
            );

            return false;
        }


        size_t receivedSamples =
            bytesRead /
            sizeof(int32_t);


        if(receivedSamples == 0)
        {
            break;
        }


        for(
            size_t i = 0;
            i < receivedSamples;
            i++
        )
        {
            /*
             * INMP441有效数据位于32位槽高位。
             * 转为16位有符号PCM。
             */
            buffer[completed + i] =
                static_cast<int16_t>(
                    rawBuffer[i] >> 16
                );
        }


        completed +=
            receivedSamples;
    }


    if(samplesRead != nullptr)
    {
        *samplesRead =
            completed;
    }


    return
        completed ==
        sampleCount;
}


//==================================================
// 播放单声道16位PCM
//==================================================

bool audioWritePcm16(
    const int16_t* buffer,
    size_t sampleCount,
    uint32_t timeoutMs
)
{
    if(
        buffer == nullptr ||
        sampleCount == 0 ||
        !audioReady ||
        speakerTxHandle == nullptr
    )
    {
        return false;
    }


    constexpr size_t OUTPUT_CHUNK =
        240;


    int16_t stereoBuffer[
        OUTPUT_CHUNK * 2
    ];


    size_t offset =
        0;


    while(offset < sampleCount)
    {
        size_t remaining =
            sampleCount -
            offset;


        size_t currentCount =
            remaining >
            OUTPUT_CHUNK
            ?
            OUTPUT_CHUNK
            :
            remaining;


        for(
            size_t i = 0;
            i < currentCount;
            i++
        )
        {
            int32_t sample =
                buffer[offset + i];


            sample =
                (
                    sample *
                    static_cast<int32_t>(
                        outputVolume
                    )
                )
                /
                100;


            if(sample > 32767)
            {
                sample = 32767;
            }


            if(sample < -32768)
            {
                sample = -32768;
            }


            stereoBuffer[i * 2] =
                static_cast<int16_t>(
                    sample
                );


            stereoBuffer[i * 2 + 1] =
                static_cast<int16_t>(
                    sample
                );
        }


        size_t bytesToWrite =
            currentCount *
            2 *
            sizeof(int16_t);


        size_t bytesWritten =
            0;


        esp_err_t result =
            i2s_channel_write(
                speakerTxHandle,
                stereoBuffer,
                bytesToWrite,
                &bytesWritten,
                timeoutMs
            );


        if(
            result != ESP_OK ||
            bytesWritten != bytesToWrite
        )
        {
            ESP_LOGE(
                TAG,
                "PCM write failed: %s, %u/%u",
                esp_err_to_name(result),
                static_cast<unsigned>(
                    bytesWritten
                ),
                static_cast<unsigned>(
                    bytesToWrite
                )
            );

            return false;
        }


        offset +=
            currentCount;
    }


    return true;
}