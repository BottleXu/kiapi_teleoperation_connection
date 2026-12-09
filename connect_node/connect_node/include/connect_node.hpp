#ifndef CONNECT_NODE_HPP_
#define CONNECT_NODE_HPP_

//*************************************표준 라이브러리*************************************
#include <chrono>       
#include <cstdint>      
#include <cstring>      
#include <vector>       
#include <map>         
#include <mutex>        
#include <thread>       
#include <atomic>       
#include <iostream>     
#include <utility>      
#include <functional>   
#include <exception>
#include <queue>
#include <set>
#include <csignal>
#include <condition_variable>
using namespace std::chrono_literals;

//*************************************ROS 2 관련*************************************
#include "rclcpp/rclcpp.hpp"    
// ROS 메시지 타입 
#include "vehicle_info_msgs/msg/vehicle_info_transmit.hpp" // 5
#include "infra_info_msgs/msg/infra_info_transmit.hpp" // 6
#include "display_info_msgs/msg/display_info_transmit.hpp" // 7
#include "tele_req_msgs/msg/teleop_request.hpp" // 8
#include "tele_res_msgs/msg/teleop_response.hpp" // 10 
#include "service_info_msgs/msg/service_info_transmit.hpp" //11
#include "error_injection_msgs/msg/error_injection_transmit.hpp"
#include "traffic_light_msgs/msg/traffic_light.hpp"
#include "std_msgs/msg/string.hpp"
#include "path_evaluation_srvs/srv/model_evaluation.hpp"

//*************************************TCP / 구조체*************************************
#include "01_Registration_Request.h"
#include "02_Deregistration_Request.h"
#include "03_Registration_Response.h"
#include "04_Deregistration_Response.h"
#include "05_VehicleInfo_Transmit.h"
#include "06_InfraInfo_Transmit.h"
#include "07_Display_Transmit.h"
#include "08_Teleop_Request.h"
#include "09_TeleopPopup_Request.h"
#include "10_Teleop_Response.h"
#include "11_ServiceInfo_Transmit.h"
#include "tcp_client.hpp"
#include "db_client.hpp"

//*************************************유틸리티/변환*************************************
// 현재 UTC 시간 (ms 단위) 반환
uint64_t getCurrentUtcTimeMillis();


// ROS 메시지 변환 (수신 데이터 → ROS 메시지)
vehicle_info_msgs::msg::VehicleInfoTransmit vehicle_to_ros_msg(
    const std::vector<VehicleInfo_Transmit>& src,
    const std::map<uint8_t, Registration_Request>& registered_devices = {});

infra_info_msgs::msg::InfraInfoTransmit infra_to_ros_msg(
    const std::vector<InfraInfo_Transmit>& src,
    const std::map<uint8_t, Registration_Request>& registered_devices = {});

tele_req_msgs::msg::TeleopRequest teleop_request_to_ros_msg(
    const std::vector<Teleop_Request>& src);

tele_res_msgs::msg::TeleopResponse teleop_response_to_ros_msg(
    const std::vector<Teleop_Response>& src);

// ROS → 구조체 변환 (송신용)
void service_info_transmit_to_struct(
    const service_info_msgs::msg::PathInfo & src,
    ServiceInfo_Transmit & dst,
    uint8_t sequence_number);

void display_info_transmit_to_struct(
    const display_info_msgs::msg::DisplayInfoTransmit & src,
    Display_Transmit & dst,
    uint8_t sequence_number);

void parse_teleop_request_popup_to_struct(
    const Teleop_Request& src_req,
    const Teleop_Response& src_res,
    TeleopPopup_Request& dst,
    uint8_t sequence_number);

//*************************************클래스 선언*************************************
class ConnectNode : public rclcpp::Node
{
public:
    ConnectNode();
    ~ConnectNode();

private:
    //=============================================
    // 초기화 및 ROS2 콜백
    //=============================================
    void timer_callback();
    void reconnect_callback();
    void reconnect_callback_teleop();
    void serviceInfoCallback(const service_info_msgs::msg::ServiceInfoTransmit::SharedPtr msg);
    void displayInfoCallback(const display_info_msgs::msg::DisplayInfoTransmit::SharedPtr msg);
    void panelStatusCallback(const error_injection_msgs::msg::ErrorInjectionTransmit::SharedPtr msg);

    //=============================================
    // TCP 스레드 및 송신 함수
    //=============================================
    void startTcpReceiveThread();
    void stopTcpReceiveThread();

    void startDisplaySendingThread();
    void stopDisplaySendingThread();

    void startServiceInfoSendingThread();
    void stopServiceInfoSendingThread();

    void startTeleopPopupSendingThread();
    void stopTeleopPopupSendingThread();

    void sendTeleopPopupRequest(uint8_t vehicle_id);

    void handleTeleopRequest(const Teleop_Request& msg);
    void teleopDoneCallback(
        uint8_t v_id,
        const std::shared_ptr<path_evaluation_srvs::srv::ModelEvaluation::Request> request,
        std::shared_ptr<path_evaluation_srvs::srv::ModelEvaluation::Response> response);

    //=============================================
    // 내부 데이터 처리 유틸
    //=============================================
    template<typename MapT, typename TimeMapT, typename MsgListT>
    void purgeAndConvert(MapT& data_map, TimeMapT& last_update, MsgListT& out_list, int ttl_sec = 5);

    //=============================================
    // ROS2 Pub/Sub/Timer
    //=============================================
    rclcpp::Publisher<vehicle_info_msgs::msg::VehicleInfoTransmit>::SharedPtr vehicle_pub_;
    rclcpp::Publisher<infra_info_msgs::msg::InfraInfoTransmit>::SharedPtr infra_pub_;
    rclcpp::Publisher<tele_req_msgs::msg::TeleopRequest>::SharedPtr teleop_req_pub_;
    rclcpp::Publisher<tele_res_msgs::msg::TeleopResponse>::SharedPtr teleop_res_pub_;
    // [2026-08-10 Modification Log]: 11번 서비스 정보 ROS 퍼블리셔 추가 (종료/타임아웃 시 UI 및 ROS 노드 알림용)
    rclcpp::Publisher<service_info_msgs::msg::ServiceInfoTransmit>::SharedPtr service_info_pub_;
    rclcpp::Publisher<traffic_light_msgs::msg::TrafficLight>::SharedPtr traffic_light_pub_;
    rclcpp::Publisher<std_msgs::msg::String>::SharedPtr connection_status_pub_;
    rclcpp::Publisher<std_msgs::msg::String>::SharedPtr event_log_pub_;

    rclcpp::Subscription<display_info_msgs::msg::DisplayInfoTransmit>::SharedPtr display_info_sub_;
    rclcpp::Subscription<service_info_msgs::msg::ServiceInfoTransmit>::SharedPtr service_info_sub_;
    rclcpp::Subscription<error_injection_msgs::msg::ErrorInjectionTransmit>::SharedPtr panel_status_sub_;

    std::map<uint8_t, rclcpp::Service<path_evaluation_srvs::srv::ModelEvaluation>::SharedPtr> teleop_done_services_;

    rclcpp::TimerBase::SharedPtr timer_;
    rclcpp::TimerBase::SharedPtr reconnect_timer_;

    //=============================================
    // TCP 수신/송신 데이터 구조
    //=============================================
    std::map<uint32_t, VehicleInfo_Transmit> vehicle_map_;
    std::map<uint32_t, InfraInfo_Transmit> infra_map_;
    std::map<uint32_t, Teleop_Request> teleop_req_map_;
    std::map<uint32_t, Teleop_Response> teleop_res_map_;
    std::map<uint8_t, uint8_t> last_sent_service_teleop_status_;

    std::map<uint32_t, std::chrono::steady_clock::time_point> vehicle_last_update_;
    std::map<uint32_t, std::chrono::steady_clock::time_point> infra_last_update_;
    std::map<uint32_t, std::chrono::steady_clock::time_point> teleop_req_last_update_;
    std::map<uint32_t, std::chrono::steady_clock::time_point> teleop_res_last_update_;
    std::map<uint8_t, std::chrono::steady_clock::time_point> vehicle_last_tx_;
    std::map<uint8_t, std::chrono::steady_clock::time_point> infra_last_tx_;
    std::map<uint8_t, uint8_t> vehicle_last_tx_mid_;
    std::map<uint8_t, uint8_t> vehicle_last_tx_seq_;
    std::map<uint8_t, double> vehicle_speed_mps_map_;
    std::map<uint8_t, bool> teleop_ready_map_;


    std::vector<VehicleInfo_Transmit> vehicle_list_;
    std::vector<InfraInfo_Transmit> infra_list_;
    std::vector<Teleop_Request> teleop_req_list_;
    std::vector<Teleop_Response> teleop_res_list_;

    //=============================================
    // Mutex
    //=============================================
    std::mutex vehicle_mutex_;
    std::mutex infra_mutex_;
    std::mutex teleop_req_mutex_;
    std::mutex teleop_res_mutex_;
    std::mutex teleop_pop_mutex_;
    std::mutex display_mutex_;
    std::mutex service_info_mutex_;
    std::map<uint8_t, uint8_t> vehicle_teleop_status_;
    std::mutex teleop_status_mutex_;

    //=============================================
    // 스레드 상태 및 핸들
    //=============================================
    std::atomic<bool> running_;
    std::atomic<bool> is_connected_;
    std::atomic<bool> auto_accept_{false};

    std::thread tcp_recv_thread_;
    std::atomic<bool> tcp_recv_thread_running_{false};

    std::thread db_sync_thread_;
    std::atomic<bool> db_sync_thread_running_{false};
    std::mutex db_sync_mutex_;

    std::thread display_sending_thread_;
    std::atomic<bool> display_thread_running_{false};

    std::thread service_info_sending_thread_;
    std::atomic<bool> service_info_thread_running_{false};

    std::thread teleop_pop_sending_thread_;
    std::atomic<bool> teleop_pop_thread_running_{false};

    //=============================================
    // TCP 클라이언트
    //=============================================
    std::shared_ptr<TcpClient> tcp_client_;
    std::shared_ptr<DbClient> db_client_;

    //=============================================
    // Teleop Popup 관련 구조체
    //=============================================
    bool teleop_req_received_ = false;
    bool teleop_res_received_ = false;
    bool teleop_pop_received_ = false;

    std::map<uint8_t, Teleop_Request> shared_teleop_req_map_;
    std::map<uint8_t, Teleop_Response> shared_teleop_res_map_;
    std::map<uint8_t, TeleopPopup_Request> shared_teleop_pop_map_;
    
    std::set<uint8_t> pending_teleop_pop_ids_;
    std::mutex pending_pop_mutex_;

    //=============================================
    // Display / Service 구조체
    //=============================================
    Display_Transmit shared_struct_display_data_;
    ServiceInfo_Transmit shared_struct_service_info_data_;

    //=============================================
    // 큐/ 시퀀스 / 오프셋
    //=============================================
    std::queue<ServiceInfo_Transmit> service_info_queue_;
    uint8_t service_info_seq_ = 0;
    uint8_t display_info_seq_ = 0;
    uint8_t tele_pop_seq_ = 0;

    // [2026-08-10 Modification Log]: 11번 메시지(원격지원 응답) 상황 종료/거절/타임아웃(Waypoint 0) 전송 제어용 타임스탬프 맵
    std::map<uint8_t, std::chrono::steady_clock::time_point> zero_wp_start_time_map_;
    std::map<uint8_t, ServiceInfo_Transmit> term_3_pkt_cache_map_;
    std::map<uint8_t, std::chrono::steady_clock::time_point> term_3_hold_timer_map_;
    std::map<uint8_t, uint64_t> teleop_session_start_map_; // 차량별 신규 원격지원 세션 시작 타임스탬프 (ms)
    static constexpr int ZERO_WP_HOLD_SEC = 5;  // 5초간 전송 후 자동 중단
    static constexpr int TERM_3_HOLD_SEC = 5;   // 단발성 3번 수신 시에도 최소 5초간 10Hz 전파

    // [2026-08-21 Modification Log]: 팝업 승인 대기 1분(60초), 주행 중 차량 무수신 타임아웃 10초
    static constexpr double COMM_LOSS_TIMEOUT_SEC = 10.0;
    static constexpr double POPUP_PENDING_TIMEOUT_SEC = 60.0;


    //=============================================
    // DB 동기화 데이터 (장치 목록)
    //=============================================
    std::map<uint8_t, Registration_Request> registered_devices_;
    void syncRegisteredDevices();
    void startDbSyncThread();
    void stopDbSyncThread();
    
    void printDashboard();
    std::mutex event_log_mutex_;
    std::vector<std::string> event_logs_;
    void addEventLog(const std::string& log);

    //=============================================
    // 출력 제어용 상태 변수 (변경된 경우만 출력)
    //=============================================
    bool last_main_connected_ = false;
    bool last_db_connected_ = false;
    std::map<uint8_t, Registration_Request> last_registered_devices_;
    std::atomic<bool> db_data_changed_{false};
    std::map<uint8_t, uint32_t> rx_count_map_;
    std::map<uint8_t, double> rx_hz_map_;
    std::map<uint8_t, double> vehicle_hz_map_;
    std::map<uint8_t, double> infra_hz_map_;
    std::map<uint8_t, uint32_t> vehicle_rx_count_;
    std::map<uint8_t, uint32_t> infra_rx_count_;
    std::chrono::steady_clock::time_point last_hz_time_;
    std::map<uint8_t, std::chrono::steady_clock::time_point> teleop_pop_last_tx_;
    
    // DB Logging Worker (Queue-based)
    struct DbTask {
        enum Type { REGISTRATION, TELEOP_POPUP, TELEOP_RESPONSE, SERVICE_INFO } type;
        Registration_Request reg_data;
        TeleopPopup_Request pop_data;
        Teleop_Response res_data;
        ServiceInfo_Transmit srv_data;
    };

    std::thread db_worker_thread_;
    std::atomic<bool> db_worker_running_{false};
    std::queue<DbTask> db_log_queue_;
    std::mutex db_log_mutex_;
    std::condition_variable db_log_cv_;
    void dbWorkerThread();
    void startDbWorkerThread();
    void stopDbWorkerThread();

    // Teleop_Response 전송용 인덱스 추적
    int64_t last_processed_trs_index_ = 0;

    // 파라미터 핸들러
    rclcpp::node_interfaces::OnSetParametersCallbackHandle::SharedPtr param_callback_handle_;
    
};
#endif // CONNECT_NODE_HPP_

