# connect_node

**버전:** 1.0.0

DPU 측 원격지원 TCP/DB 브리지 C++ 노드입니다. 메인 서버와 D2X 바이너리 메시지를 주고·수신하고 ROS 토픽으로 재발행하며, PostgreSQL 로깅·SPAT 신호등·원격지원 세션(강제 종료 포함)을 처리합니다.

## 개요

| 영역 | 역할 |
|------|------|
| TCP 브리지 | 서버 ↔ 바이너리 msg 05–11 수신/송신 (`TcpClient`) |
| ROS 브리지 | `/server/*` 토픽으로 Vehicle/Infra/Teleop/ServiceInfo/Display 연계 |
| 세션 관리 | 통신 단절·팝업 대기 타임아웃 시 teleop(원격지원 서비스) 종료(3), ServiceInfo hold/래치 |
| 강제 종료 | 차량별 `/server/teleoperation/vehicle_<id>/done` → status 255 주입 |
| DB | 등록/원격지원 서비스 응답/ServiceInfo/Display 로그, SPAT 조회 (`DbClient`, libpqxx) |

실행 파일·노드 이름: `connect_node`.

## 빌드

```bash
cd teleoperation_dpu/dpu_ws
source /opt/ros/${ROS_DISTRO}/setup.bash
colcon build --packages-select connect_node
source install/setup.bash
```

### 의존성 (C++)

- ROS 2: `rclcpp`, `std_msgs`
- 메시지: `vehicle_info_msgs`, `infra_info_msgs`, `tele_req_msgs`, `tele_res_msgs`, `service_info_msgs`, `display_info_msgs`, `error_injection_msgs`, `traffic_light_msgs`
- 서비스: `path_evaluation_srvs` (srv typesupport만 링크)
- 시스템: libpqxx (`PkgConfig`)

## 실행

```bash
ros2 run connect_node connect_node
```

## 인터페이스 (C++)

### 발행

| 토픽 | 타입 | 용도 |
|------|------|------|
| `/server/vehicle_info` | `vehicle_info_msgs/msg/VehicleInfoTransmit` | msg 05 |
| `/server/infra_info` | `infra_info_msgs/msg/InfraInfoTransmit` | msg 06 |
| `/server/tele_request` | `tele_req_msgs/msg/TeleopRequest` | msg 08 |
| `/server/tele_response` | `tele_res_msgs/msg/TeleopResponse` | msg 10/161 |
| `/server/service_info` | `service_info_msgs/msg/ServiceInfoTransmit` | msg 11 |
| `/server/traffic_light` | `traffic_light_msgs/msg/TrafficLight` | DB SPAT → 신호 |
| `/server/connection_status` | `std_msgs/msg/String` | TCP/DB 연결 상태 |
| `/server/event_log` | `std_msgs/msg/String` | 이벤트 로그 |

### 구독

| 토픽 | 타입 | 용도 |
|------|------|------|
| `/server/service_info` | `service_info_msgs/msg/ServiceInfoTransmit` | ServiceInfo TX 큐 적재 |
| `/server/display_out` | `display_info_msgs/msg/DisplayInfoTransmit` | Display(07) 10 Hz DB/송신 |
| `/ui/panel_status` | `error_injection_msgs/msg/ErrorInjectionTransmit` | 패널 |

### 서비스

| 이름 | 타입 | 용도 |
|------|------|------|
| `/server/teleoperation/vehicle_<id>/done` | `path_evaluation_srvs/srv/ModelEvaluation` | 로컬 강제 종료 (status 255 → `handleTeleopRequest`) |

차량 ID가 보이면 `timer_callback`에서 해당 서비스를 lazy 생성합니다 (`vehicle_`{차량 ID}).

## 세션·타임아웃 (상수)

`include/connect_node.hpp`:

| 상수 | 값 | 의미 |
|------|-----|------|
| `ZERO_WP_HOLD_SEC` | 5 s | 종료/거절 등 end-state ServiceInfo TX 유지 후 중단 |
| `TERM_3_HOLD_SEC` | 5 s | terminate(3) 패킷 10 Hz 래치 |
| `COMM_LOSS_TIMEOUT_SEC` | 10 s | mode 2 중 차량 무수신 → force terminate(3) |
| `POPUP_PENDING_TIMEOUT_SEC` | 60 s | mode 1(팝업 대기) 타임아웃 |
| `RE_REQUEST_GRACE_SEC` | 60 s | 재요청 grace (`connect_node.cpp`) |

TCP 끊김 시 5초 reconnect 타이머, DB 단절 시 5초 주기 재접속을 시도합니다.

## D2X 메시지 (바이너리)

| ID | 헤더 | 비고 |
|----|------|------|
| 01–04 | Registration / Deregistration | 장치 등록 |
| 05 | `05_VehicleInfo_Transmit.h` | 차량·객체 |
| 06 | `06_InfraInfo_Transmit.h` | 인프라·객체 |
| 07 | `07_Display_Transmit.h` | 표출 (전용 DB 연결) |
| 08–09 | Teleop Request / Popup | 요청·팝업 |
| 10 | `10_Teleop_Response.h` | 응답 |
| 11 | `11_ServiceInfo_Transmit.h` | 원격지원 경로/상태 |

POD는 `#pragma pack` 유지, `std::vector` 객체 배열은 pack 밖에 둡니다. 파싱 시 `sizeof(VehicleInfo_Object)` / `sizeof(InfraInfo_Object)`로 길이 검증합니다.

## C++ 소스 구성

| 파일 | 역할 |
|------|------|
| `src/main.cpp` | `rclcpp::spin(ConnectNode)` |
| `src/connect_node.cpp` | TCP 수신, 세션, 타이머, done 서비스 |
| `src/connect_conversion.cpp` | 구조체 ↔ ROS 변환 |
| `src/tcp_client.cpp` | 소켓 connect / send / recv / reconnect |
| `src/db_client.cpp` | PostgreSQL 로그·SPAT·Display 전용 연결 |
| `include/connect_node.hpp` | `ConnectNode` API·상수 |
| `include/tcp_client.hpp` / `db_client.hpp` | 클라이언트 헤더 |
| `include/01_`…`11_*.h` | D2X POD |

```
connect_node/          # C++ 관련만
├── CMakeLists.txt
├── package.xml
├── README.md
├── CHANGELOG.rst
├── include/
│   ├── connect_node.hpp
│   ├── tcp_client.hpp
│   ├── db_client.hpp
│   └── 01_…11_*.h
└── src/
    ├── main.cpp
    ├── connect_node.cpp
    ├── connect_conversion.cpp
    ├── tcp_client.cpp
    └── db_client.cpp
```

## 라이선스

MIT
