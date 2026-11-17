#pragma once
#include <cstdint>
#include <vector>
#include "Header.h"

#pragma pack(push, 1)

// 11_ServiceInfo_Transmit
struct ServiceInfo_Transmit {

    Header header;

    struct PathInfo {
        uint8_t vehicle_id;      
        uint8_t teleoperation;   

        struct WaypointArray {
            uint16_t number_of_waypoint; 

            struct Waypoint {
                int32_t x;     
                int32_t y;      
                int16_t z;   
            };

            std::vector<Waypoint> waypoint;  
        } waypoint_array;
    } path_info;

};

#pragma pack(pop)
