#ifndef XIAOZHI_MANAGER_H
#define XIAOZHI_MANAGER_H

bool xiaozhiInit();
bool xiaozhiConnect();
bool xiaozhiConnectAsync();
void xiaozhiTask();

bool xiaozhiIsConnecting();
void xiaozhiDisconnect();

bool xiaozhiIsInitialized();
bool xiaozhiIsConnected();
bool xiaozhiIsAudioChannelOpen();

const char* xiaozhiGetActivationCode();
const char* xiaozhiGetActivationMessage();

bool xiaozhiStartConversation();
bool xiaozhiStopConversation();
bool xiaozhiConversationActive();

#endif
