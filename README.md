# KIAPI Teleoperation Connection

## 개요  
**(과-22) 클라우드 기반 자율주행 차량 오류 및 한계 상황 지능형 원격지원 기술 개발**  
원격지원 시나리오 / 통신 인터페이스 / 데이터셋 공개(예정):  
https://kiapi-msit-22.github.io/  

## 서버-쿠버네티스 통신  
<img src="figures/connection_intro.png" width="100%" height="100%" title="connection_intro" alt="connection_intro"></img>
D2X 단말기가 전송한 자율주행차량/엣지 인프라 정보를 이용하기 위한 데이터 송수신 프로그램  
D2X 단말기가 전송한 자율주행차량/엣지 인프라 데이터를 ROS2 메시지 형식으로 발행  
원격지원 회피경로를 D2X 단말기로 전송하여 자율주행차량의 원격지원 서비스를 제공  

### 사용 예시
<img src="figures/connection_example.png" width="100%" height="100%" title="connection_example" alt="connection_example"></img>
각 자율주행차량에 장착된 D2X 단말기가 수집한 자율주행차량 정보를 KIAPI 서버로 송신  
데이터 처리 장치는 **connect_node**를 이용하여 서버로 송신된 자율주행차량 데이터를 가공/사용


## 실행 환경
Ubuntu 22.04  
ROS2 Humble  

## A. 파일 다운로드
```shell
git clone https://github.com/wogh3569/kiapi_teleoperation_connection.git
```

## B. 서버 주소 설정
```cpp
#define SERVER_IP "YOUR_SERVER_IP"
#define SERVER_PORT YOUR_SERVER_PORT
```
line 7-8

```cpp
db_client_ = std::make_shared<DbClient>("YOUR_DATABASE_IP", YOUR_DATABASE_PORT, "YOUR_DATABASE_NAME", "ID", "PASSWORD");
```
line 133

## C. 프로그램 설치
```shell
colcon build
```

## D. 프로그램 실행
```shell
ros2 run connect_node connect_node
```

## E. 프로그램 구조
<img src="figures/rosgraph.png" width="100%" height="100%" title="rosgraph" alt="rosgraph"></img>


### Published Topics
> 서버 수신 데이터  
/server/vehicle_info (vehicle_info_msgs/VehicleInfoTransmit): 차량 정보  
/server/infra_info (infra_info_msgs/InfraInfoTransmit): 인프라 정보  
/server/tele_request (tele_req_msgs/TeleopRequest): 원격지원 요청 정보  
/server/tele_response (tele_res_msgs/TeleopResponse): 원격지원 응답 정보  
/server/service_info (service_info_msgs/ServiceInfoTransmit): 원격지원 서비스 정보    
/server/traffic_light (traffic_light_msgs/TrafficLight): 신호 현시 정보  

> 서버 연결 상태 정보  
/server/connection_status (std_msgs/String): 서버 연결 상태    
/server/event_log (std_msgs/String): 서버 이벤트 발생 로그  

### Subscribed Topics

> 서버 송신 데이터  
/server/display_out (service_info_msgs/ServiceInfoTransmit): 시각화 표출 데이터  

> 원격지원 상태 정보
/server/service_info (display_info_msgs/DisplayInfoTransmit): 원격지원 서비스 정보  
/ui/panel_status (error_injection_msgs/ErrorInjectionTransmit): 서버/데이터베이스 연결 상태  