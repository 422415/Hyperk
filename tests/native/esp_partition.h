#pragma once
#include <cstring>
#include <cstdint>
constexpr int ESP_PARTITION_TYPE_DATA=1, ESP_PARTITION_SUBTYPE_ANY=255, ESP_OK=0;
struct esp_partition_t {size_t size=4096;};
inline esp_partition_t part;
inline unsigned char partitionData[4096];
inline bool readOk=true;
inline esp_partition_t* esp_partition_find_first(int,int,const char *label){return !std::strcmp(label,"spiffs") ? &part : nullptr;}
inline int esp_partition_read(const esp_partition_t*,size_t offset,void* dst,size_t size){
    if(!readOk)return 1;
    std::memcpy(dst,partitionData+offset,size);
    return 0;
}
