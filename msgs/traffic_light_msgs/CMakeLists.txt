cmake_minimum_required(VERSION 3.8)
project(traffic_light_msgs)


# find dependencies
find_package(ament_cmake REQUIRED)
find_package(builtin_interfaces REQUIRED)
find_package(rosidl_default_generators REQUIRED)
find_package(std_msgs REQUIRED)

set(msg_files
  msg/Header.msg
  msg/Orientation.msg
  msg/Position.msg
  msg/TLInfo.msg
  msg/TrafficLight.msg
  msg/TL.msg
  msg/VehicleTrafficLightStatus.msg
  msg/VehicleTrafficLightStatusArray.msg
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
