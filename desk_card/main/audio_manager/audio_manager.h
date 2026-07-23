#ifndef AUDIO_MANAGER_H
#define AUDIO_MANAGER_H


#include <stddef.h>
#include <stdint.h>


// 小智使用统一采样率
#define AUDIO_MANAGER_SAMPLE_RATE 16000


// 初始化麦克风和扬声器
bool audioInit();


// 是否初始化成功
bool audioIsReady();


// 测试用麦克风音量
bool audioReadMicLevel(
    int* level
);


// 读取单声道16位PCM
//
// sampleCount：希望读取的采样点数量
// samplesRead：实际读取数量
bool audioReadPcm16(
    int16_t* buffer,
    size_t sampleCount,
    size_t* samplesRead,
    uint32_t timeoutMs
);


// 播放单声道16位PCM
//
// 内部会转换为左右双声道并应用音量
bool audioWritePcm16(
    const int16_t* buffer,
    size_t sampleCount,
    uint32_t timeoutMs
);


// 播放测试音
bool audioPlayTone(
    uint16_t frequencyHz,
    uint16_t durationMs,
    uint8_t volume
);


// 输出音量
void audioSetOutputVolume(
    uint8_t volume
);


uint8_t audioGetOutputVolume();


#endif