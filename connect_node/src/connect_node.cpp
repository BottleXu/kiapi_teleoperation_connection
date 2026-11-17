//connect_node.cpp
#include "connect_node.hpp"
#include <fstream>
#include <sstream>

//*************************************서버 주소 설정*************************************
#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 8000

// #region agent log
namespace {
inline void agent_dbg(const char* hid, const char* loc, const char* msg, const std::string& data_json = "{}") {
    try {
        std::ofstream ofs("/home/kiapi/teleoperation/.cursor/debug-b8e712.log", std::ios::app);
        if (!ofs) return;
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        ofs << "{\"sessionId\":\"b8e712\",\"runId\":\"pre-fix\",\"hypothesisId\":\"" << hid
            << "\",\"location\":\"" << loc << "\",\"message\":\"" << msg
            << "\",\"data\":" << data_json << ",\"timestamp\":" << ms << "}\n";
    } catch (...) {}
}
std::atomic<uint64_t> g_timer_reconnect_reset_count{0};
std::atomic<uint64_t> g_reconnect_cb_count{0};
std::atomic<uint64_t> g_tcp_disconnect_count{0};
}
// #endregion

//*************************************유틸리티 함수*************************************
void ConnectNode::reconnect_callback()
{
    // #region agent log
    const auto t0 = std::chrono::steady_clock::now();
    const uint64_t cb_n = ++g_reconnect_cb_count;
    agent_dbg("B", "connect_node.cpp:reconnect_callback:enter", "reconnect_callback invoked",
        std::string("{\"cb_n\":") + std::to_string(cb_n) +
        ",\"is_connected\":" + (is_connected_ ? "true" : "false") +
        ",\"timer_reset_count\":" + std::to_string(g_timer_reconnect_reset_count.load()) + "}");
    // #endregion
    const bool ok = tcp_client_->reconnect();
    // #region agent log
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - t0).count();
    agent_dbg("B", "connect_node.cpp:reconnect_callback:result", "reconnect attempt finished",
        std::string("{\"cb_n\":") + std::to_string(cb_n) +
        ",\"ok\":" + (ok ? "true" : "false") +
        ",\"duration_ms\":" + std::to_string(ms) + "}");
    // #endregion
    if (ok) {
        RCLCPP_INFO(this->get_logger(), "Reconnected successfully.");
        is_connected_ = true;
        addEventLog("Main Server Connected");
        reconnect_timer_->cancel();
    } else {
        RCLCPP_WARN(this->get_logger(), "Reconnect attempt failed (cb_n=%lu).", static_cast<unsigned long>(cb_n));
    }
}

uint64_t getCurrentUtcTimeMillis()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

namespace {
constexpr double RE_REQUEST_GRACE_SEC = 60.0; // 팝업 승인 대기 고려 60초 확장
}

// TTL 처리 및 map→vector 템플릿
template<typename MapT, typename TimeMapT, typename MsgListT>
void ConnectNode::purgeAndConvert(MapT& data_map, TimeMapT& last_update, MsgListT& out_list, int ttl_sec)
{
    auto now = std::chrono::steady_clock::now();

    for (auto it = data_map.begin(); it != data_map.end();) {
        auto last_it = last_update.find(it->first);
        if (last_it != last_update.end() &&
            std::chrono::duration_cast<std::chrono::seconds>(now - last_it->second).count() > ttl_sec)
        {
            last_update.erase(last_it);
            it = data_map.erase(it);
        } else ++it;
    }

    out_list.clear();
    out_list.reserve(data_map.size());
    for (const auto& [id, data] : data_map) out_list.push_back(data);
}

//*************************************노드 초기화*************************************
ConnectNode::ConnectNode()
: Node("connect_node"),
  running_(true),
  is_connected_(false)
{
    signal(SIGPIPE, SIG_IGN);
    addEventLog("System Started");
    RCLCPP_INFO(this->get_logger(), "connect_node started.");

    // 파라미터 선언 및 가져오기
    this->declare_parameter<bool>("teleop_auto_accept", false);
    auto_accept_ = this->get_parameter("teleop_auto_accept").as_bool();
    
    // 🚀 [추가] 런타임 파라미터 변경 감지 콜백 등록
    param_callback_handle_ = this->add_on_set_parameters_callback(
        [this](const std::vector<rclcpp::Parameter> & parameters) {
            rcl_interfaces::msg::SetParametersResult result;
            result.successful = true;
            for (const auto & param : parameters) {
                if (param.get_name() == "teleop_auto_accept") {
                    this->auto_accept_ = param.as_bool();
                    RCLCPP_INFO(this->get_logger(), "Teleop Auto Accept changed to: %s", this->auto_accept_ ? "ENABLED" : "DISABLED");
                    addEventLog(std::string("Setting: Auto-Accept ") + (this->auto_accept_ ? "ENABLED" : "DISABLED"));
                }
            }
            return result;
        }
    );
    
    RCLCPP_INFO(this->get_logger(), "Teleop Auto Accept: %s", auto_accept_ ? "ENABLED" : "DISABLED");

    // 메인 서버 클라이언트 생성
    tcp_client_ = std::make_shared<TcpClient>();
    if (!tcp_client_->connectToServer(SERVER_IP, SERVER_PORT)) {
        RCLCPP_WARN(this->get_logger(), "Initial connect failed, reconnect timer will start.");
    } else {
        is_connected_ = true;
        addEventLog("Main Server Connected");
    }

    // DB 클라이언트 초기화 (접속은 백그라운드 스레드에서 수행)
    db_client_ = std::make_shared<DbClient>("127.0.0.1", 5000, "database_name", "user_id", "user_password");

    // 🚀 [추가] 시작 시 기존 DB 데이터 인덱스 초기화 (과거 데이터 무시)
    if (db_client_->connect()) {
        last_processed_trs_index_ = db_client_->getMaxTeleopResponseIndex();
        RCLCPP_INFO(this->get_logger(), "DB Connected. Starting from Response Index: %ld", last_processed_trs_index_);
    }

    // publisher / subscriber 생성
    vehicle_pub_ = create_publisher<vehicle_info_msgs::msg::VehicleInfoTransmit>(
        "/server/vehicle_info", 10);
    infra_pub_ = create_publisher<infra_info_msgs::msg::InfraInfoTransmit>(
        "/server/infra_info", 10);
    teleop_req_pub_ = create_publisher<tele_req_msgs::msg::TeleopRequest>(
        "/server/tele_request", 10);
    teleop_res_pub_ = create_publisher<tele_res_msgs::msg::TeleopResponse>(
        "/server/tele_response", 10);

    // [2026-08-10 Modification Log]: service_info_pub_ 생성 (/server/service_info)
    // service_info_pub_ = create_publisher<service_info_msgs::msg::ServiceInfoTransmit>(
    //     "/server/service_info/traffic_light_filtered", 10);
    service_info_pub_ = create_publisher<service_info_msgs::msg::ServiceInfoTransmit>(
        "/server/service_info", 10);
    traffic_light_pub_ = create_publisher<traffic_light_msgs::msg::TrafficLight>(
        "/server/traffic_light", 10);
    connection_status_pub_ = create_publisher<std_msgs::msg::String>(
        "/server/connection_status", 10);
    event_log_pub_ = create_publisher<std_msgs::msg::String>(
        "/server/event_log", 10);

    service_info_sub_ = create_subscription<service_info_msgs::msg::ServiceInfoTransmit>(
        "/server/service_info", rclcpp::SystemDefaultsQoS(),
        std::bind(&ConnectNode::serviceInfoCallback, this, std::placeholders::_1));

    // 🚀 [추가] UI 패널 상태 구독 (Auto-Accept 버튼 등)
    panel_status_sub_ = create_subscription<error_injection_msgs::msg::ErrorInjectionTransmit>(
        "/ui/panel_status", rclcpp::SystemDefaultsQoS(),
        std::bind(&ConnectNode::panelStatusCallback, this, std::placeholders::_1));

    display_info_sub_ = create_subscription<display_info_msgs::msg::DisplayInfoTransmit>(
        "/server/display_out", rclcpp::SystemDefaultsQoS(),
        std::bind(&ConnectNode::displayInfoCallback, this, std::placeholders::_1));

    // 타이머
    timer_ = create_wall_timer(
        100ms, std::bind(&ConnectNode::timer_callback, this));

    reconnect_timer_ = create_wall_timer(
        5s, std::bind(&ConnectNode::reconnect_callback, this));

    if (is_connected_) {
        reconnect_timer_->cancel();
    }



    // DB 동기화 스레드 시작
    startDbSyncThread();

    // 7번 Display DB 송신 스레드 즉시 시작 (10Hz 고정 주기 전송)
    startDisplaySendingThread();

    // 수신 스레드 시작
    startTcpReceiveThread();
}


ConnectNode::~ConnectNode()
{
    // #region agent log
    agent_dbg("E", "connect_node.cpp:destructor", "connect_node destructor entered",
        std::string("{\"timer_reset_count\":") + std::to_string(g_timer_reconnect_reset_count.load()) +
        ",\"reconnect_cb_count\":" + std::to_string(g_reconnect_cb_count.load()) +
        ",\"tcp_disconnect_count\":" + std::to_string(g_tcp_disconnect_count.load()) +
        ",\"is_connected\":" + (is_connected_ ? "true" : "false") + "}");
    // #endregion
    stopTcpReceiveThread();
    stopDisplaySendingThread();
    stopTeleopPopupSendingThread();
    stopServiceInfoSendingThread();
    stopDbSyncThread();

    RCLCPP_INFO(this->get_logger(), "connect_node shutting down.");
}


//*************************************타이머 콜백*************************************
void ConnectNode::timer_callback()
{
  try {
    // #region agent log
    {
      static std::atomic<uint64_t> tick{0};
      const uint64_t t = ++tick;
      if (t == 1 || (t % 50) == 0) {
        agent_dbg("E", "connect_node.cpp:timer_callback:heartbeat", "timer alive",
          std::string("{\"tick\":") + std::to_string(t) +
          ",\"is_connected\":" + (is_connected_ ? "true" : "false") +
          ",\"timer_reset_count\":" + std::to_string(g_timer_reconnect_reset_count.load()) +
          ",\"reconnect_cb_count\":" + std::to_string(g_reconnect_cb_count.load()) +
          ",\"tcp_disconnect_count\":" + std::to_string(g_tcp_disconnect_count.load()) + "}");
      }
    }
    // #endregion
    // 🚀 [추가] TCP 및 DB 연결 상태 퍼블리시 (메인 서버 끊김에 상관없이 계속 전송되도록 최상단 배치)
    {
        bool main_c = (is_connected_ && tcp_client_->isConnected());
        bool db_c   = db_client_ && db_client_->isConnected();

        std_msgs::msg::String conn_msg;
        conn_msg.data = "{\"main\": " + std::string(main_c ? "true" : "false") + 
                        ", \"db\": " + std::string(db_c ? "true" : "false") + "}";
        connection_status_pub_->publish(conn_msg);
    }

    // [SPAT] kiapidb.public.spat_data 실시간 신호 데이터 쿼리 및 ROS 2 토픽 퍼블리시
    if (db_client_) {
        static auto last_spat_fetch = std::chrono::steady_clock::now();
        auto now_spat = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::milliseconds>(now_spat - last_spat_fetch).count() >= 100) { // 10 Hz (0.1s)
            last_spat_fetch = now_spat;
            auto spat_list = db_client_->fetchLatestSpatData();
            if (!spat_list.empty()) {
                traffic_light_msgs::msg::TrafficLight tl_msg;
                static uint64_t spat_seq = 0;
                tl_msg.header.msg_seq = ++spat_seq;
                tl_msg.header.time_stamp = getCurrentUtcTimeMillis();

                // Group spat records by (node_id, direction_code)
                struct Key {
                    int64_t node_id;
                    int dir_code;
                    bool operator<(const Key& o) const {
                        if (node_id != o.node_id) return node_id < o.node_id;
                        return dir_code < o.dir_code;
                    }
                };

                std::map<Key, std::pair<uint16_t, uint16_t>> spat_combined; // key -> (mask, max_rem_time)

                for (const auto& rec : spat_list) {
                    if (rec.node_id < 1000000001 || rec.node_id > 1000000003) continue;

                    Key key{rec.node_id, rec.direction_code};
                    auto& item = spat_combined[key];

                    uint16_t cur_mask = 0;
                    if (rec.traffic_light == 1) { // 1: STR (직진 신호등)
                        if (rec.signal_state == 1) cur_mask = 1;       // Red
                        else if (rec.signal_state == 2) cur_mask = 2;  // Yellow
                        else if (rec.signal_state == 3 || rec.signal_state == 6) cur_mask = 8; // Green
                    } else if (rec.traffic_light == 2) { // 2: LEFT (좌회전 신호등)
                        if (rec.signal_state == 1) cur_mask = 1;       // Red
                        else if (rec.signal_state == 2) cur_mask = 2;  // Yellow
                        else if (rec.signal_state == 3 || rec.signal_state == 6) cur_mask = 4; // Left Arrow
                    }

                    item.first |= cur_mask;
                    if (rec.remain_time > 0 && rec.remain_time < 255) {
                        uint16_t rem_sec = static_cast<uint16_t>(rec.remain_time);
                        if (rem_sec > item.second) item.second = rem_sec;
                    }
                }

                for (const auto& kv : spat_combined) {
                    traffic_light_msgs::msg::TL tl;
                    tl.tl_id = static_cast<uint16_t>(kv.first.node_id % 65535);
                    tl.status_mask = kv.second.first;
                    tl.remaining_time = kv.second.second;
                    tl.position.latitude = static_cast<double>(kv.first.node_id);
                    tl.position.longitude = static_cast<double>(kv.first.dir_code);
                    tl.orientation.heading = static_cast<float>(kv.first.dir_code);
                    tl_msg.tl_info.tl.push_back(tl);
                }
                tl_msg.tl_info.number_of_tl = static_cast<uint16_t>(tl_msg.tl_info.tl.size());
                traffic_light_pub_->publish(tl_msg);
            }
        }
    }

    // [2026-08-10 Modification Log]: DB 연결 순간 단절 시 자동 백그라운드 재연결 시도
    if (db_client_ && !db_client_->isConnected()) {
        static auto last_db_reconnect_try = std::chrono::steady_clock::now();
        auto now_db = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::seconds>(now_db - last_db_reconnect_try).count() >= 5) {
            last_db_reconnect_try = now_db;
            if (db_client_->connect()) {
                RCLCPP_INFO(this->get_logger(), "[DbClient] Auto-reconnected to PostgreSQL DB successfully.");
                addEventLog("PostgreSQL DB Auto-Reconnected");
            }
        }
    }

    // 메인 서버 연결 상태 확인 (메인 서버가 끊겼을 때만 return)
    if (!is_connected_ || !tcp_client_->isConnected()) {
      if (is_connected_) {
        addEventLog("Main Server Disconnected");
      }
      is_connected_ = false;
      // #region agent log
      {
        const uint64_t n = ++g_timer_reconnect_reset_count;
        if (n <= 5 || (n % 50) == 0) {
          agent_dbg("A", "connect_node.cpp:timer_callback:reconnect_reset",
              "timer_callback reset reconnect_timer while disconnected",
              std::string("{\"timer_reset_count\":") + std::to_string(n) +
              ",\"reconnect_cb_count\":" + std::to_string(g_reconnect_cb_count.load()) +
              ",\"tcp_ok\":" + (tcp_client_->isConnected() ? "true" : "false") + "}");
        }
      }
      // #endregion
      reconnect_timer_->reset();
      return; 
    }

    // 정상 데이터 publish (메인 서버에서 받아온 리스트들)
    std::map<uint8_t, Registration_Request> reg_devices;
    {
        std::lock_guard<std::mutex> lock(db_sync_mutex_);
        reg_devices = registered_devices_;
    }
    {
        std::lock_guard<std::mutex> lock(vehicle_mutex_);
        purgeAndConvert(vehicle_map_, vehicle_last_update_, vehicle_list_);
    }
    {
        std::lock_guard<std::mutex> lock(infra_mutex_);
        purgeAndConvert(infra_map_, infra_last_update_, infra_list_);
    }
    vehicle_pub_->publish(vehicle_to_ros_msg(vehicle_list_, reg_devices));
    infra_pub_->publish(infra_to_ros_msg(infra_list_, reg_devices));

    // 🚀 [수정] 원격제어 요청(Msg 160) 및 응답(Msg 161) 데이터 동기화
    // 🚀 [수정] 원격제어 요청(Msg 160) 및 응답(Msg 161) 데이터 동기화 (TTL 90초)
    {
        std::lock_guard<std::mutex> lock(teleop_req_mutex_);
        purgeAndConvert(teleop_req_map_, teleop_req_last_update_, teleop_req_list_, 90);
    }
    {
        std::lock_guard<std::mutex> lock(teleop_res_mutex_);
        purgeAndConvert(teleop_res_map_, teleop_res_last_update_, teleop_res_list_, 90);
    }

    // 🚀 [2026-08-21 Modification Log]: 통신 장애 및 팝업 대기 타임아웃 처리
    // - Mode 1 (팝업 승인 대기): POPUP_PENDING_TIMEOUT_SEC (60초)
    // - Mode 2 (원격 제어 주행 중): COMM_LOSS_TIMEOUT_SEC (10초)
    {
        auto now = std::chrono::steady_clock::now();
        std::lock_guard<std::mutex> lock_res(teleop_res_mutex_);
        std::lock_guard<std::mutex> lock_veh(vehicle_mutex_);

        for (auto& [v_id, res_data] : teleop_res_map_) {
            uint8_t current_teleop = res_data.path_info.teleoperation;
            if (current_teleop == 1 || current_teleop == 2) {
                auto last_it = vehicle_last_update_.find(v_id);
                double diff_sec = 0.0;
                double timeout_limit = (current_teleop == 1) ? POPUP_PENDING_TIMEOUT_SEC : COMM_LOSS_TIMEOUT_SEC;
                if (last_it != vehicle_last_update_.end()) {
                    diff_sec = std::chrono::duration<double>(now - last_it->second).count();
                } else {
                    diff_sec = timeout_limit + 1.0;
                }

                if (diff_sec > timeout_limit) {
                    RCLCPP_WARN(this->get_logger(),
                        "[SessionManager] Vid %d %s (%.1fs > %.1fs). Force state 3 (Terminated).",
                        v_id,
                        (current_teleop == 1 ? "Popup Pending Timeout" : "Comm Loss"),
                        diff_sec, timeout_limit);

                    // 1. 상태 3번 (종료 / Terminated) 강제 전환 (node_v22 KillVehicleProc 연동)
                    res_data.path_info.teleoperation = 3;
                    teleop_res_last_update_[v_id] = now;

                    // 2. 퍼블리시용 List 동기화
                    for (auto& res : teleop_res_list_) {
                        if (res.path_info.vehicle_id == v_id) {
                            res.path_info.teleoperation = 3;
                            break;
                        }
                    }

                    // 3. DB 및 이벤트 로그 기록
                    if (db_client_ && db_client_->isConnected()) {
                        db_client_->logTeleopResponse(res_data, "비정상종료 (통신단절 5초 초과 - 3번 종료 전환)");
                    }
                    addEventLog("Abnormal Terminated: Vehicle " + std::to_string(v_id) + " (Comm Loss > 5s -> Terminated 3)");

                    // 4. ROS2 토픽을 즉시 발행하여 UI, 관제, DB, 모델 노드에 3번(종료) 전파
                    teleop_res_pub_->publish(teleop_response_to_ros_msg(teleop_res_list_));

                    // 5. [2026-08-10 Modification Log]: 11번(ServiceInfo) 종료(3번) 패킷 생성 & 송신 큐/DB/GUI 토픽(/server/service_info) 전파
                    ServiceInfo_Transmit term_service_struct{};
                    term_service_struct.header.msg_id = 182;
                    term_service_struct.header.msg_seq = service_info_seq_;
                    service_info_seq_ = (service_info_seq_ + 1) % 256;
                    term_service_struct.header.msg_length = sizeof(ServiceInfo_Transmit::PathInfo);
                    term_service_struct.header.time_stamp = getCurrentUtcTimeMillis();

                    term_service_struct.path_info.vehicle_id = v_id;
                    term_service_struct.path_info.teleoperation = 3;
                    term_service_struct.path_info.waypoint_array.number_of_waypoint = 0;

                    {
                        std::lock_guard<std::mutex> lock_svc(service_info_mutex_);
                        // [2026-08-10 Modification Log]: 통신 단절 시 묵은 과거 패킷들을 청소하고 3번 종료 패킷을 1순위로 적재 & 5초 래치 활성화
                        while (!service_info_queue_.empty()) {
                            service_info_queue_.pop();
                        }
                        service_info_queue_.push(term_service_struct);
                        zero_wp_start_time_map_[v_id] = now;
                        term_3_hold_timer_map_[v_id] = now;
                        term_3_pkt_cache_map_[v_id] = term_service_struct;
                    }
                    if (!service_info_thread_running_) startServiceInfoSendingThread();

                    if (db_client_ && db_client_->isConnected()) {
                        db_client_->logServiceInfo(term_service_struct);
                    }

                    // GUI Monitor 11번 탭 상태 3번(Terminated) 즉시 반영용 ROS2 토픽 발행
                    if (service_info_pub_) {
                        service_info_msgs::msg::ServiceInfoTransmit ros_svc_msg;
                        ros_svc_msg.header.msg_id = 182;
                        ros_svc_msg.header.msg_seq = term_service_struct.header.msg_seq;
                        ros_svc_msg.header.time_stamp = term_service_struct.header.time_stamp;

                        service_info_msgs::msg::PathInfo pi;
                        pi.vehicle_id = v_id;
                        pi.teleoperation = 3;
                        pi.waypoint_array.number_of_waypoint = 0;
                        ros_svc_msg.path_info.push_back(pi);

                        service_info_pub_->publish(ros_svc_msg);
                    }

                    // 7번 Display 캐시에서도 해당 차량 과거 잔류 데이터 정리
                    {
                        std::lock_guard<std::mutex> lock_disp(display_mutex_);
                        auto& veh_vec = shared_struct_display_data_.display_info.vehicle;
                        veh_vec.erase(
                            std::remove_if(veh_vec.begin(), veh_vec.end(),
                                [v_id](const auto& veh) { return veh.vehicle_id == v_id; }),
                            veh_vec.end()
                        );
                        shared_struct_display_data_.display_info.number_of_vehicles = static_cast<uint16_t>(veh_vec.size());
                    }
                }
            }
        }
    }

    std::vector<Teleop_Request> ready_req_list;
    {
        std::lock_guard<std::mutex> lock(teleop_req_mutex_);
        for (const auto& req : teleop_req_list_) {
            uint8_t v_id = req.teleoperation_info.vehicle_id;
            if (!teleop_ready_map_[v_id]) {
                teleop_ready_map_[v_id] = true;
                addEventLog("Teleop Accepted: Vehicle " + std::to_string(v_id));
            }
            if (teleop_done_services_.find(v_id) == teleop_done_services_.end()) {
                // Inserted even on failure so a bad name does not abort timer_callback every tick.
                teleop_done_services_[v_id] = nullptr;
                try {
                    // ROS name tokens must not start with a digit, hence the "vehicle_" prefix.
                    teleop_done_services_[v_id] = create_service<path_evaluation_srvs::srv::ModelEvaluation>(
                        "/server/teleoperation/vehicle_" + std::to_string(v_id) + "/done",
                        [this, v_id](const std::shared_ptr<path_evaluation_srvs::srv::ModelEvaluation::Request> request,
                                     std::shared_ptr<path_evaluation_srvs::srv::ModelEvaluation::Response> response) {
                            teleopDoneCallback(v_id, request, response);
                        });
                } catch (const std::exception& e) {
                    RCLCPP_ERROR(this->get_logger(), "Failed to create teleop done service for vehicle %d: %s", v_id, e.what());
                }
            }
            ready_req_list.push_back(req);
        }
    }
    teleop_req_pub_->publish(teleop_request_to_ros_msg(ready_req_list));

    // 🚀 [추가] Response 토픽도 10Hz로 주기적 발행하여 모델 노드가 놓치지 않게 함
    std::vector<Teleop_Response> current_res_list;
    {
        std::lock_guard<std::mutex> lock(teleop_res_mutex_);
        current_res_list = teleop_res_list_;
    }
    teleop_res_pub_->publish(teleop_response_to_ros_msg(current_res_list));

    // Hz 계산 (1초 주기) — TCP RX와 공유 map은 mutex 하에서만 갱신
    auto now_steady = std::chrono::steady_clock::now();
    double dt = std::chrono::duration<double>(now_steady - last_hz_time_).count();
    if (dt >= 1.0) {
        {
            std::lock_guard<std::mutex> lock(vehicle_mutex_);
            for (auto& [id, count] : vehicle_rx_count_) {
                vehicle_hz_map_[id] = count / dt;
                count = 0;
            }
        }
        {
            std::lock_guard<std::mutex> lock(infra_mutex_);
            for (auto& [id, count] : infra_rx_count_) {
                infra_hz_map_[id] = count / dt;
                count = 0;
            }
        }
        last_hz_time_ = now_steady;
    }

    // 대시보드 출력
    printDashboard();
  }
  catch (const std::exception &e) {
    RCLCPP_ERROR(this->get_logger(), "Exception in timer_callback: %s", e.what());
  }
  catch (...) {
    RCLCPP_ERROR(this->get_logger(), "Unknown exception in timer_callback");
  }
}

//*************************************TCP 수신 Thread(통합)*************************************
void ConnectNode::startTcpReceiveThread()
{
    if (tcp_recv_thread_running_) return;
    tcp_recv_thread_running_ = true;

    tcp_recv_thread_ = std::thread([this]() {
        RCLCPP_INFO(this->get_logger(), "TCP receive thread started");

        std::vector<uint8_t> recv_buffer(8192);
        size_t buffer_offset = 0;

        try {
            while (rclcpp::ok() && tcp_recv_thread_running_) {
                if (!tcp_client_->isConnected()) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    continue;
                }



                size_t available = recv_buffer.size() - buffer_offset;
                if (available < 1024) recv_buffer.resize(recv_buffer.size() + 4096);

                ssize_t received = tcp_client_->recvRaw(&recv_buffer[buffer_offset], available);
                if (received <= 0) {
                    if (received == 0 || (received < 0 && errno != EAGAIN && errno != EWOULDBLOCK)) {
                        if (is_connected_) {
                            RCLCPP_WARN(this->get_logger(), "[TCP Recv Thread] Main Server Disconnected (received=%zd). Triggering 5s auto-reconnect timer.", received);
                            addEventLog("Main Server Disconnected");
                        }
                        // #region agent log
                        {
                            const uint64_t n = ++g_tcp_disconnect_count;
                            agent_dbg("C", "connect_node.cpp:tcp_recv:disconnect",
                                "TCP recv detected disconnect; resetting reconnect_timer from bg thread",
                                std::string("{\"tcp_disconnect_count\":") + std::to_string(n) +
                                ",\"received\":" + std::to_string(static_cast<long long>(received)) +
                                ",\"errno\":" + std::to_string(errno) +
                                ",\"timer_reset_count\":" + std::to_string(g_timer_reconnect_reset_count.load()) +
                                ",\"reconnect_cb_count\":" + std::to_string(g_reconnect_cb_count.load()) + "}");
                        }
                        // #endregion
                        tcp_client_->disconnect();
                        is_connected_ = false;
                        reconnect_timer_->reset();
                        buffer_offset = 0;
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(500));
                    continue;
                }

                buffer_offset += received;
                size_t parse_offset = 0;

                while (buffer_offset - parse_offset >= sizeof(Header)) {
                    Header hdr{};
                    size_t off = parse_offset;

                    // Header 읽기 (리틀엔디안 그대로)
                    hdr.msg_id  = recv_buffer[off++];
                    hdr.msg_seq = recv_buffer[off++];
                    std::memcpy(&hdr.msg_length, &recv_buffer[off], sizeof(hdr.msg_length));
                    off += sizeof(hdr.msg_length);
                    std::memcpy(&hdr.time_stamp, &recv_buffer[off], sizeof(hdr.time_stamp));
                    off += sizeof(hdr.time_stamp);

                    // [추가] 엄격한 유효성 검사 (Ghost Message 차단)
                    bool is_valid_id = (hdr.msg_id == 132 || hdr.msg_id == 142 || hdr.msg_id == 160 || hdr.msg_id == 161);

                    bool is_valid_length = true;
                    if (hdr.msg_length == 0 || hdr.msg_length > 4096) {
                        is_valid_length = false;
                    }

                    // 160번과 161번은 크기가 고정되어 있으므로, 예상 크기와 다르면 가짜 데이터로 간주
                    if (hdr.msg_id == 160 && hdr.msg_length != (sizeof(Teleop_Request) - sizeof(Header))) {
                        is_valid_length = false;
                    }
                    if (hdr.msg_id == 161 && hdr.msg_length != (sizeof(Teleop_Response) - sizeof(Header))) {
                        is_valid_length = false;
                    }

                    // ID가 모르는 값이거나 길이가 이상하면 1바이트만 밀어서 다음 헤더를 찾음
                    if (!is_valid_id || !is_valid_length) {
                        // 너무 많은 WARN 로그 방지를 위해 디버그 레벨로 변경하는 것도 좋습니다.
                        // RCLCPP_WARN(this->get_logger(), "Invalid packet found (ID: %d, Len: %d), shifting 1 byte", hdr.msg_id, hdr.msg_length);
                        parse_offset += 1;
                        continue;
                    }

                    size_t full_size = sizeof(Header) + hdr.msg_length;
                    if (buffer_offset - parse_offset < full_size) break;

                    std::vector<uint8_t> one_msg(
                        recv_buffer.begin() + parse_offset,
                        recv_buffer.begin() + parse_offset + full_size
                    );

                    switch (hdr.msg_id) {
                        case 132: { // VehicleInfo
                            VehicleInfo_Transmit msg{};
                            msg.header = hdr;
                            size_t offset = sizeof(Header);

                            msg.vehicle_info.vehicle_id = one_msg[offset]; offset += sizeof(msg.vehicle_info.vehicle_id);

                            auto& motion = msg.vehicle_info.vehicle_status.motion;
                            motion.navsat = one_msg[offset]; offset += sizeof(motion.navsat);
                            motion.velocity.kph = one_msg[offset]; offset += sizeof(motion.velocity.kph);
                            motion.velocity.mps = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);

                            motion.position.x = *reinterpret_cast<const int32_t*>(&one_msg[offset]); offset += sizeof(int32_t);
                            motion.position.y = *reinterpret_cast<const int32_t*>(&one_msg[offset]); offset += sizeof(int32_t);
                            motion.position.z = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);

                            motion.orientation.heading = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);

                            motion.acceleration.x = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                            motion.acceleration.y = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                            motion.acceleration.z = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);

                            motion.rotation_rate.x = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                            motion.rotation_rate.y = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                            motion.rotation_rate.z = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);

                            auto& inner = msg.vehicle_info.vehicle_status.inner_parts;
                            inner.transmission_gear = one_msg[offset]; offset += sizeof(inner.transmission_gear);
                            inner.signal_light = one_msg[offset]; offset += sizeof(inner.signal_light);

                            inner.steer.angle = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                            inner.steer.torque = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);

                            inner.pedal.accel = one_msg[offset]; offset += sizeof(inner.pedal.accel);
                            inner.pedal.brake = one_msg[offset]; offset += sizeof(inner.pedal.brake);

                            msg.vehicle_info.object_array.number_of_objects = *reinterpret_cast<const uint16_t*>(&one_msg[offset]);
                            offset += sizeof(uint16_t);

                            size_t num_objs = msg.vehicle_info.object_array.number_of_objects;
                            if (offset + num_objs * sizeof(VehicleInfo_Object) > one_msg.size()) {
                                RCLCPP_WARN(this->get_logger(), "[VehicleInfo] Corrupted object array: num_objects %zu exceeds packet size %zu", num_objs, one_msg.size());
                                break;
                            }
                            msg.vehicle_info.object_array.object.resize(num_objs);

                            for (size_t j = 0; j < msg.vehicle_info.object_array.number_of_objects; ++j) {
                                auto& obj = msg.vehicle_info.object_array.object[j];
                                obj.id = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);
                                obj.age = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);
                                obj.score = one_msg[offset]; offset += sizeof(uint8_t);
                                obj.type  = one_msg[offset]; offset += sizeof(uint8_t);

                                obj.size.width  = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);
                                obj.size.depth  = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);
                                obj.size.height = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);

                                obj.position.x = *reinterpret_cast<const int32_t*>(&one_msg[offset]); offset += sizeof(int32_t);
                                obj.position.y = *reinterpret_cast<const int32_t*>(&one_msg[offset]); offset += sizeof(int32_t);
                                obj.position.z = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);

                                obj.orientation.heading = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);

                                obj.linear_vel.x = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                                obj.linear_vel.y = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                                obj.linear_vel.z = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);

                                obj.rotation_rate.x = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                                obj.rotation_rate.y = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                                obj.rotation_rate.z = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                            }

                            std::lock_guard<std::mutex> lock(vehicle_mutex_);
                            vehicle_map_[msg.vehicle_info.vehicle_id] = msg;
                            vehicle_last_update_[msg.vehicle_info.vehicle_id] = std::chrono::steady_clock::now();
                            vehicle_rx_count_[msg.vehicle_info.vehicle_id]++;
                            vehicle_speed_mps_map_[msg.vehicle_info.vehicle_id] = static_cast<double>(motion.velocity.mps) * 0.01;

                             RCLCPP_INFO(this->get_logger(),
                                         "[05_VehicleInfo_Transmit] msg_id=%d seq=%d vehicle_id=%d objects=%u",
                                         msg.header.msg_id,
                                         msg.header.msg_seq,
                                         msg.vehicle_info.vehicle_id,
                                         msg.vehicle_info.object_array.number_of_objects);
                            break;
                        }

                        case 142: { // InfraInfo
                            InfraInfo_Transmit msg{};
                            msg.header = hdr;
                            size_t offset = sizeof(Header);

                            msg.infra_info.infra_id = one_msg[offset]; offset += sizeof(msg.infra_info.infra_id);
                            msg.infra_info.object_array.number_of_objects = *reinterpret_cast<const uint16_t*>(&one_msg[offset]);
                            offset += sizeof(uint16_t);

                            size_t num_infra_objs = msg.infra_info.object_array.number_of_objects;
                            if (offset + num_infra_objs * sizeof(InfraInfo_Object) > one_msg.size()) {
                                RCLCPP_WARN(this->get_logger(), "[InfraInfo] Corrupted object array: num_objects %zu exceeds packet size %zu", num_infra_objs, one_msg.size());
                                break;
                            }
                            msg.infra_info.object_array.object.resize(num_infra_objs);

                            for (size_t j = 0; j < msg.infra_info.object_array.number_of_objects; ++j) {
                                auto& obj = msg.infra_info.object_array.object[j];
                                obj.id = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);
                                obj.age = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);
                                obj.score = one_msg[offset]; offset += sizeof(uint8_t);
                                obj.type  = one_msg[offset]; offset += sizeof(uint8_t);

                                obj.size.width  = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);
                                obj.size.depth  = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);
                                obj.size.height = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);

                                obj.position.x = *reinterpret_cast<const int32_t*>(&one_msg[offset]); offset += sizeof(int32_t);
                                obj.position.y = *reinterpret_cast<const int32_t*>(&one_msg[offset]); offset += sizeof(int32_t);
                                obj.position.z = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);

                                obj.orientation.heading = *reinterpret_cast<const uint16_t*>(&one_msg[offset]); offset += sizeof(uint16_t);

                                obj.linear_vel.x = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                                obj.linear_vel.y = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                                obj.linear_vel.z = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);

                                obj.rotation_rate.x = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                                obj.rotation_rate.y = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                                obj.rotation_rate.z = *reinterpret_cast<const int16_t*>(&one_msg[offset]); offset += sizeof(int16_t);
                            }

                            std::lock_guard<std::mutex> lock(infra_mutex_);
                            infra_map_[msg.infra_info.infra_id] = msg;
                            infra_last_update_[msg.infra_info.infra_id] = std::chrono::steady_clock::now();
                            infra_rx_count_[msg.infra_info.infra_id]++;

                             RCLCPP_INFO(this->get_logger(),
                                         "[06_InfraInfo_Transmit] msg_id=%d seq=%d infra_id=%d objects=%u",
                                         msg.header.msg_id,
                                         msg.header.msg_seq,
                                         msg.infra_info.infra_id,
                                         msg.infra_info.object_array.number_of_objects);
                            break;
                        }
                        case 160: { // Teleop_Request
                            if (one_msg.size() < sizeof(Teleop_Request)) {
                                RCLCPP_WARN(this->get_logger(), "Msg 160 is too short! size: %zu", one_msg.size());
                                break;
                            }

                            Teleop_Request msg{};
                            std::memcpy(&msg, one_msg.data(), sizeof(Teleop_Request));
                            handleTeleopRequest(msg);
                            
                            break;
                        }
                        
                        case 161: { // Teleop_Response
                            if (one_msg.size() < sizeof(Teleop_Response)) {
                                RCLCPP_WARN(this->get_logger(), "Msg 161 size too short: %zu", one_msg.size());
                                break;
                            }

                            Teleop_Response msg{};
                            std::memcpy(&msg, one_msg.data(), sizeof(Teleop_Response));
                            uint8_t v_id = msg.path_info.vehicle_id;
                            uint8_t incoming_teleop = msg.path_info.teleoperation;
                            bool ignore_msg = false;
                            std::string ignore_reason = "none";
                            int saved_teleop_for_log = -1;

                            {
                                std::lock_guard<std::mutex> lock_req(teleop_req_mutex_);
                                std::lock_guard<std::mutex> lock_res(teleop_res_mutex_);
                                std::lock_guard<std::mutex> lock_svc(service_info_mutex_);
                                auto now = std::chrono::steady_clock::now();

                                auto res_it = teleop_res_map_.find(v_id);
                                if (res_it != teleop_res_map_.end()) {
                                    uint8_t saved_teleop = res_it->second.path_info.teleoperation;
                                    saved_teleop_for_log = saved_teleop;

                                    if ((saved_teleop == 1 || saved_teleop == 2) && incoming_teleop == 0) {
                                        ignore_msg = true;
                                        ignore_reason = "progress_to_timeout_filtered";
                                    } else if ((saved_teleop == 1 || saved_teleop == 2) && (incoming_teleop == 3 || incoming_teleop == 4)) {
                                        uint64_t session_start_ts = teleop_session_start_map_[v_id];
                                        if (session_start_ts > 0 && msg.header.time_stamp < session_start_ts) {
                                            ignore_msg = true;
                                            ignore_reason = "stale_end_state_before_session_anchor";
                                        }
                                    } else if ((saved_teleop == 3 || saved_teleop == 4) && incoming_teleop == 2) {
                                        auto req_it = teleop_req_last_update_.find(v_id);
                                        bool is_recent_request = false;
                                        if (req_it != teleop_req_last_update_.end()) {
                                            double diff_sec = std::chrono::duration<double>(now - req_it->second).count();
                                            is_recent_request = (diff_sec <= RE_REQUEST_GRACE_SEC);
                                        }
                                        if (!is_recent_request) {
                                            ignore_msg = true;
                                            ignore_reason = "stale_mode2_without_recent_request";
                                        }
                                    }
                                }

                                if (!ignore_msg) {
                                    teleop_res_map_[v_id] = msg;
                                    teleop_res_last_update_[v_id] = now;
                                    shared_teleop_res_map_[v_id] = msg;
                                    teleop_res_received_ = true;
                                    purgeAndConvert(teleop_res_map_, teleop_res_last_update_, teleop_res_list_, 90);
                                }
                            }

                            if (ignore_msg) {
                                RCLCPP_INFO(this->get_logger(),
                                    "[TeleopRes Ignore][TCP161] Vid %d saved:%d incoming:%d reason:%s",
                                    v_id, saved_teleop_for_log, incoming_teleop, ignore_reason.c_str());
                                break;
                            }

                            teleop_res_pub_->publish(teleop_response_to_ros_msg(teleop_res_list_));

                            RCLCPP_INFO(this->get_logger(),
                                        "[10_Teleop_Response] vehicle_id=%d seq=%d (Forced Teleop Status: %d)",
                                        v_id,
                                        msg.header.msg_seq,
                                        incoming_teleop);
                                        
                            addEventLog("RX: Teleop Res (V:" + std::to_string(v_id) + 
                                        ", Status:" + std::to_string(incoming_teleop) + ")");
                            sendTeleopPopupRequest(v_id);
                            break;
                        }

                        default:
                            break;
                    }

                    parse_offset += full_size;
                }

                // 버퍼 정리
                if (parse_offset > 0) {
                    std::memmove(&recv_buffer[0], &recv_buffer[parse_offset], buffer_offset - parse_offset);
                    buffer_offset -= parse_offset;
                }

                // Map → list 변환 (Mutex 보호 추가)
                {
                    std::lock_guard<std::mutex> lock(vehicle_mutex_);
                    purgeAndConvert(vehicle_map_, vehicle_last_update_, vehicle_list_);
                }
                {
                    std::lock_guard<std::mutex> lock(infra_mutex_);
                    purgeAndConvert(infra_map_, infra_last_update_, infra_list_);
                }
                {
                    std::lock_guard<std::mutex> lock(teleop_req_mutex_);
                    purgeAndConvert(teleop_req_map_, teleop_req_last_update_, teleop_req_list_, 90);
                }
                {
                    std::lock_guard<std::mutex> lock(teleop_res_mutex_);
                    purgeAndConvert(teleop_res_map_, teleop_res_last_update_, teleop_res_list_, 90);
                }
            }
        } catch (const std::exception &e) {
            RCLCPP_ERROR(this->get_logger(), "Exception in TCP receive thread: %s", e.what());
        }

        RCLCPP_INFO(this->get_logger(), "TCP receive thread stopped");
    });
}

void ConnectNode::handleTeleopRequest(const Teleop_Request& msg)
{
    uint8_t v_id = msg.teleoperation_info.vehicle_id;
    uint8_t status_val = msg.teleoperation_info.err_and_limit.status;
    auto now_steady = std::chrono::steady_clock::now();
    Teleop_Response mock_res{};

    {
        std::lock_guard<std::mutex> lock_req(teleop_req_mutex_);
        teleop_req_map_[v_id] = msg;
        teleop_req_last_update_[v_id] = now_steady;
        shared_teleop_req_map_[v_id] = msg;
        teleop_req_received_ = true;
    }

    {
        std::lock_guard<std::mutex> lock_veh(vehicle_mutex_);
        vehicle_last_update_[v_id] = now_steady;
    }

    // 중첩 락 순서 고정: teleop_req -> teleop_res -> service_info
    {
        std::lock_guard<std::mutex> lock_req(teleop_req_mutex_);
        std::lock_guard<std::mutex> lock_res(teleop_res_mutex_);
        std::lock_guard<std::mutex> lock_svc(service_info_mutex_);

        last_sent_service_teleop_status_.erase(v_id);
        zero_wp_start_time_map_.erase(v_id);

        mock_res.header = msg.header;
        mock_res.header.msg_id = 161;
        mock_res.path_info.vehicle_id = v_id;

        if (status_val == 255) {
            mock_res.path_info.teleoperation = 3;
        } else {
            uint64_t now_ms = getCurrentUtcTimeMillis();
            teleop_session_start_map_[v_id] = (now_ms > 100) ? (now_ms - 100) : now_ms;
            term_3_hold_timer_map_.erase(v_id);
            term_3_pkt_cache_map_.erase(v_id);
            zero_wp_start_time_map_.erase(v_id);
            mock_res.path_info.teleoperation = auto_accept_ ? 2 : 1;

            // 7번 Display 캐시 잔류 데이터 초기화
            {
                std::lock_guard<std::mutex> lock_disp(display_mutex_);
                auto& veh_vec = shared_struct_display_data_.display_info.vehicle;
                veh_vec.erase(
                    std::remove_if(veh_vec.begin(), veh_vec.end(),
                        [v_id](const auto& veh) { return veh.vehicle_id == v_id; }),
                    veh_vec.end()
                );
                shared_struct_display_data_.display_info.number_of_vehicles = static_cast<uint16_t>(veh_vec.size());
            }
        }

        teleop_res_map_[v_id] = mock_res;
        teleop_res_last_update_[v_id] = now_steady;
        shared_teleop_res_map_[v_id] = mock_res;
        teleop_res_received_ = true;
        purgeAndConvert(teleop_res_map_, teleop_res_last_update_, teleop_res_list_, 90);
    }

    teleop_res_pub_->publish(teleop_response_to_ros_msg(teleop_res_list_));

    if (db_client_ && db_client_->isConnected()) {
        db_client_->logTeleopResponse(
            mock_res,
            (status_val == 255) ? "Terminated (Status 255)"
                                : (auto_accept_ ? "Auto Accepted (Mode 2)" : "Requested (Mode 1)")
        );
    }

    if (status_val == 255) {
        RCLCPP_INFO(this->get_logger(), "!!! TERMINATION TRIGGERED by Vehicle %d (Status 255) !!!", v_id);
        addEventLog(">>> [TERMINATED] Vehicle " + std::to_string(v_id) + " (Forced Status 3 due to 255)");
    } else if (auto_accept_) {
        RCLCPP_INFO(this->get_logger(), "!!! AUTO ACCEPT TRIGGERED !!! Vehicle: %d, Status: 2", v_id);
        addEventLog(">>> [AUTO ACCEPT] Vehicle " + std::to_string(v_id) + " (Forced Status 2)");
    } else {
        RCLCPP_INFO(this->get_logger(), "!!! NEW TELEOP REQUEST REGISTERED !!! Vehicle: %d, Status: 1 (Pending Popup Approval)", v_id);
        addEventLog(">>> [NEW TELEOP REQUEST] Vehicle " + std::to_string(v_id) + " (Status 1: Pending Popup Approval)");
    }

    if (status_val != 255) {
        sendTeleopPopupRequest(v_id);
    }

    RCLCPP_INFO(this->get_logger(),
                "[08_Teleop_Request] vehicle_id=%d seq=%d",
                msg.teleoperation_info.vehicle_id,
                msg.header.msg_seq);
    addEventLog("RX: Teleop Req (V:" + std::to_string(v_id) + ", Seq:" + std::to_string(msg.header.msg_seq) + ")");
}

void ConnectNode::teleopDoneCallback(
    uint8_t v_id,
    const std::shared_ptr<path_evaluation_srvs::srv::ModelEvaluation::Request> request,
    std::shared_ptr<path_evaluation_srvs::srv::ModelEvaluation::Response> response)
{
    if (!request->evaluation_request) {
        response->evaluation_response = false;
        return;
    }

    // teleop_req_map_ is purged 90s after the last msg 160, so synthesize instead of copying.
    // Must be called without holding teleop_req/res mutexes (handleTeleopRequest locks them).
    Teleop_Request msg{};
    msg.header.msg_id = 160;
    msg.header.msg_length = sizeof(Teleop_Request);
    msg.header.time_stamp = getCurrentUtcTimeMillis();
    msg.teleoperation_info.vehicle_id = v_id;
    msg.teleoperation_info.err_and_limit.status = 255;

    RCLCPP_WARN(this->get_logger(), "[LOCAL DONE] Vehicle %d: injecting Teleop_Request status=255", v_id);
    addEventLog(">>> [LOCAL DONE] Vehicle " + std::to_string(v_id));
    handleTeleopRequest(msg);

    response->evaluation_response = true;
}

void ConnectNode::stopTcpReceiveThread()
{
    tcp_recv_thread_running_ = false;
    if (tcp_recv_thread_.joinable())
        tcp_recv_thread_.join();
}

//*************************************Display_Transmit 송신 스레드*************************************
void ConnectNode::displayInfoCallback(const display_info_msgs::msg::DisplayInfoTransmit::SharedPtr msg)
{
    Display_Transmit struct_display_data{};
    display_info_transmit_to_struct(*msg, struct_display_data, display_info_seq_);
    display_info_seq_ = (display_info_seq_ + 1) % 256;

    {
        std::lock_guard<std::mutex> lock(display_mutex_);
        shared_struct_display_data_ = struct_display_data;
    }

    if (!display_thread_running_) {
        startDisplaySendingThread();
    }
}

void ConnectNode::startDisplaySendingThread()
{
    if (display_thread_running_) return;
    display_thread_running_ = true;

    display_sending_thread_ = std::thread([this]() {
        RCLCPP_INFO(this->get_logger(), "Display sending thread started (10Hz Dedicated DB Conn)");

        rclcpp::Rate rate(10); // 10Hz 고정 주기 전송
        while (rclcpp::ok() && display_thread_running_) {
            Display_Transmit struct_display_copy{};
            {
                std::lock_guard<std::mutex> lock(display_mutex_);
                struct_display_copy = shared_struct_display_data_;
            }
            if (struct_display_copy.header.msg_id == 0) {
                struct_display_copy.header.msg_id = 152;
            }
            struct_display_copy.header.time_stamp = getCurrentUtcTimeMillis();

            if (db_client_ && db_client_->isConnected()) {
                bool send_success = db_client_->logDisplayInfo(struct_display_copy);
                if (send_success) {
                    RCLCPP_DEBUG(this->get_logger(),
                        "07_Display_Transmit logged to DB: msg_id=%d, msg_seq=%d",
                        struct_display_copy.header.msg_id,
                        struct_display_copy.header.msg_seq);
                } else {
                    RCLCPP_WARN_THROTTLE(this->get_logger(), *this->get_clock(), 5000,
                        "07_Display_Transmit DB log failed: %s", db_client_->getLastError().c_str());
                }
            }

            rate.sleep();
        }

        RCLCPP_INFO(this->get_logger(), "Display sending thread stopped");
    });
}

void ConnectNode::stopDisplaySendingThread()
{
    if (display_thread_running_) {
        display_thread_running_ = false;
        if (display_sending_thread_.joinable()) {
            display_sending_thread_.join();
        }
    }
}

//*************************************TeleopPopup_Request 송신 스레드(TODO: DB 구현)*************************************
// 9번 메세지
void ConnectNode::sendTeleopPopupRequest(uint8_t vehicle_id)
{
    // 1. 트리거 확인: 서버로부터 160(Teleop_Request)을 받은 적이 없으면 실행하지 않음
    if (!teleop_req_received_) 
    {
        return; 
    }

    // 2. 데이터 처리 시작
    TeleopPopup_Request struct_teleop_pop_data;
    Teleop_Request req_temp;
    Teleop_Response res_temp;

    {
        std::lock_guard<std::mutex> lock_req(teleop_req_mutex_);
        if (shared_teleop_req_map_.count(vehicle_id)) {
            req_temp = shared_teleop_req_map_[vehicle_id];
        } else {
            return;
        }
        
        // 🚀 status == 255 (원격지원 조기 종료)인 경우 팝업 요청 생성 및 DB 기록 차단
        if (req_temp.teleoperation_info.err_and_limit.status == 255) {
            return;
        }

        if (shared_teleop_res_map_.count(vehicle_id)) {
            res_temp = shared_teleop_res_map_[vehicle_id];
        } else {
            std::memset(&res_temp, 0, sizeof(res_temp));
        }
    }

    // 3. 데이터 병합 및 시퀀스 부여
    parse_teleop_request_popup_to_struct(req_temp, res_temp, struct_teleop_pop_data, tele_pop_seq_);

    // 4. 송신용 공유 변수에 저장
    {
        std::lock_guard<std::mutex> lock_pop(teleop_pop_mutex_);
        shared_teleop_pop_map_[vehicle_id] = struct_teleop_pop_data;
    }

    // 5. 요청하신 형식의 로그 출력
    RCLCPP_INFO(this->get_logger(),
        "[09_TeleopPopup_Request] msg_id=%d, msg_seq=%d, msg_length=%d",
        struct_teleop_pop_data.header.msg_id,
        struct_teleop_pop_data.header.msg_seq,
        struct_teleop_pop_data.header.msg_length);

    // 6. 상태 및 스레드 관리
    // 시퀀스 번호 증가 (0~255)
    tele_pop_seq_ = (tele_pop_seq_ + 1) % 256; 
    
    // 팝업 준비 완료 플래그 유지
    teleop_pop_received_ = true; 

    // 송신 스레드가 꺼져있다면 실행 (이미 실행 중이면 최신 데이터를 가져가서 송신함)
    if (!teleop_pop_thread_running_) 
    {
        startTeleopPopupSendingThread();
    }
}

void ConnectNode::startTeleopPopupSendingThread()
{
    teleop_pop_thread_running_ = true;

    teleop_pop_sending_thread_ = std::thread([this]() {
        RCLCPP_INFO(this->get_logger(), "TeleopPopup sending thread started");

        rclcpp::Rate rate(10); // 10Hz 송신
        while (rclcpp::ok() && teleop_pop_thread_running_) {

            std::map<uint8_t, TeleopPopup_Request> map_to_process;
            {
                std::lock_guard<std::mutex> lock(teleop_pop_mutex_);
                if (!shared_teleop_pop_map_.empty()) {
                    map_to_process.swap(shared_teleop_pop_map_);
                }
            }

            // DB 송신 및 상태 업데이트
            if (!map_to_process.empty() && db_client_ && db_client_->isConnected()) {
                for (auto const& [v_id, pop_req] : map_to_process) {
                    if (db_client_->logTeleopPopupRequest(pop_req)) {
                        RCLCPP_INFO(this->get_logger(), "[DB] TeleopPopup Logged for Vehicle %d", v_id);
                        addEventLog("DB Synced: TeleopPopup (V:" + std::to_string(v_id) + ")");
                    } else {
                        // 실패 시 다시 넣어서 재시도 (선택 사항)
                        std::lock_guard<std::mutex> lock(teleop_pop_mutex_);
                        shared_teleop_pop_map_[v_id] = pop_req;
                    }
                }
            }
            
            rate.sleep(); // 10Hz 유지
        }
        
        RCLCPP_INFO(this->get_logger(), "TeleopPopup sending thread stopped");
    });
}

void ConnectNode::stopTeleopPopupSendingThread()
{
    if (teleop_pop_thread_running_) {
        teleop_pop_thread_running_ = false;
        if (teleop_pop_sending_thread_.joinable()) {
            teleop_pop_sending_thread_.join();
        }
    }
}


void ConnectNode::serviceInfoCallback(const service_info_msgs::msg::ServiceInfoTransmit::SharedPtr msg)
{
    bool should_start_service_thread = false;
    for (const auto &path : msg->path_info) {
        uint8_t v_id = path.vehicle_id;
        uint8_t current_teleop = path.teleoperation;
        bool ignore_msg = false;
        uint16_t wp_count = static_cast<uint16_t>(path.waypoint_array.waypoint.size());
        std::string ignore_reason = "none";
        int saved_teleop_for_log = -1;
        bool should_publish_res = false;
        bool should_log_res_db = false;
        Teleop_Response updated_res{};
        bool should_log_service_db = false;
        ServiceInfo_Transmit struct_service_info_data{};

        // 중첩 락 순서 고정: teleop_req -> teleop_res -> service_info
        {
            std::lock_guard<std::mutex> lock_req(teleop_req_mutex_);
            std::lock_guard<std::mutex> lock_res(teleop_res_mutex_);
            std::lock_guard<std::mutex> lock_svc(service_info_mutex_);

            auto now = std::chrono::steady_clock::now();
            auto res_it = teleop_res_map_.find(v_id);
            if (res_it != teleop_res_map_.end()) {
                uint8_t saved_teleop = res_it->second.path_info.teleoperation;
                saved_teleop_for_log = saved_teleop;

                if ((saved_teleop == 1 || saved_teleop == 2) && (current_teleop == 0)) {
                    ignore_msg = true;
                    ignore_reason = "progress_to_timeout_filtered";
                } else if ((saved_teleop == 1 || saved_teleop == 2) && (current_teleop == 3 || current_teleop == 4)) {
                    uint64_t msg_ts = msg->header.time_stamp;
                    uint64_t session_start_ts = teleop_session_start_map_[v_id];
                    if (session_start_ts > 0 && msg_ts < session_start_ts) {
                        ignore_msg = true;
                        ignore_reason = "stale_end_state_before_session_anchor";
                    }
                } else if ((saved_teleop == 3 || saved_teleop == 4) && current_teleop == 2 && wp_count == 0) {
                    auto req_it = teleop_req_last_update_.find(v_id);
                    bool is_recent_request = false;
                    if (req_it != teleop_req_last_update_.end()) {
                        double diff_sec = std::chrono::duration<double>(now - req_it->second).count();
                        is_recent_request = (diff_sec <= RE_REQUEST_GRACE_SEC);
                    }
                    if (!is_recent_request) {
                        ignore_msg = true;
                        ignore_reason = "mode2_wp0_without_recent_rerequest";
                    } else {
                        RCLCPP_INFO(this->get_logger(),
                            "[TeleopRes Accept][ServiceInfo11] Vid %d saved:%d incoming:2 wp:0 reason:recent_rerequest",
                            v_id, saved_teleop);
                    }
                }

                if (!ignore_msg) {
                    res_it->second.path_info.teleoperation = current_teleop;
                    teleop_res_last_update_[v_id] = now;
                    shared_teleop_res_map_[v_id] = res_it->second;
                    updated_res = res_it->second;
                    should_publish_res = true;
                    should_log_res_db = true;

                    bool list_found = false;
                    for (auto& res : teleop_res_list_) {
                        if (res.path_info.vehicle_id == v_id) {
                            res.path_info.teleoperation = current_teleop;
                            list_found = true;
                            break;
                        }
                    }
                    if (!list_found) {
                        teleop_res_list_.push_back(res_it->second);
                    }
                }
            }

            if (!ignore_msg) {
                bool is_end_state_event = (current_teleop == 0) || (current_teleop == 3) || (current_teleop == 4);
                if (is_end_state_event) {
                    if (zero_wp_start_time_map_.find(v_id) == zero_wp_start_time_map_.end()) {
                        zero_wp_start_time_map_[v_id] = now;
                        RCLCPP_INFO(this->get_logger(),
                            "[11_ServiceInfo TX Opt] Vid %d End state (teleop=%d, n_wp=%d) hold timer started (%ds).",
                            v_id, current_teleop, wp_count, ZERO_WP_HOLD_SEC);
                    }

                    if (term_3_hold_timer_map_.find(v_id) == term_3_hold_timer_map_.end()) {
                        term_3_hold_timer_map_[v_id] = now;
                    }

                    auto elapsed_sec = std::chrono::duration_cast<std::chrono::seconds>(
                        now - zero_wp_start_time_map_[v_id]
                    ).count();

                    if (elapsed_sec > ZERO_WP_HOLD_SEC) {
                        ignore_msg = true;
                        ignore_reason = "end_state_hold_elapsed";
                    }
                } else {
                    if (zero_wp_start_time_map_.find(v_id) != zero_wp_start_time_map_.end()) {
                        zero_wp_start_time_map_.erase(v_id);
                        term_3_hold_timer_map_.erase(v_id);
                        term_3_pkt_cache_map_.erase(v_id);
                        RCLCPP_INFO(this->get_logger(),
                            "[11_ServiceInfo TX Opt] Vid %d resumed mode %d (n_wp=%d), hold timer reset.",
                            v_id, current_teleop, wp_count);
                    }
                }

                if (!ignore_msg) {
                    service_info_transmit_to_struct(path, struct_service_info_data, service_info_seq_);
                    service_info_seq_ = (service_info_seq_ + 1) % 256;

                    if (is_end_state_event) {
                        term_3_pkt_cache_map_[v_id] = struct_service_info_data;
                    }

                    service_info_queue_.push(struct_service_info_data);
                    while (service_info_queue_.size() > 10) {
                        service_info_queue_.pop();
                    }

                    should_log_service_db = true;
                    should_start_service_thread = !service_info_thread_running_;
                }
            }
        }

        if (ignore_msg) {
            RCLCPP_INFO(this->get_logger(),
                "[TeleopRes Ignore][ServiceInfo11] Vid %d saved:%d incoming:%d wp:%d reason:%s",
                v_id, saved_teleop_for_log, current_teleop, wp_count, ignore_reason.c_str());
            continue;
        }

        if (should_publish_res) {
            teleop_res_pub_->publish(teleop_response_to_ros_msg(teleop_res_list_));
            sendTeleopPopupRequest(v_id);
        }

        if (should_log_res_db && db_client_ && db_client_->isConnected()) {
            db_client_->logTeleopResponse(updated_res, current_teleop == 2 ? "In Progress (Mode 2)" : "Status Updated");
        }
        if (should_log_service_db && db_client_ && db_client_->isConnected()) {
            db_client_->logServiceInfo(struct_service_info_data);
        }
    }

    if (should_start_service_thread) {
        startServiceInfoSendingThread();
    }
}

void ConnectNode::startServiceInfoSendingThread()
{
    service_info_thread_running_ = true;

    service_info_sending_thread_ = std::thread([this]() {
        RCLCPP_INFO(this->get_logger(), "ServiceInfo sending thread started");
        rclcpp::Rate rate(10); 

        // 🚀 [해결] append 대신 사용할 직렬화 람다 정의
        auto append_to_buf = [](std::vector<uint8_t>& buf, const auto& data) {
            const uint8_t* ptr = reinterpret_cast<const uint8_t*>(&data);
            buf.insert(buf.end(), ptr, ptr + sizeof(data));
        };

        while (rclcpp::ok() && service_info_thread_running_) {

            // 🚀 [5초 래치 보강] TCP 연결 여부와 상관없이 5초 타이머가 동작 중인 3번 종료 패킷을 10Hz로 자동 적재 및 DB/TCP 전파
            {
                std::lock_guard<std::mutex> lock(service_info_mutex_);
                if (service_info_queue_.empty() && !term_3_hold_timer_map_.empty()) {
                    auto now = std::chrono::steady_clock::now();
                    std::vector<uint8_t> to_erase;
                    for (const auto& pair : term_3_hold_timer_map_) {
                        uint8_t v_id = pair.first;

                        // 🚀 [10번 메시지 동기화 검증] 10번 메시지(teleop_res_map_)의 최신 상태가 Mode 1/2(진행중)이면 3번 래치 즉시 해제/삭제
                        {
                            std::lock_guard<std::mutex> lock_res(teleop_res_mutex_);
                            auto res_it = teleop_res_map_.find(v_id);
                            if (res_it != teleop_res_map_.end()) {
                                uint8_t cur_mode = res_it->second.path_info.teleoperation;
                                if (cur_mode == 1 || cur_mode == 2) {
                                    to_erase.push_back(v_id);
                                    RCLCPP_INFO(this->get_logger(),
                                        "[11_ServiceInfo Latch 5s] Vid %d canceled: Teleop Response resumed mode %d.",
                                        v_id, cur_mode);
                                    continue;
                                }
                            }
                        }

                        auto elapsed_sec = std::chrono::duration_cast<std::chrono::seconds>(now - pair.second).count();
                        if (elapsed_sec <= TERM_3_HOLD_SEC) {
                            if (term_3_pkt_cache_map_.find(v_id) != term_3_pkt_cache_map_.end()) {
                                auto cached_pkt = term_3_pkt_cache_map_[v_id];
                                cached_pkt.header.msg_seq = service_info_seq_;
                                service_info_seq_ = (service_info_seq_ + 1) % 256;
                                cached_pkt.header.time_stamp = getCurrentUtcTimeMillis();
                                service_info_queue_.push(cached_pkt);

                                if (db_client_ && db_client_->isConnected()) {
                                    db_client_->logServiceInfo(cached_pkt);
                                }

                                RCLCPP_INFO(this->get_logger(),
                                    "[11_ServiceInfo Latch 5s] Vid %d Terminated (teleop=3) 10Hz Latch Active (%ld/%ds).",
                                    v_id, elapsed_sec, TERM_3_HOLD_SEC);
                            }
                        } else {
                            to_erase.push_back(v_id);
                        }
                    }
                    for (uint8_t erase_vid : to_erase) {
                        RCLCPP_INFO(this->get_logger(),
                            "[11_ServiceInfo Latch 5s] Vid %d Latch Finished (%ds completed). Erasing timer.", erase_vid, TERM_3_HOLD_SEC);
                        term_3_pkt_cache_map_.erase(erase_vid);
                        term_3_hold_timer_map_.erase(erase_vid);
                    }
                }
            }

            if (!tcp_client_->isConnected()) {
                if (is_connected_) {
                    RCLCPP_WARN(this->get_logger(), "Main Server Disconnected. Pausing ServiceInfo(11) TCP TX.");
                    is_connected_ = false;
                    // #region agent log
                    agent_dbg("C", "connect_node.cpp:service_info_tx:disconnect",
                        "ServiceInfo thread reset reconnect_timer from bg thread",
                        std::string("{\"timer_reset_count\":") + std::to_string(g_timer_reconnect_reset_count.load()) +
                        ",\"reconnect_cb_count\":" + std::to_string(g_reconnect_cb_count.load()) + "}");
                    // #endregion
                    reconnect_timer_->reset();
                }
                {
                    std::lock_guard<std::mutex> lock(service_info_mutex_);
                    while (!service_info_queue_.empty()) service_info_queue_.pop();
                }
                rate.sleep();
                continue;
            }

            while (true) {
                ServiceInfo_Transmit src{};
                {
                    std::lock_guard<std::mutex> lock(service_info_mutex_);
                    if (service_info_queue_.empty()) break;
                    src = service_info_queue_.front();
                    service_info_queue_.pop();
                }

                std::vector<uint8_t> buffer;
                buffer.resize(sizeof(Header)); 

                // 🚀 append 대신 정의한 람다 사용
                append_to_buf(buffer, src.path_info.vehicle_id);
                append_to_buf(buffer, src.path_info.teleoperation);

                uint16_t wp_count = static_cast<uint16_t>(src.path_info.waypoint_array.waypoint.size());
                append_to_buf(buffer, wp_count);

                for (size_t i = 0; i < src.path_info.waypoint_array.waypoint.size(); ++i) {
                    const auto& wp = src.path_info.waypoint_array.waypoint[i];
                    // RCLCPP_INFO(this->get_logger(),
                    //     "  [TX WP %zu] x=%d y=%d z=%d",
                    //     i, wp.x, wp.y, wp.z
                    // );

                    // 버퍼에 데이터 추가
                    append_to_buf(buffer, wp.x);
                    append_to_buf(buffer, wp.y);
                    append_to_buf(buffer, wp.z);
                }

                Header hdr;
                hdr.msg_id     = src.header.msg_id;
                hdr.msg_seq    = src.header.msg_seq;
                hdr.time_stamp = src.header.time_stamp;
                hdr.msg_length = buffer.size() - sizeof(Header);

                std::memcpy(buffer.data(), &hdr, sizeof(Header));

                // 🚀 HEX DUMP 로그
                // std::ostringstream oss;
                // oss << std::hex << std::setfill('0');
                // for (uint8_t b : buffer) {
                //     oss << std::setw(2) << static_cast<int>(b) << " ";
                // }
                // RCLCPP_INFO(this->get_logger(), "[TX HEX 11] Size=%zu\n%s", buffer.size(), oss.str().c_str());

                bool send_success = tcp_client_->sendData(buffer.data(), buffer.size());
                if (send_success) {
                    vehicle_last_tx_[src.path_info.vehicle_id] = std::chrono::steady_clock::now();
                    vehicle_last_tx_mid_[src.path_info.vehicle_id] = hdr.msg_id;
                    vehicle_last_tx_seq_[src.path_info.vehicle_id] = hdr.msg_seq;

                    RCLCPP_INFO(this->get_logger(), "[11_ServiceInfo] Send OK: msg_seq=%d, msg_length=%d", hdr.msg_seq, hdr.msg_length);
                    addEventLog("TX: ServiceInfo (V:" + std::to_string(src.path_info.vehicle_id) + ", Seq:" + std::to_string(hdr.msg_seq) + ")");
                }
            }
            rate.sleep();
        }
    });
}

void ConnectNode::stopServiceInfoSendingThread()
{
    if (service_info_thread_running_) {
        service_info_thread_running_ = false;
        if (service_info_sending_thread_.joinable()) {
            service_info_sending_thread_.join();
        }
    }
}



void ConnectNode::startDbSyncThread() {
    if (db_sync_thread_running_) return;
    db_sync_thread_running_ = true;
    db_sync_thread_ = std::thread(&ConnectNode::syncRegisteredDevices, this);
}

void ConnectNode::stopDbSyncThread() {
    db_sync_thread_running_ = false;
    if (db_sync_thread_.joinable()) {
        db_sync_thread_.join();
    }
}

void ConnectNode::syncRegisteredDevices() {
    RCLCPP_INFO(this->get_logger(), "DB Sync background thread started");
    while (rclcpp::ok() && db_sync_thread_running_) {
        if (!db_client_->isConnected()) {
            db_client_->connect();
        }

        if (db_client_->isConnected()) {
            auto devices = db_client_->getRegisteredDevices();
            auto dereg_devices = db_client_->getDeregisteredDevices();
            std::map<uint8_t, Registration_Request> new_registered_devices;
            for (const auto& dev : devices) {
                uint8_t id = (dev.device.type == 0x01) ? dev.config.vehicle.vehicle_id : dev.config.infra.infra_id;
                new_registered_devices[id] = dev;
            }

            std::vector<uint8_t> dereg_vids;
            {
                std::lock_guard<std::mutex> lock(db_sync_mutex_);
                // 1) 기존 등록 맵에 있었으나 새 등록 맵에서 제거된 차량 감지
                for (const auto& [id, old_dev] : registered_devices_) {
                    if (old_dev.device.type == 0x01) {
                        if (new_registered_devices.find(id) == new_registered_devices.end()) {
                            dereg_vids.push_back(id);
                        }
                    }
                }
                // 2) getDeregisteredDevices 목록에 명시된 차량도 추가 (중복 방지)
                for (const auto& dev : dereg_devices) {
                    if (dev.device.type == 0x01) {
                        uint8_t id = dev.config.vehicle.vehicle_id;
                        if (std::find(dereg_vids.begin(), dereg_vids.end(), id) == dereg_vids.end()) {
                            dereg_vids.push_back(id);
                        }
                    }
                }

                bool changed = (registered_devices_.size() != new_registered_devices.size());
                registered_devices_ = std::move(new_registered_devices);
                if (changed || registered_devices_.size() > 0) {
                    addEventLog("Database Synced: " + std::to_string(registered_devices_.size()) + " devices");
                }
            }

            // 🚀 [장치 등록 해제 처리]: 해당 차량의 원격지원 3번(종료) 전환 및 5초간 10Hz 전파 후 중단
            for (uint8_t v_id : dereg_vids) {
                auto now = std::chrono::steady_clock::now();
                bool should_terminate = false;
                Teleop_Response res_data{};

                {
                    std::lock_guard<std::mutex> lock_res(teleop_res_mutex_);
                    auto res_it = teleop_res_map_.find(v_id);
                    if (res_it != teleop_res_map_.end()) {
                        uint8_t cur_teleop = res_it->second.path_info.teleoperation;
                        if (cur_teleop == 1 || cur_teleop == 2) {
                            res_it->second.path_info.teleoperation = 3;
                            teleop_res_last_update_[v_id] = now;
                            res_data = res_it->second;
                            should_terminate = true;

                            for (auto& res : teleop_res_list_) {
                                if (res.path_info.vehicle_id == v_id) {
                                    res.path_info.teleoperation = 3;
                                    break;
                                }
                            }
                        }
                    }
                }

                if (should_terminate) {
                    RCLCPP_WARN(this->get_logger(),
                        "[DeviceManager] Vehicle %d Deregistered. Force state 3 (Terminated) & Start 5s Latch.", v_id);

                    // 1. DB 및 이벤트 로그 기록
                    if (db_client_ && db_client_->isConnected()) {
                        db_client_->logTeleopResponse(res_data, "장치등록해제 (3번 종료 전환)");
                    }
                    addEventLog("Device Deregistered: Vehicle " + std::to_string(v_id) + " -> Terminated 3");

                    // 2. ROS2 토픽 즉시 발행 (UI, 관제, Model Node에 3번 전파)
                    teleop_res_pub_->publish(teleop_response_to_ros_msg(teleop_res_list_));

                    // 3. 11번 (ServiceInfo) 종료(3번) 패킷 생성 & 5초 래치 타이머 등록
                    ServiceInfo_Transmit term_service_struct{};
                    term_service_struct.header.msg_id = 182;
                    term_service_struct.header.msg_seq = service_info_seq_;
                    service_info_seq_ = (service_info_seq_ + 1) % 256;
                    term_service_struct.header.msg_length = sizeof(ServiceInfo_Transmit::PathInfo);
                    term_service_struct.header.time_stamp = getCurrentUtcTimeMillis();

                    term_service_struct.path_info.vehicle_id = v_id;
                    term_service_struct.path_info.teleoperation = 3;
                    term_service_struct.path_info.waypoint_array.number_of_waypoint = 0;

                    {
                        std::lock_guard<std::mutex> lock_svc(service_info_mutex_);
                        while (!service_info_queue_.empty()) {
                            service_info_queue_.pop();
                        }
                        service_info_queue_.push(term_service_struct);
                        zero_wp_start_time_map_[v_id] = now;
                        term_3_hold_timer_map_[v_id] = now;
                        term_3_pkt_cache_map_[v_id] = term_service_struct;
                    }
                    if (!service_info_thread_running_) startServiceInfoSendingThread();

                    if (db_client_ && db_client_->isConnected()) {
                        db_client_->logServiceInfo(term_service_struct);
                    }

                    // GUI Monitor 11번 탭 상태 3번(Terminated) 즉시 반영용 ROS2 토픽 발행
                    if (service_info_pub_) {
                        service_info_msgs::msg::ServiceInfoTransmit ros_svc_msg;
                        ros_svc_msg.header.msg_id = 182;
                        ros_svc_msg.header.msg_seq = term_service_struct.header.msg_seq;
                        ros_svc_msg.header.time_stamp = term_service_struct.header.time_stamp;

                        service_info_msgs::msg::PathInfo pi;
                        pi.vehicle_id = v_id;
                        pi.teleoperation = 3;
                        pi.waypoint_array.number_of_waypoint = 0;
                        ros_svc_msg.path_info.push_back(pi);

                        service_info_pub_->publish(ros_svc_msg);
                    }

                    // 7번 Display 캐시에서도 해당 차량 과거 잔류 데이터 정리
                    {
                        std::lock_guard<std::mutex> lock_disp(display_mutex_);
                        auto& veh_vec = shared_struct_display_data_.display_info.vehicle;
                        veh_vec.erase(
                            std::remove_if(veh_vec.begin(), veh_vec.end(),
                                [v_id](const auto& veh) { return veh.vehicle_id == v_id; }),
                            veh_vec.end()
                        );
                        shared_struct_display_data_.display_info.number_of_vehicles = static_cast<uint16_t>(veh_vec.size());
                    }
                }
            }

            // 🚀 [추가] DB에서 원격제어 승인 응답(Status 2 등)이 있는지 확인
            auto responses = db_client_->getPendingTeleopResponses(last_processed_trs_index_);
            for (auto const& [idx, res] : responses) {
                uint8_t v_id = res.path_info.vehicle_id;
                bool ignore_msg = false;
                std::string ignore_reason = "none";
                int saved_teleop_for_log = -1;
                {
                    // 중첩 락 순서 고정: teleop_req -> teleop_res -> service_info
                    std::lock_guard<std::mutex> lock_req(teleop_req_mutex_);
                    std::lock_guard<std::mutex> lock_res(teleop_res_mutex_);
                    std::lock_guard<std::mutex> lock_svc(service_info_mutex_);
                    auto now = std::chrono::steady_clock::now();
                    uint8_t incoming_teleop = res.path_info.teleoperation;

                    auto current_it = teleop_res_map_.find(v_id);
                    if (current_it != teleop_res_map_.end()) {
                        uint8_t saved_teleop = current_it->second.path_info.teleoperation;
                        saved_teleop_for_log = saved_teleop;

                        if ((saved_teleop == 1 || saved_teleop == 2) && incoming_teleop == 0) {
                            ignore_msg = true;
                            ignore_reason = "progress_to_timeout_filtered";
                        } else if ((saved_teleop == 1 || saved_teleop == 2) && (incoming_teleop == 3 || incoming_teleop == 4)) {
                            uint64_t session_start_ts = teleop_session_start_map_[v_id];
                            if (session_start_ts > 0 && res.header.time_stamp < session_start_ts) {
                                ignore_msg = true;
                                ignore_reason = "stale_end_state_before_session_anchor";
                            }
                        } else if ((saved_teleop == 3 || saved_teleop == 4) && incoming_teleop == 2) {
                            auto req_it = teleop_req_last_update_.find(v_id);
                            bool is_recent_request = false;
                            if (req_it != teleop_req_last_update_.end()) {
                                double diff_sec = std::chrono::duration<double>(now - req_it->second).count();
                                is_recent_request = (diff_sec <= RE_REQUEST_GRACE_SEC);
                            }
                            if (!is_recent_request) {
                                ignore_msg = true;
                                ignore_reason = "stale_mode2_without_recent_request";
                            }
                        }
                    }

                    if (!ignore_msg) {
                        teleop_res_map_[v_id] = res;
                        teleop_res_last_update_[v_id] = now;
                        shared_teleop_res_map_[v_id] = res;
                        teleop_res_received_ = true;
                        addEventLog("DB Accepted: Vehicle " + std::to_string(v_id) + " (Status: " + std::to_string(res.path_info.teleoperation) + ")");
                    }
                }
                last_processed_trs_index_ = idx;

                if (ignore_msg) {
                    RCLCPP_INFO(this->get_logger(),
                        "[TeleopRes Ignore][DBPoll] Vid %d saved:%d incoming:%d reason:%s",
                        v_id, saved_teleop_for_log, res.path_info.teleoperation, ignore_reason.c_str());
                }

                // 즉시 차량에 응답 패킷이 날아가도록 퍼블리시 트리거 (timer_callback에서 처리됨)
            }
        }
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    RCLCPP_INFO(this->get_logger(), "DB Sync background thread stopped");
}

void ConnectNode::addEventLog(const std::string& log) {
    std::lock_guard<std::mutex> lock(event_log_mutex_);
    std::time_t now = std::time(nullptr);
    char buf[100];
    std::strftime(buf, sizeof(buf), "[%H:%M:%S] ", std::localtime(&now));
    
    std::string full_log = std::string(buf) + log;
    event_logs_.push_back(full_log);
    if (event_logs_.size() > 8) event_logs_.erase(event_logs_.begin());

    // Publish to ROS topic for GUI monitoring
    if (event_log_pub_) {
        std_msgs::msg::String ros_msg;
        ros_msg.data = full_log;
        event_log_pub_->publish(ros_msg);
    }
}

void ConnectNode::printDashboard() {
    auto now_steady = std::chrono::steady_clock::now();
    std::ostringstream oss;

    bool main_c = (is_connected_ && tcp_client_->isConnected());
    bool db_c   = db_client_ && db_client_->isConnected();

    // Snapshot shared maps under mutex so TCP RX cannot race with dashboard reads
    std::map<uint32_t, std::chrono::steady_clock::time_point> vehicle_last_update_snap;
    std::map<uint32_t, std::chrono::steady_clock::time_point> infra_last_update_snap;
    std::map<uint8_t, double> vehicle_hz_snap;
    std::map<uint8_t, double> infra_hz_snap;
    {
        std::lock_guard<std::mutex> lock(vehicle_mutex_);
        vehicle_last_update_snap = vehicle_last_update_;
        vehicle_hz_snap = vehicle_hz_map_;
    }
    {
        std::lock_guard<std::mutex> lock(infra_mutex_);
        infra_last_update_snap = infra_last_update_;
        infra_hz_snap = infra_hz_map_;
    }

    // oss << "\033[2J\033[H"; // Clear screen
    oss << "\033[1;34m==========================================================================\033[0m\033[K\n";
    oss << " [Network] Main: " << (main_c ? "\033[1;32m● ONLINE\033[0m" : "\033[1;31m○ OFFLINE\033[0m")
        << " | DB: " << (db_c ? "\033[1;32m● ONLINE\033[0m" : "\033[1;31m○ OFFLINE\033[0m") << "\033[K\n";
    oss << "\033[1;34m------------------------- [ Registered Devices ] -------------------------\033[0m\033[K\n";
    oss << " ID |   Number   |  Type   | RX(ID/Hz) | TX(ID/Sq) | Status  | Last RX \033[K\n";
    oss << "---+------------+---------+-----------+-----------+---------+---------\033[K\n";

    if (registered_devices_.empty()) {
        oss << " |                      (Waiting for Database Sync...)                    |\033[K\n";
    } else {
        std::lock_guard<std::mutex> lock(db_sync_mutex_);
        for (const auto& [id, dev] : registered_devices_) {
            std::string type_str = (dev.device.type == 0x01) ? "Vehicle" : "Infra";
            std::string v_num = (dev.device.type == 0x01) ? std::string(dev.config.vehicle.vehicle_number, 11) : "N/A";
            v_num.erase(std::find(v_num.begin(), v_num.end(), '\0'), v_num.end());

            // Get live status from snapshot maps
            std::string status = "\033[1;31mOFFLINE\033[0m";
            std::string last_rx_str = "   -  ";
            std::string rx_info = "  - / -   ";
            
            auto it_upd = (dev.device.type == 0x01) ? vehicle_last_update_snap.find(id) : infra_last_update_snap.find(id);
            auto it_hz = (dev.device.type == 0x01) ? vehicle_hz_snap.find(id) : infra_hz_snap.find(id);

            if (it_upd != (dev.device.type == 0x01 ? vehicle_last_update_snap.end() : infra_last_update_snap.end())) {
                double elapsed = std::chrono::duration<double>(now_steady - it_upd->second).count();
                if (elapsed < 10.0) {
                    status = "\033[1;32mONLINE \033[0m";
                }
                char buf[32];
                snprintf(buf, sizeof(buf), "%5.1fs", elapsed);
                last_rx_str = buf;

                double hz = (it_hz != (dev.device.type == 0x01 ? vehicle_hz_snap.end() : infra_hz_snap.end())) ? it_hz->second : 0.0;
                snprintf(buf, sizeof(buf), "%3d/%4.1f ", (dev.device.type == 0x01 ? 132 : 142), hz);
                rx_info = buf;
            }

            // TX Info
            std::string tx_info = "  - / -   ";
            auto it_tx_mid = vehicle_last_tx_mid_.find(id);
            auto it_tx_seq = vehicle_last_tx_seq_.find(id);
            if (it_tx_mid != vehicle_last_tx_mid_.end() && it_tx_seq != vehicle_last_tx_seq_.end()) {
                char buf[32];
                snprintf(buf, sizeof(buf), "%3d/%3d   ", it_tx_mid->second, it_tx_seq->second);
                tx_info = buf;
            }

            char row[256];
            snprintf(row, sizeof(row), " %2d | %-10s | %-7s | %s | %s | %s | %s |",
                     id, v_num.c_str(), type_str.c_str(), rx_info.c_str(), tx_info.c_str(), status.c_str(), last_rx_str.c_str());
            oss << row << "\033[K\n";
        }
    }

    oss << "\033[1;34m------------------------- [ Recent Important Events ] --------------------\033[0m\033[K\n";
    {
        std::lock_guard<std::mutex> lock(event_log_mutex_);
        for (const auto& log : event_logs_) {
            oss << " " << log << "\033[K\n";
        }
    }
    oss << "\033[1;34m==========================================================================\033[0m\033[K\n";

    std::cout << oss.str() << std::flush;
}

void ConnectNode::panelStatusCallback(const error_injection_msgs::msg::ErrorInjectionTransmit::SharedPtr msg)
{
    bool new_auto_accept = (msg->server_info.teleop_auto_accept == 1);
    
    // 상태가 변경될 때만 로그 출력
    if (this->auto_accept_ != new_auto_accept) {
        this->auto_accept_ = new_auto_accept;
        RCLCPP_INFO(this->get_logger(), "UI Toggle: Teleop Auto Accept changed to: %s", 
                    this->auto_accept_ ? "ENABLED" : "DISABLED");
        addEventLog(std::string("UI Setting: Auto-Accept ") + (this->auto_accept_ ? "ENABLED" : "DISABLED"));
    }
}
