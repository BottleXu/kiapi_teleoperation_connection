#pragma once
#include <cstdint>
#include "Header.h"

#pragma pack(push, 1)  

// 03_Registration_Response.h
struct Registration_Response
{
    Header header;

    struct Response {
        enum Registration_Res : uint8_t {
            Registration_deny = 0,
            Registration_permit = 1
        };
        Registration_Res registration_res;
    } response;
};
#pragma pack(pop)