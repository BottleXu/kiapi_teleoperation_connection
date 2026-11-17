#pragma once
#include <cstdint>
#include <vector>
#include "Header.h"

#pragma pack(push, 1)


// 07_Display_Transmit.h
struct Display_Transmit {

    Header header;

    struct DisplayInfo {
        uint16_t number_of_vehicles;   
        uint16_t number_of_infra;

        struct Vehicle
        {
            uint8_t vehicle_id;
            uint8_t msg_seq;

            struct StatusBar
            {
                uint8_t velocity;
                uint8_t driving_mode;
                uint8_t teleoperation;
                uint8_t error;
                uint8_t limitation;
                uint64_t total_data_size;
                uint64_t filtered_data_size;
                int8_t filtered_data_percent;

            } status_bar;

            struct VehicleDisplay
            {
                uint16_t number_of_objects;
                struct VehicleStatus
                {
                    uint16_t number_of_waypoint;
                    uint8_t risk_range;

                    struct Waypoints
                    {
                        int32_t x;
                        int32_t y;
                        int16_t z;

                    };
                    std::vector<Waypoints> waypoints;

                    struct Position
                    {
                        int32_t x;
                        int32_t y;
                        int16_t z;
                    } position;

                    struct Orientation
                    {
                        uint16_t heading;
                    } orientation;

                    struct RotationRate
                    {
                        int16_t x;
                        int16_t y;
                        int16_t z;
                    } rotation_rate;

                } vehicle_status;

                struct Object
                {
                    uint16_t id;
                    uint8_t type;
                    uint8_t risk_level;

                    struct Size
                    {
                        uint16_t width;
                        uint16_t depth;
                        uint16_t height;

                    } size;

                    struct Position
                    {
                        int32_t x;
                        int32_t y;
                        int16_t z;

                    } position;

                    struct Orientation
                    {
                        uint16_t heading;

                    } orientation;

                    struct LinearVel
                    {
                        int16_t x;
                        int16_t y;
                        int16_t z;

                    } linear_vel;

                    struct RotationRate
                    {
                        int16_t x;
                        int16_t y;
                        int16_t z;

                    } rotation_rate;

                };
                std::vector<Object> object;

            } vehicle_display;

        };
        std::vector<Vehicle> vehicle;

        struct Infra
        {
            uint16_t number_of_objects;
            struct StatusBar
            {
                uint8_t infra_id;
                uint8_t msg_seq;
                uint8_t frame_rate;

            } status_bar;

            struct InfraDisplay
            {
                struct Object
                {
                    uint16_t id;
                    uint8_t type;

                    struct Size
                    {
                        uint16_t width;
                        uint16_t depth;
                        uint16_t height;

                    } size;

                    struct Position
                    {
                        int32_t x;
                        int32_t y;
                        int16_t z;

                    } position;

                    struct Orientation
                    {
                        uint16_t heading;

                    } orientation;

                    struct LinearVel
                    {
                        int16_t x;
                        int16_t y;
                        int16_t z;

                    } linear_vel;

                    struct RotationRate
                    {
                        int16_t x;
                        int16_t y;
                        int16_t z;

                    } rotation_rate;
                };
                std::vector<Object> object;

            } infra_display;

        };
        std::vector<Infra> infra;

    } display_info;
};

#pragma pack(pop)
