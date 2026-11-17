//connect_conversion.cpp
#include "connect_node.hpp"

vehicle_info_msgs::msg::VehicleInfoTransmit vehicle_to_ros_msg(
    const std::vector<VehicleInfo_Transmit>& vehicle_list,
    const std::map<uint8_t, Registration_Request>& registered_devices)
{
  vehicle_info_msgs::msg::VehicleInfoTransmit msg;
  msg.vehicle_info.resize(vehicle_list.size());

  for (size_t i = 0; i < vehicle_list.size(); ++i)
  {
    const auto& src = vehicle_list[i];
    auto& dst = msg.vehicle_info[i];

    dst.header.msg_id = src.header.msg_id;
    dst.header.msg_seq = src.header.msg_seq;
    dst.header.msg_length = src.header.msg_length;
    dst.header.time_stamp = src.header.time_stamp;

    dst.vehicle_id = src.vehicle_info.vehicle_id;

    // DB 연계 실제 차량 크기 조회 (등록 장치 목록 기준)
    uint16_t depth = 4635;
    uint16_t width = 1890;
    uint16_t height = 1605;

    auto it = registered_devices.find(dst.vehicle_id);
    if (it != registered_devices.end())
    {
      const auto& reg_veh = it->second.config.vehicle;
      if (reg_veh.appearance.size.depth > 0)  depth = reg_veh.appearance.size.depth;
      if (reg_veh.appearance.size.width > 0)  width = reg_veh.appearance.size.width;
      if (reg_veh.appearance.size.height > 0) height = reg_veh.appearance.size.height;
    }

    dst.vehicle_status.size.depth = depth;
    dst.vehicle_status.size.width = width;
    dst.vehicle_status.size.height = height;

    dst.vehicle_status.motion.navsat = src.vehicle_info.vehicle_status.motion.navsat;
    dst.vehicle_status.motion.velocity.kph = src.vehicle_info.vehicle_status.motion.velocity.kph;
    dst.vehicle_status.motion.velocity.mps = src.vehicle_info.vehicle_status.motion.velocity.mps;
    dst.vehicle_status.motion.position.x = src.vehicle_info.vehicle_status.motion.position.x;
    dst.vehicle_status.motion.position.y = src.vehicle_info.vehicle_status.motion.position.y;
    dst.vehicle_status.motion.position.z = src.vehicle_info.vehicle_status.motion.position.z;
    dst.vehicle_status.motion.orientation.heading = src.vehicle_info.vehicle_status.motion.orientation.heading;
    dst.vehicle_status.motion.acceleration.x = src.vehicle_info.vehicle_status.motion.acceleration.x;
    dst.vehicle_status.motion.acceleration.y = src.vehicle_info.vehicle_status.motion.acceleration.y;
    dst.vehicle_status.motion.acceleration.z = src.vehicle_info.vehicle_status.motion.acceleration.z;
    dst.vehicle_status.motion.rotation_rate.x = src.vehicle_info.vehicle_status.motion.rotation_rate.x;
    dst.vehicle_status.motion.rotation_rate.y = src.vehicle_info.vehicle_status.motion.rotation_rate.y;
    dst.vehicle_status.motion.rotation_rate.z = src.vehicle_info.vehicle_status.motion.rotation_rate.z;

    dst.vehicle_status.inner_parts.transmission_gear = src.vehicle_info.vehicle_status.inner_parts.transmission_gear;
    dst.vehicle_status.inner_parts.signal_light = src.vehicle_info.vehicle_status.inner_parts.signal_light;
    dst.vehicle_status.inner_parts.steer.angle = src.vehicle_info.vehicle_status.inner_parts.steer.angle;
    dst.vehicle_status.inner_parts.steer.torque = src.vehicle_info.vehicle_status.inner_parts.steer.torque;
    dst.vehicle_status.inner_parts.pedal.accel = src.vehicle_info.vehicle_status.inner_parts.pedal.accel;
    dst.vehicle_status.inner_parts.pedal.brake = src.vehicle_info.vehicle_status.inner_parts.pedal.brake;

    const auto& objs = src.vehicle_info.object_array.object;
    dst.object_array.number_of_objects = static_cast<uint16_t>(objs.size());
    dst.object_array.object.resize(objs.size());

    for (size_t j = 0; j < objs.size(); ++j)
    {
      dst.object_array.object[j].id = objs[j].id;
      dst.object_array.object[j].age = objs[j].age;
      dst.object_array.object[j].score = objs[j].score;
      dst.object_array.object[j].type = objs[j].type;
      dst.object_array.object[j].size.width = objs[j].size.width;
      dst.object_array.object[j].size.depth = objs[j].size.depth;
      dst.object_array.object[j].size.height = objs[j].size.height;
      dst.object_array.object[j].position.x = objs[j].position.x;
      dst.object_array.object[j].position.y = objs[j].position.y;
      dst.object_array.object[j].position.z = objs[j].position.z;
      dst.object_array.object[j].orientation.heading = objs[j].orientation.heading;
      dst.object_array.object[j].linear_vel.x = objs[j].linear_vel.x;
      dst.object_array.object[j].linear_vel.y = objs[j].linear_vel.y;
      dst.object_array.object[j].linear_vel.z = objs[j].linear_vel.z;
      dst.object_array.object[j].rotation_rate.x = objs[j].rotation_rate.x;
      dst.object_array.object[j].rotation_rate.y = objs[j].rotation_rate.y;
      dst.object_array.object[j].rotation_rate.z = objs[j].rotation_rate.z;
    }
  }

  return msg;
}

infra_info_msgs::msg::InfraInfoTransmit infra_to_ros_msg(
    const std::vector<InfraInfo_Transmit>& infra_list,
    const std::map<uint8_t, Registration_Request>& registered_devices)
{
  infra_info_msgs::msg::InfraInfoTransmit msg;
  msg.infra_info.resize(infra_list.size());

  for (size_t i = 0; i < infra_list.size(); ++i)
  {
    const auto& src = infra_list[i];
    auto& dst = msg.infra_info[i];

    dst.infra_id = src.infra_info.infra_id;

    dst.header.msg_id = src.header.msg_id;
    dst.header.msg_seq = src.header.msg_seq;
    dst.header.msg_length = src.header.msg_length;
    dst.header.time_stamp = src.header.time_stamp;

    // DB 연계 인프라 위치 및 Scope 조회 (등록 장치 목록 기준)
    auto it = registered_devices.find(dst.infra_id);
    if (it != registered_devices.end())
    {
      const auto& reg_infra = it->second.config.infra;
      dst.infra_status.infra_detection_scope = reg_infra.infra_detection_scope;
      dst.infra_status.position.x = reg_infra.position.x;
      dst.infra_status.position.y = reg_infra.position.y;
      dst.infra_status.position.z = reg_infra.position.z;
    }

    const auto& objs = src.infra_info.object_array.object;
    dst.object_array.number_of_objects = static_cast<uint16_t>(objs.size());
    dst.object_array.object.resize(objs.size());

    for (size_t j = 0; j < objs.size(); ++j)
    {
      dst.object_array.object[j].id = objs[j].id;
      dst.object_array.object[j].age = objs[j].age;
      dst.object_array.object[j].score = objs[j].score;
      dst.object_array.object[j].type = objs[j].type;
      dst.object_array.object[j].size.width = objs[j].size.width;
      dst.object_array.object[j].size.depth = objs[j].size.depth;
      dst.object_array.object[j].size.height = objs[j].size.height;
      dst.object_array.object[j].position.x = objs[j].position.x;
      dst.object_array.object[j].position.y = objs[j].position.y;
      dst.object_array.object[j].position.z = objs[j].position.z;
      dst.object_array.object[j].orientation.heading = objs[j].orientation.heading;
      dst.object_array.object[j].linear_vel.x = objs[j].linear_vel.x;
      dst.object_array.object[j].linear_vel.y = objs[j].linear_vel.y;
      dst.object_array.object[j].linear_vel.z = objs[j].linear_vel.z;
      dst.object_array.object[j].rotation_rate.x = objs[j].rotation_rate.x;
      dst.object_array.object[j].rotation_rate.y = objs[j].rotation_rate.y;
      dst.object_array.object[j].rotation_rate.z = objs[j].rotation_rate.z;
    }
  }

  return msg;
}

tele_req_msgs::msg::TeleopRequest teleop_request_to_ros_msg(const std::vector<Teleop_Request>& src_list) {
  tele_req_msgs::msg::TeleopRequest dst;

  if (src_list.empty()) {
    return dst;
  }

  dst.header.msg_id = src_list[0].header.msg_id;
  dst.header.msg_seq = src_list[0].header.msg_seq;
  dst.header.msg_length = src_list[0].header.msg_length;
  dst.header.time_stamp = src_list[0].header.time_stamp;

  for (const auto& src : src_list) {
    tele_req_msgs::msg::TeleoperationInfo ros_info;
    ros_info.vehicle_id = src.teleoperation_info.vehicle_id;
    ros_info.err_and_limit.status = src.teleoperation_info.err_and_limit.status;

    dst.teleoperation_info.push_back(ros_info);
  }

  return dst;
}

tele_res_msgs::msg::TeleopResponse teleop_response_to_ros_msg(const std::vector<Teleop_Response>& src_list) {
  tele_res_msgs::msg::TeleopResponse dst;

  if (src_list.empty()) {
    return dst;
  }

  dst.header.msg_id = src_list[0].header.msg_id;
  dst.header.msg_seq = src_list[0].header.msg_seq;
  dst.header.msg_length = src_list[0].header.msg_length;
  dst.header.time_stamp = src_list[0].header.time_stamp;

  dst.path_info.clear();

  for (const auto& src : src_list) {
    tele_res_msgs::msg::PathInfo ros_path;
    ros_path.vehicle_id = src.path_info.vehicle_id;
    ros_path.teleoperation = src.path_info.teleoperation;

    dst.path_info.push_back(ros_path);
  }

  return dst;
}

void service_info_transmit_to_struct(
  const service_info_msgs::msg::PathInfo & src,
  ServiceInfo_Transmit & dst,
  uint8_t sequence_number)
{
  dst.header.msg_id = 182;
  dst.header.msg_seq = sequence_number;
  dst.header.time_stamp = getCurrentUtcTimeMillis();

  dst.path_info.vehicle_id = src.vehicle_id;
  dst.path_info.teleoperation = src.teleoperation;

  const auto& ways = src.waypoint_array.waypoint;
  dst.path_info.waypoint_array.number_of_waypoint = static_cast<uint16_t>(ways.size());
  dst.path_info.waypoint_array.waypoint.resize(ways.size());

  for (size_t j = 0; j < ways.size(); ++j) {
    dst.path_info.waypoint_array.waypoint[j].x = ways[j].x;
    dst.path_info.waypoint_array.waypoint[j].y = ways[j].y;
    dst.path_info.waypoint_array.waypoint[j].z = ways[j].z;
  }

  // 🚀 핵심 수정: 실제 전송될 바이트 수를 가변적으로 계산
  // 1) 고정 필드: vehicle_id(1) + teleoperation(1) + number_of_waypoint(2) = 4 bytes
  // 2) 가변 필드: Waypoint(10 bytes) * 개수
  uint32_t real_payload_size = 4 + (static_cast<uint32_t>(ways.size()) * 10);

  dst.header.msg_length = real_payload_size;
}

void display_info_transmit_to_struct(
  const display_info_msgs::msg::DisplayInfoTransmit & src,
  Display_Transmit & dst,
  uint8_t sequence_number)
{
  dst.header.msg_id     = 152;
  dst.header.msg_seq    = sequence_number;
  dst.header.time_stamp = getCurrentUtcTimeMillis();

  dst.display_info.number_of_vehicles = static_cast<uint16_t>(src.display_info.vehicle.size());
  dst.display_info.number_of_infra    = static_cast<uint16_t>(src.display_info.infra.size());

  dst.display_info.vehicle.clear();
  for (const auto& v_src : src.display_info.vehicle) {
    Display_Transmit::DisplayInfo::Vehicle v_dst;

    v_dst.vehicle_id = v_src.vehicle_id;
    v_dst.msg_seq    = v_src.msg_seq;

    v_dst.status_bar.velocity             = v_src.status_bar.velocity;
    v_dst.status_bar.driving_mode         = v_src.status_bar.driving_mode;
    v_dst.status_bar.teleoperation        = v_src.status_bar.teleoperation;
    v_dst.status_bar.error                = v_src.status_bar.error;
    v_dst.status_bar.limitation           = v_src.status_bar.limitation;
    v_dst.status_bar.total_data_size      = v_src.status_bar.total_data_size;
    v_dst.status_bar.filtered_data_size   = v_src.status_bar.filtered_data_size;
    v_dst.status_bar.filtered_data_percent = v_src.status_bar.filtered_data_percent;

    v_dst.vehicle_display.number_of_objects = static_cast<uint16_t>(v_src.vehicle_display.object.size());

    auto& vs_src = v_src.vehicle_display.vehicle_status;
    auto& vs_dst = v_dst.vehicle_display.vehicle_status;
    vs_dst.number_of_waypoint = static_cast<uint16_t>(vs_src.waypoints.size());
    vs_dst.risk_range = vs_src.risk_range;

    vs_dst.waypoints.clear();
    for (const auto& wp_src : vs_src.waypoints) {
      Display_Transmit::DisplayInfo::Vehicle::VehicleDisplay::VehicleStatus::Waypoints wp_dst;
      wp_dst.x = wp_src.x;
      wp_dst.y = wp_src.y;
      wp_dst.z = wp_src.z;
      vs_dst.waypoints.push_back(wp_dst);
    }

    vs_dst.position.x = vs_src.position.x;
    vs_dst.position.y = vs_src.position.y;
    vs_dst.position.z = vs_src.position.z;

    vs_dst.orientation.heading = vs_src.orientation.heading;

    vs_dst.rotation_rate.x = vs_src.rotation_rate.x;
    vs_dst.rotation_rate.y = vs_src.rotation_rate.y;
    vs_dst.rotation_rate.z = vs_src.rotation_rate.z;

    v_dst.vehicle_display.object.clear();
    for (const auto& obj_src : v_src.vehicle_display.object) {
      Display_Transmit::DisplayInfo::Vehicle::VehicleDisplay::Object obj_dst;

      obj_dst.id         = obj_src.id;
      obj_dst.type       = obj_src.type;
      obj_dst.risk_level = obj_src.risk_level;

      obj_dst.size.width  = obj_src.size.width;
      obj_dst.size.depth  = obj_src.size.depth;
      obj_dst.size.height = obj_src.size.height;

      obj_dst.position.x = obj_src.position.x;
      obj_dst.position.y = obj_src.position.y;
      obj_dst.position.z = obj_src.position.z;

      obj_dst.orientation.heading = obj_src.orientation.heading;

      obj_dst.linear_vel.x = obj_src.linear_vel.x;
      obj_dst.linear_vel.y = obj_src.linear_vel.y;
      obj_dst.linear_vel.z = obj_src.linear_vel.z;

      obj_dst.rotation_rate.x = obj_src.rotation_rate.x;
      obj_dst.rotation_rate.y = obj_src.rotation_rate.y;
      obj_dst.rotation_rate.z = obj_src.rotation_rate.z;

      v_dst.vehicle_display.object.push_back(obj_dst);
    }

    dst.display_info.vehicle.push_back(v_dst);
  }

  dst.display_info.infra.clear();
  for (const auto& i_src : src.display_info.infra) {
    Display_Transmit::DisplayInfo::Infra i_dst;

    i_dst.number_of_objects = static_cast<uint16_t>(i_src.infra_display.object.size());

    i_dst.status_bar.infra_id   = i_src.status_bar.infra_id;
    i_dst.status_bar.msg_seq    = i_src.status_bar.msg_seq;
    i_dst.status_bar.frame_rate = i_src.status_bar.frame_rate;

    i_dst.infra_display.object.clear();
    for (const auto& obj_src : i_src.infra_display.object) {
      Display_Transmit::DisplayInfo::Infra::InfraDisplay::Object obj_dst;

      obj_dst.id   = obj_src.id;
      obj_dst.type = obj_src.type;

      obj_dst.size.width  = obj_src.size.width;
      obj_dst.size.depth  = obj_src.size.depth;
      obj_dst.size.height = obj_src.size.height;

      obj_dst.position.x = obj_src.position.x;
      obj_dst.position.y = obj_src.position.y;
      obj_dst.position.z = obj_src.position.z;

      obj_dst.orientation.heading = obj_src.orientation.heading;

      obj_dst.linear_vel.x = obj_src.linear_vel.x;
      obj_dst.linear_vel.y = obj_src.linear_vel.y;
      obj_dst.linear_vel.z = obj_src.linear_vel.z;

      obj_dst.rotation_rate.x = obj_src.rotation_rate.x;
      obj_dst.rotation_rate.y = obj_src.rotation_rate.y;
      obj_dst.rotation_rate.z = obj_src.rotation_rate.z;

      i_dst.infra_display.object.push_back(obj_dst);
    }



    dst.display_info.infra.push_back(i_dst);
  }
  // [수정] sizeof(dst)는 벡터 데이터 크기를 포함하지 않으므로 잘못된 값입니다.
  // 실제 길이는 송신 스레드에서 직렬화(Serialization) 후 버퍼 크기로 설정해야 합니다.
  dst.header.msg_length = 0; 
}

void parse_teleop_request_popup_to_struct(const Teleop_Request& src_req,
                                          const Teleop_Response& src_res,
                                          TeleopPopup_Request& dst,
                                          uint8_t sequence_number)
{
  dst.header.msg_id     = 170;
  dst.header.msg_seq    = sequence_number;
  dst.header.time_stamp = getCurrentUtcTimeMillis();

  // 상태 유지용 맵 (static → 호출 간 상태 유지)
  static std::unordered_map<uint8_t, uint32_t> vehicle_response_count; // 차량별 응답 카운트

  uint8_t vehicle_id     = src_req.teleoperation_info.vehicle_id;
  uint8_t teleop_status  = src_res.path_info.teleoperation;

  // 진행 상태 결정 (공식 ICD 규격: 0 = In progress, 1 = Done)
  // 요청(1) 및 승인진행(2) → progress = 0 (In progress)
  // 종료(3) 및 거절(4)     → progress = 1 (Done)
  uint8_t progress_value = (teleop_status == 3 || teleop_status == 4) ? 1 : 0;

  // [수정] dst는 매번 새로 생성되므로 루프를 돌며 중복 체크를 할 필요가 없습니다.
  // 현재 요청에 대한 정보만 담아서 반환합니다.
  
  TeleopPopup_Request::PopupInfo::Progress_bar pbar;
  pbar.vehicle_id     = vehicle_id;
  pbar.tele_progress  = progress_value;

  // 요청 상태면 msg_seq는 0 (버튼 표시 조건)
  // 그 외에는 응답 횟수 기반으로 msg_seq 설정
  if (teleop_status != 1)
  {
    vehicle_response_count[vehicle_id]++;  // 먼저 증가
    pbar.msg_seq = static_cast<uint8_t>(vehicle_response_count[vehicle_id] - 1);
  }
  else
  {
    pbar.msg_seq = 0;
  }

  dst.popup_info.progress_bar.push_back(pbar);

  // 리스트 크기 및 메시지 길이 설정
  dst.popup_info.number_of_vehicles = static_cast<uint8_t>(dst.popup_info.progress_bar.size());
  // [수정] sizeof 오류 수정. 길이는 송신부에서 계산해야 함.
  dst.header.msg_length = 0;
}