#pragma once
#include <cstdint>
#include "Header.h"


#pragma pack(push, 1)

// 00_CommPerform_Transmit.h
struct CommPerform_Transmit {

    Header header;

    struct TransmitInfo {
        uint8_t result;
        uint16_t uplink_latency;
        uint16_t downlink_latency;
        uint16_t total_latency;
        uint8_t throughput;
    } transmit_info;
};

#pragma pack(pop)