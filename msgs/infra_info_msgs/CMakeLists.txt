cmake_minimum_required(VERSION 3.10)
project(infra_info_msgs)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake REQUIRED)
find_package(builtin_interfaces REQUIRED)
find_package(rosidl_default_generators REQUIRED)
find_package(std_msgs REQUIRED)

set(msg_files
  msg/Position.msg
  msg/Size.msg
  msg/Orientation.msg
  msg/LinearVel.msg
  msg/RotationRate.msg
  msg/Object.msg
  msg/ObjectArray.msg
  msg/InfraStatus.msg
  msg/InfraInfo.msg
  msg/Header.msg
  msg/InfraInfoTransmit.msg
  msg/DeviceD2XInfraInfoTransmit.msg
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
