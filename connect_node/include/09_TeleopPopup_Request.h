#pragma once
#include <cstdint>
#include <vector>
#include "Header.h"

#pragma pack(push, 1)


// 09_TeleopPopup_Request
struct TeleopPopup_Request {

    Header header;

    struct PopupInfo {
        uint8_t number_of_vehicles;
        struct Progress_bar{
            uint8_t vehicle_id;
            uint8_t msg_seq;
            uint8_t tele_progress; 
 
        };
        std::vector<Progress_bar> progress_bar;  
      
    } popup_info;
};

#pragma pack(pop)