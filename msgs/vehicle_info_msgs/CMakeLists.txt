cmake_minimum_required(VERSION 3.10)
project(vehicle_info_msgs)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(builtin_interfaces REQUIRED)
find_package(rosidl_default_generators REQUIRED)
find_package(std_msgs REQUIRED)

set(msg_files
  msg/Acceleration.msg
  msg/LinearVel.msg
  msg/Object.msg
  msg/Velocity.msg
  msg/Orientation.msg
  msg/Pedal.msg
  msg/Position.msg
  msg/RotationRate.msg
  msg/Size.msg
  msg/Steer.msg
  msg/Motion.msg
  msg/InnerParts.msg
  msg/ObjectArray.msg
  msg/VehicleStatus.msg
  msg/VehicleInfo.msg
  msg/Header.msg
  msg/VehicleInfoTransmit.msg
)

rosidl_generate_interfaces(${PROJECT_NAME}
  ${msg_files}
  DEPENDENCIES builtin_interfaces std_msgs
)

ament_export_dependencies(
  rosidl_default_runtime
  builtin_interfaces
  std_msgs
)

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  set(ament_cmake_cpplint_FOUND TRUE)
  set(ament_cmake_copyright_FOUND TRUE)
  ament_lint_auto_find_test_dependencies()
endif()

ament_package()
