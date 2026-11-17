#ifndef DB_CLIENT_HPP_
#define DB_CLIENT_HPP_

#include <pqxx/pqxx>
#include <string>
#include <memory>
#include <iostream>
#include <mutex>
#include <atomic>
#include "01_Registration_Request.h"
#include "02_Deregistration_Request.h"
#include "09_TeleopPopup_Request.h"
#include "10_Teleop_Response.h"
#include "11_ServiceInfo_Transmit.h"
#include "07_Display_Transmit.h"

struct SpatRecord {
    int64_t log_id = 0;
    int64_t node_id = 0;
    int32_t signal_state = 0;
    int32_t traffic_light = 0;
    int32_t remain_time = 0;
    int32_t direction_code = 0;
};

class DbClient {
public:
    DbClient(const std::string& host, int port, const std::string& dbname, 
             const std::string& user, const std::string& password);
    ~DbClient();

    bool connect();
    void disconnect();
    bool isConnected();

    // 로그 저장 함수들
    bool logRegistrationRequest(const Registration_Request& msg);
    // [2026-08-10 Modification Log]: 장치 등록 해제(Message 02) 로그 저장 함수 추가
    bool logDeregistrationRequest(const Deregistration_Request& msg);
    bool logTeleopPopupRequest(const TeleopPopup_Request& msg);
    bool logTeleopResponse(const Teleop_Response& msg, const std::string& code_kor = "");
    // Message 11: ServiceInfoTransmit 저장
    bool logServiceInfo(const ServiceInfo_Transmit& msg);
    // Message 7: DisplayTransmit 저장
    bool logDisplayInfo(const Display_Transmit& msg);

    // [SPAT] kiapidb.public.spat_data 실시간 신호 데이터 조회
    std::vector<SpatRecord> fetchLatestSpatData();

    std::string getLastError() { return last_error_; }

    // 등록된 장치 목록 조회 (is_reg = true)
    std::vector<Registration_Request> getRegisteredDevices();
    // [2026-08-10 Modification Log]: 등록 해제된 장치 목록 조회 (is_reg = false)
    std::vector<Registration_Request> getDeregisteredDevices();

    // DB로부터 Teleop_Response 수신 (인덱스 기반 최신 데이터 조회)
    // 리턴값: pair<log_index, Teleop_Response> 목록
    std::vector<std::pair<int64_t, Teleop_Response>> getPendingTeleopResponses(int64_t last_index);

    // 최신 trs_log_index 조회 (초기화용)
    int64_t getMaxTeleopResponseIndex();

    // 추후 쿼리 실행 함수 추가 예정
    // pqxx::result executeQuery(const std::string& query);

private:
    std::string connection_string_;
    std::unique_ptr<pqxx::connection> conn_;
    std::unique_ptr<pqxx::connection> spat_conn_;
    std::unique_ptr<pqxx::connection> display_conn_;
    std::atomic<bool> is_connected_;
    std::string last_error_;
    std::mutex db_mutex_;
    std::mutex display_db_mutex_;

    // 수동 인덱싱 관리용 변수
    int64_t max_reg_log_index_ = 0;
    int64_t max_pop_log_index_ = 0;
    int64_t max_trs_log_index_ = 0;
    int64_t max_st_log_index_ = 0;
    int64_t max_st_way_index_ = 0;
    int64_t max_dt_log_index_ = 0;
};

#endif // DB_CLIENT_HPP_
