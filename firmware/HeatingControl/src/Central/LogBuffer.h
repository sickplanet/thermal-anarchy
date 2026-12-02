#pragma once
#include <Arduino.h>
class LogBuffer {
 public:
  static constexpr uint8_t CAPACITY=10,TEXT_LEN=72;
  struct Entry{uint32_t uptimeSeconds;char text[TEXT_LEN];};
  void add(const char*msg){Entry&e=items_[next_];e.uptimeSeconds=millis()/1000UL;snprintf(e.text,TEXT_LEN,"%s",msg?msg:"");next_=(next_+1)%CAPACITY;if(count_<CAPACITY)++count_;}
  uint8_t count()const{return count_;}
  const Entry* newestFirst(uint8_t i)const{if(i>=count_)return nullptr;int n=(int)next_-1-(int)i;while(n<0)n+=CAPACITY;return &items_[n];}
 private:Entry items_[CAPACITY]{};uint8_t next_=0,count_=0;
};
