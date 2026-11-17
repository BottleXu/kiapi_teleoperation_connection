#pragma once
#include <cstdint>
#include "Header.h"

#pragma pack(push, 1)


// 10_Teleop_Response
struct Teleop_Response {

    Header header;

    struct PathInfo {
        uint8_t vehicle_id;     
        uint8_t teleoperation;   
                                 
    } path_info;
};

#pragma pack(pop)
