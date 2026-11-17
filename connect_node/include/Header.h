#pragma once
#include <cstdint>

#pragma pack(push, 1)
struct Header {
    uint8_t msg_id;
    uint8_t msg_seq;
    uint32_t msg_length;
    uint64_t time_stamp;
};
#pragma pack(pop)
