#pragma once
#include <stddef.h>
#include <stdint.h>

// Shared protocol-v4 authentication helpers. Packet tags cover packet bytes up to
// (but not including) the tag, followed by the sender's six-byte Wi-Fi MAC.
bool hcHmacSha256(const char* psk,const uint8_t* data,size_t length,uint8_t out[32]);
bool hcMakeAuthTag(const char* psk,const uint8_t* packet,size_t tagOffset,
                   const uint8_t senderMac[6],uint8_t outTag[16]);
bool hcVerifyAuthTag(const char* psk,const uint8_t* packet,size_t packetLength,
                     size_t tagOffset,const uint8_t senderMac[6]);
bool hcDeriveEspNowPmk(const char* psk,uint8_t outPmk[16]);
bool hcDeriveEspNowLmk(const char* psk,const uint8_t localMac[6],
                       const uint8_t peerMac[6],uint8_t outLmk[16]);
