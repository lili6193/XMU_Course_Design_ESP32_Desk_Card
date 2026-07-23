#ifndef XIAOZHI_AUDIO_H
#define XIAOZHI_AUDIO_H

#include <stdint.h>
#include "esp_xiaozhi_chat.h"

bool xiaozhiAudioInit();
bool xiaozhiAudioIsInitialized();

bool xiaozhiAudioStartListening(
    esp_xiaozhi_chat_handle_t chatHandle
);

bool xiaozhiAudioStopListening();
bool xiaozhiAudioIsListening();

void xiaozhiAudioPushIncoming(
    const uint8_t* data,
    int length
);

void xiaozhiAudioSetChannelOpen(
    bool opened
);

void xiaozhiAudioResetSession();

#endif
