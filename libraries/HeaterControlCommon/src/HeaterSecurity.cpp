#include "HeaterSecurity.h"
#include <string.h>
#include <mbedtls/md.h>

bool hcHmacSha256(const char*psk,const uint8_t*data,size_t length,uint8_t out[32]){
  if(!psk||strlen(psk)<32||(!data&&length)||!out)return false;
  const mbedtls_md_info_t*md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  if(!md)return false;
  return mbedtls_md_hmac(md,(const unsigned char*)psk,strlen(psk),data,length,out)==0;
}
bool hcMakeAuthTag(const char*psk,const uint8_t*packet,size_t offset,const uint8_t mac[6],uint8_t tag[16]){
  if(!packet||!mac||!tag||offset>250)return false;
  uint8_t input[256];memcpy(input,packet,offset);memcpy(input+offset,mac,6);
  uint8_t full[32];if(!hcHmacSha256(psk,input,offset+6,full))return false;
  memcpy(tag,full,16);memset(full,0,sizeof(full));memset(input,0,sizeof(input));return true;
}
bool hcVerifyAuthTag(const char*psk,const uint8_t*packet,size_t length,size_t offset,const uint8_t mac[6]){
  if(!packet||length<16||offset+16!=length)return false;
  uint8_t expected[16];if(!hcMakeAuthTag(psk,packet,offset,mac,expected))return false;
  const uint8_t*actual=packet+offset;uint8_t diff=0;for(uint8_t i=0;i<16;++i)diff|=expected[i]^actual[i];
  memset(expected,0,sizeof(expected));return diff==0;
}
bool hcDeriveEspNowPmk(const char*psk,uint8_t out[16]){
  static const uint8_t label[]="ThermalAnarchy ESP-NOW PMK";uint8_t full[32];
  if(!out||!hcHmacSha256(psk,label,sizeof(label)-1,full))return false;
  memcpy(out,full,16);memset(full,0,sizeof(full));return true;
}
bool hcDeriveEspNowLmk(const char*psk,const uint8_t local[6],const uint8_t peer[6],uint8_t out[16]){
  static const uint8_t label[]="HC-LMK-DERIVE";if(!local||!peer||!out)return false;
  uint8_t input[25],full[32];memcpy(input,label,sizeof(label)-1);
  if(memcmp(local,peer,6)<0){memcpy(input+13,local,6);memcpy(input+19,peer,6);}
  else{memcpy(input+13,peer,6);memcpy(input+19,local,6);}
  if(!hcHmacSha256(psk,input,sizeof(input),full))return false;
  memcpy(out,full,16);memset(input,0,sizeof(input));memset(full,0,sizeof(full));return true;
}
