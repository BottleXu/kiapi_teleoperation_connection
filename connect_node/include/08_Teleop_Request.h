#pragma once
#include <cstdint>
#include "Header.h"

#pragma pack(push, 1)


// 08_Teleop_Request  
struct Teleop_Request {

    Header header;

    struct TeleoperationInfo {
        uint8_t vehicle_id;

        struct Err_and_limit {
            uint8_t status; 
        } err_and_limit;

    } teleoperation_info;
};

#pragma pack(pop)
