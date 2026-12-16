cmake_minimum_required(VERSION 3.10)
project(connect_node)

if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# find dependencies
find_package(ament_cmake_auto REQUIRED)
find_package(ament_cmake_python REQUIRED)
find_package(rclcpp REQUIRED)
find_package(rclpy REQUIRED)
find_package(vehicle_info_msgs REQUIRED)
find_package(infra_info_msgs REQUIRED)
find_package(tele_req_msgs REQUIRED)
find_package(tele_res_msgs REQUIRED)
find_package(service_info_msgs REQUIRED)
find_package(display_info_msgs REQUIRED)
find_package(error_injection_msgs REQUIRED)
find_package(traffic_light_msgs REQUIRED)
find_package(std_msgs REQUIRED)
find_package(path_evaluation_srvs REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PQXX REQUIRED libpqxx)



## include 경로
include_directories(
  include
  ${CMAKE_SOURCE_DIR}/../msgs/vehicle_info_msgs
  ${CMAKE_SOURCE_DIR}/../msgs/infra_info_msgs
  ${CMAKE_SOURCE_DIR}/../msgs/tele_req_msgs
  ${CMAKE_SOURCE_DIR}/../msgs/tele_res_msgs
  ${CMAKE_SOURCE_DIR}/../msgs/service_info_msgs
  ${CMAKE_SOURCE_DIR}/../msgs/display_info_msgs
  ${vehicle_info_msgs_INCLUDE_DIRS}
  ${infra_info_msgs_INCLUDE_DIRS}
  ${tele_req_msgs_INCLUDE_DIRS}
  ${tele_res_msgs_INCLUDE_DIRS}
  ${service_info_msgs_INCLUDE_DIRS}
  ${display_info_msgs_INCLUDE_DIRS}
)

## 실행 노드
add_executable(connect_node
  src/connect_node.cpp
  src/connect_conversion.cpp
  src/tcp_client.cpp
  src/db_client.cpp
  src/main.cpp
)

ament_target_dependencies(connect_node
  rclcpp
  vehicle_info_msgs
  infra_info_msgs
  tele_req_msgs
  tele_res_msgs
  service_info_msgs
  display_info_msgs
  error_injection_msgs
  traffic_light_msgs
  std_msgs
)

# path_evaluation_srvs also exports an rviz panel target (pluginlib/rviz_common); link only the srv interface.
target_link_libraries(connect_node
  ${PQXX_LIBRARIES}
  path_evaluation_srvs::path_evaluation_srvs__rosidl_generator_cpp
  path_evaluation_srvs::path_evaluation_srvs__rosidl_typesupport_cpp
)

install(TARGETS connect_node
  DESTINATION lib/${PROJECT_NAME}
)


# Install Python modules
ament_python_install_package(${PROJECT_NAME})

# Install Python executables
install(PROGRAMS
  scripts/dummy_publisher.py
  scripts/autoware_direct_bridge.py
  scripts/manual_traffic_light_gui.py
  scripts/traffic_light_cycle_publisher.py
  DESTINATION lib/${PROJECT_NAME}
)

install(DIRECTORY config/
  DESTINATION share/${PROJECT_NAME}/config
)

if(BUILD_TESTING)
  find_package(ament_lint_auto REQUIRED)
  # the following line skips the linter which checks for copyrights
  # comment the line when a copyright and license is added to all source files
  set(ament_cmake_copyright_FOUND TRUE)
  # the following line skips cpplint (only works in a git repo)
  # comment the line when this package is in a git repo and when
  # a copyright and license is added to all source files
  set(ament_cmake_cpplint_FOUND TRUE)
  ament_lint_auto_find_test_dependencies()
endif()

ament_auto_package()
