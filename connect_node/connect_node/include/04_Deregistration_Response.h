#pragma once
#include <cstdint>
#include "Header.h"

#pragma pack(push, 1)  

// 04_Deregistration_Response.h 
struct Deregistration_Response
{
    Header header;

    struct Response {

    
        enum Deregistration_Res : uint8_t {
            Deregistration_deny = 0,
            Deregistration_permit = 1
        };
        Deregistration_Res deregistration_res;  

    } response;
};
#pragma pack(pop)
