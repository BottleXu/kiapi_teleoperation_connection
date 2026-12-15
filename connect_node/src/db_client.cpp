#include "db_client.hpp"
#include <algorithm>
#include <cstring>
#include <sstream>

DbClient::DbClient(const std::string& host, int port, const std::string& dbname, 
                   const std::string& user, const std::string& password)
    : is_connected_(false)
{
    // [2026-08-10 Modification Log]: DB 미응답/단절 시 60초 블로킹 방지를 위한 connect_timeout=3 옵션 명시
    connection_string_ = "host=" + host + 
                         " port=" + std::to_string(port) + 
                         " dbname=" + dbname + 
                         " user=" + user + 
                         " password=" + password +
                         " connect_timeout=3";
}

DbClient::~DbClient() {
    disconnect();
}

bool DbClient::connect() {
    disconnect();
    try {
        auto new_conn = std::make_unique<pqxx::connection>(connection_string_);
        if (new_conn->is_open()) {
            std::lock_guard<std::mutex> lock(db_mutex_);
            conn_ = std::move(new_conn);
            is_connected_ = true;

            // Fetch Max Indexes for all log tables
            pqxx::nontransaction N(*conn_);
            
            pqxx::result R_reg = N.exec("SELECT COALESCE(MAX(index), 0) FROM remote.registration_request_log");
            if (!R_reg.empty()) max_reg_log_index_ = R_reg[0][0].as<int64_t>();

            pqxx::result R_pop = N.exec("SELECT COALESCE(MAX(tpr_log_index), 0) FROM remote.teleoppopup_request_log");
            if (!R_pop.empty()) max_pop_log_index_ = R_pop[0][0].as<int64_t>();

            pqxx::result R_trs = N.exec("SELECT COALESCE(MAX(trs_log_index), 0) FROM remote.teleop_response_log");
            if (!R_trs.empty()) max_trs_log_index_ = R_trs[0][0].as<int64_t>();

            pqxx::result R1 = N.exec("SELECT COALESCE(MAX(st_log_index), 0) FROM remote.serviceinfo_transmit_log");
            if (!R1.empty()) max_st_log_index_ = R1[0][0].as<int64_t>();

            pqxx::result R2 = N.exec("SELECT COALESCE(MAX(st_way_index), 0) FROM remote.serviceinfo_transmit_waypoints");
            if (!R2.empty()) max_st_way_index_ = R2[0][0].as<int64_t>();

            try {
                pqxx::result R_dt = N.exec("SELECT COALESCE(MAX(dt_index), 0) FROM remote.display_transmit_log");
                if (!R_dt.empty()) max_dt_log_index_ = R_dt[0][0].as<int64_t>();
            } catch (const std::exception& e) {
                std::cerr << "[DbClient] Warning: Could not fetch max dt_index (table might not exist yet): " << e.what() << std::endl;
                max_dt_log_index_ = 0;
            }

            return true;
        }
    } catch (const std::exception& e) {
        std::cerr << "[DbClient] Connection failed: " << e.what() << std::endl;
        std::lock_guard<std::mutex> lock(db_mutex_);
        is_connected_ = false;
    }
    return false;
}

void DbClient::disconnect() {
    {
        std::lock_guard<std::mutex> lock(db_mutex_);
        if (conn_) {
            try {
                conn_->disconnect();
            } catch (...) {}
            conn_.reset();
        }
        is_connected_ = false;
    }
    {
        std::lock_guard<std::mutex> lock_disp(display_db_mutex_);
        if (display_conn_) {
            try {
                display_conn_->disconnect();
            } catch (...) {}
            display_conn_.reset();
        }
    }
}

bool DbClient::isConnected() {
    std::lock_guard<std::mutex> lock(db_mutex_);
    return (is_connected_ && conn_ && conn_->is_open());
}

bool DbClient::logRegistrationRequest(const Registration_Request& msg) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    if (!is_connected_) return false;

    try {
        pqxx::work W(*conn_);
        
        max_reg_log_index_++;
        int64_t current_idx = max_reg_log_index_;

        std::string query = "INSERT INTO remote.registration_request_log "
                            "(index, dev_id, dev_type, vehicle_number, vehicle_av_level, vehicle_type, "
                            "vehicle_charging, vehicle_color, vehicle_mass, vehicle_width, "
                            "vehicle_depth, vehicle_height, infra_type, infra_detection_scope, "
                            "infra_position_x, infra_position_y, infra_position_z, is_reg, insert_time) "
                            "VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, $14, $15, $16, $17, true, now())";

        uint8_t dev_id = (msg.device.type == 0x01) ? msg.config.vehicle.vehicle_id : msg.config.infra.infra_id;
        std::string v_num(msg.config.vehicle.vehicle_number, 11);
        v_num.erase(std::find(v_num.begin(), v_num.end(), '\0'), v_num.end());

        W.exec_params(query,
            current_idx,
            static_cast<int>(dev_id),
            static_cast<int>(msg.device.type),
            v_num,
            static_cast<int>(msg.config.vehicle.av_level),
            static_cast<int>(msg.config.vehicle.type),
            static_cast<int>(msg.config.vehicle.charging),
            static_cast<int>(msg.config.vehicle.appearance.color),
            static_cast<int>(msg.config.vehicle.appearance.mass),
            static_cast<int>(msg.config.vehicle.appearance.size.width),
            static_cast<int>(msg.config.vehicle.appearance.size.depth),
            static_cast<int>(msg.config.vehicle.appearance.size.height),
            static_cast<int>(msg.config.infra.type),
            static_cast<int>(msg.config.infra.infra_detection_scope),
            static_cast<int>(msg.config.infra.position.x),
            static_cast<int>(msg.config.infra.position.y),
            static_cast<int>(msg.config.infra.position.z)
        );

        W.commit();
        return true;
    } catch (const std::exception& e) {
        std::cerr << "[DbClient] logRegistrationRequest failed: " << e.what() << std::endl;
        if (conn_) conn_.reset();
        is_connected_ = false;
        return false;
    }
}

// [2026-08-10 Modification Log]: 장치 등록 해제(Message 02) DB 로그 기록 함수 구현
bool DbClient::logDeregistrationRequest(const Deregistration_Request& msg) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    if (!is_connected_) return false;

    try {
        pqxx::work W(*conn_);
        
        max_reg_log_index_++;
        int64_t current_idx = max_reg_log_index_;

        std::string query = "INSERT INTO remote.registration_request_log "
                            "(index, dev_id, dev_type, vehicle_number, vehicle_av_level, vehicle_type, "
                            "vehicle_charging, vehicle_color, vehicle_mass, vehicle_width, "
                            "vehicle_depth, vehicle_height, infra_type, infra_detection_scope, "
                            "infra_position_x, infra_position_y, infra_position_z, is_reg, insert_time) "
                            "VALUES ($1, $2, $3, $4, $5, $6, $7, $8, $9, $10, $11, $12, $13, $14, $15, $16, $17, false, now())";

        uint8_t dev_id = (msg.device.type == 0x01) ? msg.config.vehicle.vehicle_id : msg.config.infra.infra_id;
        std::string v_num(msg.config.vehicle.vehicle_number, 11);
        v_num.erase(std::find(v_num.begin(), v_num.end(), '\0'), v_num.end());

        W.exec_params(query,
            current_idx,
            static_cast<int>(dev_id),
            static_cast<int>(msg.device.type),
            v_num,
            static_cast<int>(msg.config.vehicle.av_level),
            static_cast<int>(msg.config.vehicle.type),
            static_cast<int>(msg.config.vehicle.charging),
            static_cast<int>(msg.config.vehicle.appearance.color),
            static_cast<int>(msg.config.vehicle.appearance.mass),
            static_cast<int>(msg.config.vehicle.appearance.size.width),
            static_cast<int>(msg.config.vehicle.appearance.size.depth),
            static_cast<int>(msg.config.vehicle.appearance.size.height),
            static_cast<int>(msg.config.infra.type),
            static_cast<int>(msg.config.infra.infra_detection_scope),
            static_cast<int>(msg.config.infra.position.x),
            static_cast<int>(msg.config.infra.position.y),
            static_cast<int>(msg.config.infra.position.z)
        );

        W.commit();
        return true;
    } catch (const std::exception& e) {
        std::cerr << "[DbClient] logDeregistrationRequest failed: " << e.what() << std::endl;
        if (conn_) conn_.reset();
        is_connected_ = false;
        return false;
    }
}

std::vector<Registration_Request> DbClient::getRegisteredDevices() {
    std::lock_guard<std::mutex> lock(db_mutex_);
    std::vector<Registration_Request> devices;
    if (!is_connected_) return devices;

    try {
        pqxx::nontransaction N(*conn_);
        
        std::string query = "SELECT * FROM ("
                            "SELECT DISTINCT ON (dev_id, dev_type) "
                            "dev_id, dev_type, vehicle_number, vehicle_av_level, vehicle_type, "
                            "vehicle_charging, vehicle_color, vehicle_mass, vehicle_width, "
                            "vehicle_depth, vehicle_height, infra_type, infra_detection_scope, "
                            "infra_position_x, infra_position_y, infra_position_z, is_reg "
                            "FROM remote.registration_request_log "
                            "ORDER BY dev_id, dev_type, index DESC"
                            ") sub "
                            "WHERE sub.is_reg = true";

        pqxx::result R = N.exec(query);

        for (auto row : R) {
            Registration_Request msg{};
            msg.device.type = row["dev_type"].as<int>();
            
            if (msg.device.type == 0x01) { // Vehicle
                msg.config.vehicle.vehicle_id = row["dev_id"].is_null() ? 0 : row["dev_id"].as<int>();
                std::string v_num = row["vehicle_number"].is_null() ? "" : row["vehicle_number"].as<std::string>();
                std::memset(msg.config.vehicle.vehicle_number, 0, 11);
                std::strncpy(msg.config.vehicle.vehicle_number, v_num.c_str(), 10);
                
                msg.config.vehicle.av_level = row["vehicle_av_level"].is_null() ? 0 : row["vehicle_av_level"].as<int>();
                msg.config.vehicle.type = row["vehicle_type"].is_null() ? 0 : row["vehicle_type"].as<int>();
                msg.config.vehicle.charging = row["vehicle_charging"].is_null() ? 0 : row["vehicle_charging"].as<int>();
                msg.config.vehicle.appearance.color = row["vehicle_color"].is_null() ? 0 : row["vehicle_color"].as<int>();
                msg.config.vehicle.appearance.mass = row["vehicle_mass"].is_null() ? 0 : row["vehicle_mass"].as<int>();
                msg.config.vehicle.appearance.size.width = row["vehicle_width"].is_null() ? 0 : row["vehicle_width"].as<int>();
                msg.config.vehicle.appearance.size.depth = row["vehicle_depth"].is_null() ? 0 : row["vehicle_depth"].as<int>();
                msg.config.vehicle.appearance.size.height = row["vehicle_height"].is_null() ? 0 : row["vehicle_height"].as<int>();
            } else if (msg.device.type == 0x02) { // Infra
                msg.config.infra.infra_id = row["dev_id"].is_null() ? 0 : row["dev_id"].as<int>();
                msg.config.infra.type = row["infra_type"].is_null() ? 0 : row["infra_type"].as<int>();
                msg.config.infra.infra_detection_scope = row["infra_detection_scope"].is_null() ? 0 : row["infra_detection_scope"].as<int>();
                msg.config.infra.position.x = row["infra_position_x"].is_null() ? 0 : row["infra_position_x"].as<int>();
                msg.config.infra.position.y = row["infra_position_y"].is_null() ? 0 : row["infra_position_y"].as<int>();
                msg.config.infra.position.z = row["infra_position_z"].is_null() ? 0 : row["infra_position_z"].as<int>();
            }
            devices.push_back(msg);
        }
    } catch (const std::exception& e) {
        std::cerr << "[DbClient] getRegisteredDevices failed: " << e.what() << std::endl;
        if (conn_) conn_.reset();
        is_connected_ = false;
    }
    return devices;
}

// [2026-08-10 Modification Log]: 등록 해제된 장치 목록 조회 (is_reg = false)
std::vector<Registration_Request> DbClient::getDeregisteredDevices() {
    std::lock_guard<std::mutex> lock(db_mutex_);
    std::vector<Registration_Request> devices;
    if (!is_connected_) return devices;

    try {
        pqxx::nontransaction N(*conn_);
        
        std::string query = "SELECT * FROM ("
                            "SELECT DISTINCT ON (dev_id, dev_type) "
                            "dev_id, dev_type, vehicle_number, vehicle_av_level, vehicle_type, "
                            "vehicle_charging, vehicle_color, vehicle_mass, vehicle_width, "
                            "vehicle_depth, vehicle_height, infra_type, infra_detection_scope, "
                            "infra_position_x, infra_position_y, infra_position_z, is_reg "
                            "FROM remote.registration_request_log "
                            "ORDER BY dev_id, dev_type, index DESC"
                            ") sub "
                            "WHERE sub.is_reg = false";

        pqxx::result R = N.exec(query);

        for (auto row : R) {
            Registration_Request msg{};
            msg.device.type = row["dev_type"].as<int>();
            
            if (msg.device.type == 0x01) { // Vehicle
                msg.config.vehicle.vehicle_id = row["dev_id"].is_null() ? 0 : row["dev_id"].as<int>();
                std::string v_num = row["vehicle_number"].is_null() ? "" : row["vehicle_number"].as<std::string>();
                std::memset(msg.config.vehicle.vehicle_number, 0, 11);
                std::strncpy(msg.config.vehicle.vehicle_number, v_num.c_str(), 10);
                
                msg.config.vehicle.av_level = row["vehicle_av_level"].is_null() ? 0 : row["vehicle_av_level"].as<int>();
                msg.config.vehicle.type = row["vehicle_type"].is_null() ? 0 : row["vehicle_type"].as<int>();
                msg.config.vehicle.charging = row["vehicle_charging"].is_null() ? 0 : row["vehicle_charging"].as<int>();
                msg.config.vehicle.appearance.color = row["vehicle_color"].is_null() ? 0 : row["vehicle_color"].as<int>();
                msg.config.vehicle.appearance.mass = row["vehicle_mass"].is_null() ? 0 : row["vehicle_mass"].as<int>();
                msg.config.vehicle.appearance.size.width = row["vehicle_width"].is_null() ? 0 : row["vehicle_width"].as<int>();
                msg.config.vehicle.appearance.size.depth = row["vehicle_depth"].is_null() ? 0 : row["vehicle_depth"].as<int>();
                msg.config.vehicle.appearance.size.height = row["vehicle_height"].is_null() ? 0 : row["vehicle_height"].as<int>();
            } else if (msg.device.type == 0x02) { // Infra
                msg.config.infra.infra_id = row["dev_id"].is_null() ? 0 : row["dev_id"].as<int>();
                msg.config.infra.type = row["infra_type"].is_null() ? 0 : row["infra_type"].as<int>();
                msg.config.infra.infra_detection_scope = row["infra_detection_scope"].is_null() ? 0 : row["infra_detection_scope"].as<int>();
                msg.config.infra.position.x = row["infra_position_x"].is_null() ? 0 : row["infra_position_x"].as<int>();
                msg.config.infra.position.y = row["infra_position_y"].is_null() ? 0 : row["infra_position_y"].as<int>();
                msg.config.infra.position.z = row["infra_position_z"].is_null() ? 0 : row["infra_position_z"].as<int>();
            }
            devices.push_back(msg);
        }
    } catch (const std::exception& e) {
        std::cerr << "[DbClient] getDeregisteredDevices failed: " << e.what() << std::endl;
        if (conn_) conn_.reset();
        is_connected_ = false;
    }
    return devices;
}




bool DbClient::logTeleopPopupRequest(const TeleopPopup_Request& msg) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    if (!is_connected_) {
        last_error_ = "Not connected to DB";
        return false;
    }

    try {
        pqxx::work W(*conn_);
        
        // 1. Get next manual index (still need this for new rows)
        pqxx::result res = W.exec("SELECT COALESCE(MAX(real_pp_index), 0) + 1 FROM remote.realtime_popup_progress");
        long long next_index = res[0][0].as<long long>();

        // 2. Prepare UPSERT query
        // If vehicle_id exists, update its progress and timestamp.
        std::string query = "INSERT INTO remote.realtime_popup_progress "
                            "(real_pp_index, vehicle_id, is_active, last_timestamp, msg_seq, tele_progress) "
                            "VALUES ($1, $2, $3, now(), $4, $5) "
                            "ON CONFLICT (vehicle_id) DO UPDATE SET "
                            "is_active = EXCLUDED.is_active, "
                            "last_timestamp = now(), "
                            "msg_seq = EXCLUDED.msg_seq, "
                            "tele_progress = EXCLUDED.tele_progress";

        for (const auto& pbar : msg.popup_info.progress_bar) {
            bool is_active = (pbar.tele_progress == 0 || pbar.tele_progress == 1);
            W.exec_params(query,
                next_index++,
                static_cast<int>(pbar.vehicle_id),
                is_active, 
                static_cast<int>(pbar.msg_seq),
                static_cast<int>(pbar.tele_progress)
            );
        }

        // 3. Persistent History Log for Message 9
        max_pop_log_index_++;
        std::string history_query = "INSERT INTO remote.teleoppopup_request_log "
                                    "(tpr_log_index, insert_time, unix_stamp_msec, msg_seq, number_of_vehicles) "
                                    "VALUES ($1, now(), $2, $3, $4)";
        W.exec_params(history_query,
            max_pop_log_index_,
            static_cast<long long>(msg.header.time_stamp),
            static_cast<int>(msg.header.msg_seq),
            static_cast<int>(msg.popup_info.number_of_vehicles)
        );

        W.commit();
        return true;
    } catch (const std::exception& e) {
        last_error_ = e.what();
        std::cerr << "[DbClient] logTeleopPopupRequest failed: " << e.what() << std::endl;
        if (conn_) conn_.reset();
        is_connected_ = false;
        return false;
    }
}

bool DbClient::logTeleopResponse(const Teleop_Response& msg, const std::string& code_kor) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    if (!is_connected_) return false;

    try {
        pqxx::work W(*conn_);
        
        max_trs_log_index_++;
        int64_t current_idx = max_trs_log_index_;

        std::string query = "INSERT INTO remote.teleop_response_log "
                            "(trs_log_index, insert_time, unix_stamp_msec, vehicle_id, teleoperation, operation_kor) "
                            "VALUES ($1, now(), $2, $3, $4, $5)";

        W.exec_params(query,
            current_idx,
            static_cast<long long>(msg.header.time_stamp),
            static_cast<int>(msg.path_info.vehicle_id),
            static_cast<int>(msg.path_info.teleoperation),
            code_kor
        );

        W.commit();
        return true;
    } catch (const std::exception& e) {
        last_error_ = e.what();
        std::cerr << "[DbClient] logTeleopResponse failed: " << e.what() << std::endl;
        if (conn_) conn_.reset();
        is_connected_ = false;
        return false;
    }
}

std::vector<std::pair<int64_t, Teleop_Response>> DbClient::getPendingTeleopResponses(int64_t last_index) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    std::vector<std::pair<int64_t, Teleop_Response>> responses;
    if (!is_connected_) return responses;

    try {
        pqxx::nontransaction N(*conn_);
        std::string query = "SELECT trs_log_index, unix_stamp_msec, vehicle_id, teleoperation "
                            "FROM remote.teleop_response_log "
                            "WHERE trs_log_index > $1 "
                            "ORDER BY trs_log_index ASC";

        pqxx::result R = N.exec_params(query, last_index);

        for (auto row : R) {
            Teleop_Response msg{};
            int64_t idx = row["trs_log_index"].as<int64_t>();
            msg.header.time_stamp = row["unix_stamp_msec"].as<long long>();
            msg.path_info.vehicle_id = row["vehicle_id"].as<int>();
            msg.path_info.teleoperation = row["teleoperation"].as<int>();
            
            responses.push_back({idx, msg});
        }
    } catch (const std::exception& e) {
        last_error_ = e.what();
        std::cerr << "[DbClient] getPendingTeleopResponses failed: " << e.what() << std::endl;
        if (conn_) conn_.reset();
        is_connected_ = false;
    }
    return responses;
}

int64_t DbClient::getMaxTeleopResponseIndex() {
    std::lock_guard<std::mutex> lock(db_mutex_);
    if (!is_connected_) return 0;

    try {
        pqxx::nontransaction N(*conn_);
        pqxx::result R = N.exec("SELECT COALESCE(MAX(trs_log_index), 0) FROM remote.teleop_response_log");
        if (!R.empty()) {
            return R[0][0].as<int64_t>();
        }
    } catch (const std::exception& e) {
        std::cerr << "[DbClient] getMaxTeleopResponseIndex failed: " << e.what() << std::endl;
        if (conn_) conn_.reset();
        is_connected_ = false;
    }
    return 0;
}

bool DbClient::logServiceInfo(const ServiceInfo_Transmit& msg) {
    std::lock_guard<std::mutex> lock(db_mutex_);
    if (!is_connected_) return false;

    try {
        pqxx::work W(*conn_);
        
        // 1. Manually assign st_log_index
        max_st_log_index_++;
        int64_t log_index = max_st_log_index_;

        // 2. Insert into Master Log (Including st_log_index)
        std::string log_query = "INSERT INTO remote.serviceinfo_transmit_log "
                                "(st_log_index, insert_time, unix_stamp_msec, msg_seq, vehicle_id, teleoperation, number_of_waypoint) "
                                "VALUES ($1, now(), $2, $3, $4, $5, $6)";

        W.exec_params(log_query,
            log_index,
            static_cast<long long>(msg.header.time_stamp),
            static_cast<int>(msg.header.msg_seq),
            static_cast<int>(msg.path_info.vehicle_id),
            static_cast<int>(msg.path_info.teleoperation),
            static_cast<int>(msg.path_info.waypoint_array.number_of_waypoint)
        );

        // 3. Insert Waypoints
        std::string way_query = "INSERT INTO remote.serviceinfo_transmit_waypoints "
                                "(st_way_index, st_log_index, points_index, x, y, z) "
                                "VALUES ($1, $2, $3, $4, $5, $6)";

        int p_idx = 0;
        for (const auto& wp : msg.path_info.waypoint_array.waypoint) {
            max_st_way_index_++;
            W.exec_params(way_query,
                max_st_way_index_,
                log_index,
                p_idx++,
                wp.x,
                wp.y,
                wp.z
            );
        }

        W.commit();
        return true;
    } catch (const std::exception& e) {
        // On failure, we might want to roll back our manual index if it's critical, 
        // but since we'll likely disconnect/reconnect or retry, fetching max again is safer.
        last_error_ = e.what();
        std::cerr << "[DbClient] logServiceInfo failed: " << e.what() << std::endl;
        if (conn_) conn_.reset();
        is_connected_ = false;
        return false;
    }
}

// 7번 메시지 vehicles JSON 직렬화 함수
std::string vehiclesToJson(const Display_Transmit& msg) {
    std::stringstream ss;
    ss << "[";
    for (size_t i = 0; i < msg.display_info.vehicle.size(); ++i) {
        const auto& v = msg.display_info.vehicle[i];
        if (i > 0) ss << ",";
        ss << "{";
        ss << "\"vehicle_id\":" << static_cast<int>(v.vehicle_id) << ",";
        ss << "\"msg_seq\":" << static_cast<int>(v.msg_seq) << ",";
        
        ss << "\"status_bar\":{";
        ss << "\"velocity\":" << static_cast<int>(v.status_bar.velocity) << ",";
        ss << "\"driving_mode\":" << static_cast<int>(v.status_bar.driving_mode) << ",";
        ss << "\"teleoperation\":" << static_cast<int>(v.status_bar.teleoperation) << ",";
        ss << "\"error\":" << static_cast<int>(v.status_bar.error) << ",";
        ss << "\"limitation\":" << static_cast<int>(v.status_bar.limitation) << ",";
        ss << "\"total_data_size\":" << v.status_bar.total_data_size << ",";
        ss << "\"filtered_data_size\":" << v.status_bar.filtered_data_size << ",";
        ss << "\"filtered_data_percent\":" << static_cast<int>(v.status_bar.filtered_data_percent);
        ss << "},";
        
        ss << "\"vehicle_display\":{";
        ss << "\"number_of_objects\":" << v.vehicle_display.number_of_objects << ",";
        
        ss << "\"vehicle_status\":{";
        ss << "\"number_of_waypoint\":" << v.vehicle_display.vehicle_status.number_of_waypoint << ",";
        ss << "\"risk_range\":" << static_cast<int>(v.vehicle_display.vehicle_status.risk_range) << ",";
        
        ss << "\"waypoints\":[";
        for (size_t j = 0; j < v.vehicle_display.vehicle_status.waypoints.size(); ++j) {
            const auto& wp = v.vehicle_display.vehicle_status.waypoints[j];
            if (j > 0) ss << ",";
            ss << "{";
            ss << "\"x\":" << wp.x << ",";
            ss << "\"y\":" << wp.y << ",";
            ss << "\"z\":" << wp.z;
            ss << "}";
        }
        ss << "],";
        
        ss << "\"position\":{";
        ss << "\"x\":" << v.vehicle_display.vehicle_status.position.x << ",";
        ss << "\"y\":" << v.vehicle_display.vehicle_status.position.y << ",";
        ss << "\"z\":" << v.vehicle_display.vehicle_status.position.z;
        ss << "},";
        
        ss << "\"orientation\":{";
        ss << "\"heading\":" << v.vehicle_display.vehicle_status.orientation.heading;
        ss << "},";
        
        ss << "\"rotation_rate\":{";
        ss << "\"x\":" << v.vehicle_display.vehicle_status.rotation_rate.x << ",";
        ss << "\"y\":" << v.vehicle_display.vehicle_status.rotation_rate.y << ",";
        ss << "\"z\":" << v.vehicle_display.vehicle_status.rotation_rate.z;
        ss << "}";
        
        ss << "},"; // end vehicle_status
        
        ss << "\"object\":[";
        for (size_t j = 0; j < v.vehicle_display.object.size(); ++j) {
            const auto& obj = v.vehicle_display.object[j];
            if (j > 0) ss << ",";
            ss << "{";
            ss << "\"id\":" << obj.id << ",";
            ss << "\"type\":" << static_cast<int>(obj.type) << ",";
            ss << "\"risk_level\":" << static_cast<int>(obj.risk_level) << ",";
            ss << "\"size\":{";
            ss << "\"width\":" << obj.size.width << ",";
            ss << "\"depth\":" << obj.size.depth << ",";
            ss << "\"height\":" << obj.size.height;
            ss << "},";
            ss << "\"position\":{";
            ss << "\"x\":" << obj.position.x << ",";
            ss << "\"y\":" << obj.position.y << ",";
            ss << "\"z\":" << obj.position.z;
            ss << "},";
            ss << "\"orientation\":{";
            ss << "\"heading\":" << obj.orientation.heading;
            ss << "},";
            ss << "\"linear_vel\":{";
            ss << "\"x\":" << obj.linear_vel.x << ",";
            ss << "\"y\":" << obj.linear_vel.y << ",";
            ss << "\"z\":" << obj.linear_vel.z;
            ss << "},";
            ss << "\"rotation_rate\":{";
            ss << "\"x\":" << obj.rotation_rate.x << ",";
            ss << "\"y\":" << obj.rotation_rate.y << ",";
            ss << "\"z\":" << obj.rotation_rate.z;
            ss << "}";
            ss << "}";
        }
        ss << "]"; // end object array
        
        ss << "}"; // end vehicle_display
        ss << "}"; // end vehicle element
    }
    ss << "]";
    return ss.str();
}

// 7번 메시지 infras JSON 직렬화 함수
std::string infrasToJson(const Display_Transmit& msg) {
    std::stringstream ss;
    ss << "[";
    for (size_t i = 0; i < msg.display_info.infra.size(); ++i) {
        const auto& inf = msg.display_info.infra[i];
        if (i > 0) ss << ",";
        ss << "{";
        ss << "\"number_of_objects\":" << inf.number_of_objects << ",";
        
        ss << "\"status_bar\":{";
        ss << "\"infra_id\":" << static_cast<int>(inf.status_bar.infra_id) << ",";
        ss << "\"msg_seq\":" << static_cast<int>(inf.status_bar.msg_seq) << ",";
        ss << "\"frame_rate\":" << static_cast<int>(inf.status_bar.frame_rate);
        ss << "},";
        
        ss << "\"infra_display\":{";
        ss << "\"object\":[";
        for (size_t j = 0; j < inf.infra_display.object.size(); ++j) {
            const auto& obj = inf.infra_display.object[j];
            if (j > 0) ss << ",";
            ss << "{";
            ss << "\"id\":" << obj.id << ",";
            ss << "\"type\":" << static_cast<int>(obj.type) << ",";
            ss << "\"size\":{";
            ss << "\"width\":" << obj.size.width << ",";
            ss << "\"depth\":" << obj.size.depth << ",";
            ss << "\"height\":" << obj.size.height;
            ss << "},";
            ss << "\"position\":{";
            ss << "\"x\":" << obj.position.x << ",";
            ss << "\"y\":" << obj.position.y << ",";
            ss << "\"z\":" << obj.position.z;
            ss << "},";
            ss << "\"orientation\":{";
            ss << "\"heading\":" << obj.orientation.heading;
            ss << "},";
            ss << "\"linear_vel\":{";
            ss << "\"x\":" << obj.linear_vel.x << ",";
            ss << "\"y\":" << obj.linear_vel.y << ",";
            ss << "\"z\":" << obj.linear_vel.z;
            ss << "},";
            ss << "\"rotation_rate\":{";
            ss << "\"x\":" << obj.rotation_rate.x << ",";
            ss << "\"y\":" << obj.rotation_rate.y << ",";
            ss << "\"z\":" << obj.rotation_rate.z;
            ss << "}";
            ss << "}";
        }
        ss << "]"; // end object array
        ss << "}"; // end infra_display
        ss << "}"; // end infra element
    }
    ss << "]";
    return ss.str();
}

bool DbClient::logDisplayInfo(const Display_Transmit& msg) {
    std::lock_guard<std::mutex> lock(display_db_mutex_);

    try {
        if (!display_conn_ || !display_conn_->is_open()) {
            display_conn_ = std::make_unique<pqxx::connection>(connection_string_);
        }
        if (!display_conn_ || !display_conn_->is_open()) {
            return false;
        }

        pqxx::work W(*display_conn_);

        std::string vehicles_json = vehiclesToJson(msg);
        std::string infras_json = infrasToJson(msg);

        std::string update_query = "UPDATE remote.display_transmit_log "
                                   "SET unix_stamp_msec = $1, msg_seq = $2, number_of_vehicles = $3, number_of_infra = $4, vehicles = $5, infras = $6 "
                                   "WHERE dt_index = 1";

        pqxx::result res = W.exec_params(update_query,
            static_cast<long long>(msg.header.time_stamp),
            static_cast<int>(msg.header.msg_seq),
            static_cast<int>(msg.display_info.number_of_vehicles),
            static_cast<int>(msg.display_info.number_of_infra),
            vehicles_json,
            infras_json
        );

        if (res.affected_rows() == 0) {
            std::string insert_query = "INSERT INTO remote.display_transmit_log "
                                       "(dt_index, unix_stamp_msec, msg_seq, number_of_vehicles, number_of_infra, vehicles, infras) "
                                       "VALUES (1, $1, $2, $3, $4, $5, $6)";
            W.exec_params(insert_query,
                static_cast<long long>(msg.header.time_stamp),
                static_cast<int>(msg.header.msg_seq),
                static_cast<int>(msg.display_info.number_of_vehicles),
                static_cast<int>(msg.display_info.number_of_infra),
                vehicles_json,
                infras_json
            );
        }

        W.commit();
        return true;
    } catch (const std::exception& e) {
        last_error_ = e.what();
        std::cerr << "[DbClient] logDisplayInfo failed: " << e.what() << std::endl;
        if (display_conn_) display_conn_.reset();
        return false;
    }
}

std::vector<SpatRecord> DbClient::fetchLatestSpatData() {
    std::vector<SpatRecord> result;
    try {
        if (!spat_conn_ || !spat_conn_->is_open()) {
            spat_conn_ = std::make_unique<pqxx::connection>("host=YOUR_DATABASE_IP port=YOUR_DATABASE_PORT dbname=YOUR_DATABASE_NAME user=ID password=PASSWORD connect_timeout=2");
        if (spat_conn_ && spat_conn_->is_open()) {
            pqxx::nontransaction N(*spat_conn_);
            pqxx::result R = N.exec(
                "SELECT DISTINCT ON (node_id, direction_code, traffic_light) "
                "log_id, node_id, signal_state, traffic_light, remain_time, direction_code "
                "FROM public.spat_data ORDER BY node_id, direction_code, traffic_light, log_id DESC LIMIT 100"
            );
            for (const auto& row : R) {
                SpatRecord rec;
                rec.log_id = row["log_id"].as<int64_t>(0);
                rec.node_id = row["node_id"].as<int64_t>(0);
                rec.signal_state = row["signal_state"].as<int32_t>(0);
                rec.traffic_light = row["traffic_light"].as<int32_t>(0);
                rec.remain_time = row["remain_time"].as<int32_t>(0);
                rec.direction_code = row["direction_code"].as<int32_t>(0);
                result.push_back(rec);
            }
        }
    } catch (const std::exception& e) {
        if (spat_conn_) spat_conn_.reset();
    }
    return result;
}
