#pragma once
#include <cstdint>
#include <vector>
#include "Header.h"

// 06_InfraInfo_Transmit.h
// Wire POD fields stay packed; std::vector lives outside #pragma pack.

#pragma pack(push, 1)
struct InfraInfo_Object {
    uint16_t id;
    uint16_t age;
    uint8_t score;
    uint8_t type;

    struct Size {
        uint16_t width;
        uint16_t depth;
        uint16_t height;
    } size;

    struct Position {
        int32_t x;
        int32_t y;
        int16_t z;
    } position;

    struct Orientation {
        uint16_t heading;
    } orientation;

    struct LinearVel {
        int16_t x;
        int16_t y;
        int16_t z;
    } linear_vel;

    struct RotationRate {
        int16_t x;
        int16_t y;
        int16_t z;
    } rotation_rate;
};
#pragma pack(pop)
static_assert(sizeof(InfraInfo_Object) == 36, "InfraInfo_Object wire size must be 36");

struct InfraInfo_Transmit {

    Header header;

    struct InfraInfo {
        uint8_t infra_id;

        struct ObjectArray {
            uint16_t number_of_objects;
            using Object = InfraInfo_Object;
            std::vector<Object> object;
        } object_array;

    } infra_info;
};
