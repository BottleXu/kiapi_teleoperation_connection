cmake_minimum_required(VERSION 3.10)
project(error_injection_msgs)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(rosidl_default_generators REQUIRED)

rosidl_generate_interfaces(${PROJECT_NAME}
  "msg/Header.msg"
  "msg/ErrAndLimit.msg"
  "msg/Size.msg"
  "msg/Position.msg"
  "msg/LinearVel.msg"
  "msg/RotationRate.msg"
  "msg/Object.msg"
  "msg/ObjectArray.msg"
  "msg/Orientation.msg"
  "msg/ServerInfo.msg"
  "msg/ErrorInjectionTransmit.msg"
)

ament_export_dependencies(rosidl_default_runtime)

ament_package()

