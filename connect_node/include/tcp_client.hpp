#pragma once

#include <cstring>   
#include <string>   
#include <mutex>   
#include <sys/types.h>
#include <sys/socket.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <errno.h>

// TcpClient 클래스
class TcpClient {
public:
    TcpClient();   // 소켓 초기화
    ~TcpClient();  // 연결 해제 및 자원 정리

    // 연결 관련
    bool connectToServer(const std::string &ip, int port);  // 서버 연결 시도
    void disconnect();                                      // 연결 종료
    bool isConnected() const;                               // 연결 상태 확인
    bool reconnect();                                       // 저장된 IP/Port로 재연결

    // 데이터 송수신 (문자열)
    bool sendData(const std::string &data);                 
    bool receiveData(std::string &response, int timeout_ms);

    // 데이터 송수신 (바이너리/구조체)
    bool sendData(const void* data, size_t size);          
    bool receiveData(void* buffer, size_t size,  int timeout_ms);           
    
    ssize_t recvRaw(void* buffer, size_t size);

private:
    
    int sock_;                       // 소켓 디스크립터 (-1이면 유효하지 않음)
    mutable std::mutex mutex_;               // 멀티스레드 보호용 뮤텍스

    std::string server_ip_;
    int server_port_;
};
