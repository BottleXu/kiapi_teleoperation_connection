#pragma once
#include <cstdint>
#include <vector>
#include "Header.h"

// 05_VehicleInfo_Transmit.h
// Wire POD fields stay packed; std::vector lives outside #pragma pack.

#pragma pack(push, 1)
struct VehicleInfo_Object {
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
static_assert(sizeof(VehicleInfo_Object) == 36, "VehicleInfo_Object wire size must be 36");

#pragma pack(push, 1)
struct VehicleInfo_Status {
    struct Motion {
        uint8_t navsat;

        struct Velocity {
            uint8_t kph;
            uint16_t mps;
        } velocity;

        struct Position {
            int32_t x;
            int32_t y;
            int16_t z;
        } position;

        struct Orientation {
            uint16_t heading;
        } orientation;

        struct Acceleration {
            int16_t x;
            int16_t y;
            int16_t z;
        } acceleration;

        struct RotationRate {
            int16_t x;
            int16_t y;
            int16_t z;
        } rotation_rate;

    } motion;

    struct InnerParts {
        uint8_t transmission_gear;
        uint8_t signal_light;

        struct Steer {
            int16_t angle;
            int16_t torque;
        } steer;

        struct Pedal {
            uint8_t accel;
            uint8_t brake;
        } pedal;

    } inner_parts;
};
#pragma pack(pop)

struct VehicleInfo_Transmit {

    Header header;

    struct VehicleInfo {
        uint8_t vehicle_id;

        VehicleInfo_Status vehicle_status;

        struct ObjectArray {
            uint16_t number_of_objects;
            using Object = VehicleInfo_Object;
            std::vector<Object> object;
        } object_array;

    } vehicle_info;
};
