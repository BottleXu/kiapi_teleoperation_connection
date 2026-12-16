cmake_minimum_required(VERSION 3.10)
project(display_info_msgs)

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(builtin_interfaces REQUIRED)
find_package(rosidl_default_generators REQUIRED)
find_package(std_msgs REQUIRED)

set(msg_files
  msg/Size.msg
  msg/Position.msg
  msg/Orientation.msg
  msg/RotationRate.msg
  msg/LinearVel.msg
  msg/Waypoints.msg
  msg/InfraObject.msg
  msg/VehicleObject.msg
  msg/VehicleStatus.msg
  msg/InfraDisplay.msg
  msg/VehicleDisplay.msg
  msg/InfraStatusBar.msg
  msg/VehicleStatusBar.msg
  msg/Infra.msg
  msg/Vehicle.msg
  msg/DisplayInfo.msg
  msg/Header.msg
  msg/DisplayInfoTransmit.msg
  msg/InfraStatus.msg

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
