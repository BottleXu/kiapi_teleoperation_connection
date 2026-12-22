#pragma once
#include <cstdint>
#include "Header.h"

#pragma pack(push, 1)

// 01_Registration_Request.h
struct Registration_Request {

    Header header;

    struct Device {
        uint8_t type;         
    } device;
    
    struct Config{

        struct Vehicle {
            uint8_t vehicle_id;         
            char vehicle_number[11];   
            uint8_t av_level;           
            uint8_t type;               
            uint8_t charging;          
        
            struct Appearance{
                uint8_t color;              
                uint16_t mass;              

                struct Size{
                    uint16_t width;             
                    uint16_t depth;             
                    uint16_t height;            
                } size;

            } appearance;

        } vehicle;

        struct Infra {
            uint8_t infra_id;           
            uint16_t type;             
            uint8_t infra_detection_scope; 

            struct Position{
                int32_t x;                  
                int32_t y;                 
                int16_t z;                 

            } position;

        } infra;

    } config;

};

#pragma pack(pop)