#include "tcp_client.hpp"
#include <fstream>
#include <chrono>

TcpClient::TcpClient() : sock_(-1), server_port_(0) {}
TcpClient::~TcpClient() {
    disconnect();
}

// 서버 연결
bool TcpClient::connectToServer(const std::string &ip, int port) {
    std::lock_guard<std::mutex> lock(mutex_);

    sock_ = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_ < 0) return false;

    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);
    inet_pton(AF_INET, ip.c_str(), &server_addr.sin_addr);

    bool result = connect(sock_, (sockaddr *)&server_addr, sizeof(server_addr)) >= 0;
    if (result) {
        server_ip_ = ip;
        server_port_ = port;

        // TCP Keep-Alive 설정 (연결 유지 강화 및 장애 감지 가속)
        int optval = 1;
        setsockopt(sock_, SOL_SOCKET, SO_KEEPALIVE, &optval, sizeof(optval));
        
        int keepidle = 5;   // 5초 동안 데이터 없으면 탐지 시작
        int keepintvl = 1;  // 1초 간격으로 확인 패킷 전송
        int keepcnt = 3;    // 3회 실패 시 연결 해제 판정
        setsockopt(sock_, SOL_TCP, TCP_KEEPIDLE, &keepidle, sizeof(keepidle));
        setsockopt(sock_, SOL_TCP, TCP_KEEPINTVL, &keepintvl, sizeof(keepintvl));
        setsockopt(sock_, SOL_TCP, TCP_KEEPCNT, &keepcnt, sizeof(keepcnt));

    } else {
        close(sock_);
        sock_ = -1;
    }

    return result;
}

// 연결 해제
void TcpClient::disconnect() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (sock_ >= 0) {
        close(sock_);
        sock_ = -1;
    }
}

// 연결 상태 확인
bool TcpClient::isConnected() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (sock_ < 0) return false;

    // 1. 소켓 에러 체크
    int error = 0;
    socklen_t len = sizeof(error);
    if (getsockopt(sock_, SOL_SOCKET, SO_ERROR, &error, &len) < 0) return false;
    if (error != 0) return false;

    // 2. 가독성 체크 (recv PEEK)
    fd_set read_fds;
    FD_ZERO(&read_fds);
    FD_SET(sock_, &read_fds);

    struct timeval timeout = {0, 0};
    int result = select(sock_ + 1, &read_fds, nullptr, nullptr, &timeout);

    if (result < 0) return false;         
    if (result == 0) return true;         

    if (FD_ISSET(sock_, &read_fds)) {
        char buf;
        ssize_t bytes = recv(sock_, &buf, 1, MSG_PEEK | MSG_DONTWAIT);
        if (bytes == 0) return false;    
        if (bytes < 0 && errno != EAGAIN && errno != EWOULDBLOCK)
            return false;                
    }

    return true;
}

// 문자열 송신
bool TcpClient::sendData(const std::string &data) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (sock_ < 0) return false;

    const char* ptr = data.c_str();
    size_t total_sent = 0;
    size_t size = data.size();

    while (total_sent < size) {
        ssize_t sent = send(sock_, ptr + total_sent, size - total_sent, 0);
        if (sent <= 0) return false;
        total_sent += sent;
    }

    return true;
}

// 문자열 수신
bool TcpClient::receiveData(std::string &response, int timeout_ms) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (sock_ < 0) return false;

    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(sock_, &fds);

    timeval tv{};
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (timeout_ms % 1000) * 1000;

    int ret = select(sock_ + 1, &fds, nullptr, nullptr, &tv);
    if (ret > 0 && FD_ISSET(sock_, &fds)) {
        char buffer[1024] = {};
        ssize_t len = recv(sock_, buffer, sizeof(buffer), 0);
        if (len > 0) {
            response.assign(buffer, len);
            return true;
        } else if (len == 0) {
            disconnect();  
        }
    }

    return false;
}

// 구조체/바이너리 데이터 전송
bool TcpClient::sendData(const void* data, size_t size) { 
    if (data == nullptr) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_); 
    if (sock_ < 0) return false; 
    
    const char* ptr = static_cast<const char*>(data); 
    size_t total_sent = 0;
    while (total_sent < size) {
        ssize_t sent = send(sock_, ptr + total_sent, size - total_sent, 0);
        if (sent <= 0) return false;
        total_sent += sent;
    }
    return true;
}
// 구조체/바이너리 데이터 수신
bool TcpClient::receiveData(void* buffer, size_t size, int timeout_ms) {
    if (!buffer) return false;

    std::lock_guard<std::mutex> lock(mutex_);
    if (sock_ < 0) return false;

    char* ptr = static_cast<char*>(buffer);
    size_t total_received = 0;
    auto start_time = std::chrono::steady_clock::now();

    while (total_received < size) {

        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - start_time
        ).count();
        int remaining_ms = timeout_ms - static_cast<int>(elapsed);
        if (remaining_ms <= 0) return false; 

        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(sock_, &readfds);

        struct timeval tv;
        tv.tv_sec = remaining_ms / 1000;
        tv.tv_usec = (remaining_ms % 1000) * 1000;

        int sel_ret = select(sock_ + 1, &readfds, nullptr, nullptr, &tv);
        if (sel_ret > 0) {
      
            ssize_t received = recv(sock_, ptr + total_received, size - total_received, 0);
            if (received > 0) {
                total_received += received;
            } else if (received == 0) {
                return false;
            } else {
                if (errno == EINTR) continue;
                return false; 
            }
        } else if (sel_ret == 0) {
            return false;
        } else {
            if (errno == EINTR) continue;
            return false; 
        }
    }

    return true;
}

// 재연결
bool TcpClient::reconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (server_ip_.empty() || server_port_ == 0) return false;

    if (sock_ >= 0) {
        close(sock_);
        sock_ = -1;
    }

    sock_ = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_ < 0) return false;

    sockaddr_in server_addr{};
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(server_port_);
    inet_pton(AF_INET, server_ip_.c_str(), &server_addr.sin_addr);

    // #region agent log
    const auto t0 = std::chrono::steady_clock::now();
    // #endregion
    bool result = connect(sock_, (sockaddr *)&server_addr, sizeof(server_addr)) >= 0;
    // #region agent log
    try {
        const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count();
        std::ofstream ofs("/home/kiapi/teleoperation/.cursor/debug-b8e712.log", std::ios::app);
        if (ofs) {
            const auto wall = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            ofs << "{\"sessionId\":\"b8e712\",\"runId\":\"pre-fix\",\"hypothesisId\":\"D\",\"location\":\"tcp_client.cpp:reconnect\",\"message\":\"blocking connect finished\",\"data\":{\"ok\":"
                << (result ? "true" : "false") << ",\"duration_ms\":" << ms
                << ",\"errno\":" << (result ? 0 : errno)
                << "},\"timestamp\":" << wall << "}\n";
        }
    } catch (...) {}
    // #endregion
    if (result) {
        int optval = 1;
        setsockopt(sock_, SOL_SOCKET, SO_KEEPALIVE, &optval, sizeof(optval));

        int keepidle = 5;   // 5초 동안 데이터 없으면 탐지 시작
        int keepintvl = 1;  // 1초 간격으로 확인 패킷 전송
        int keepcnt = 3;    // 3회 실패 시 연결 해제 판정
        setsockopt(sock_, SOL_TCP, TCP_KEEPIDLE, &keepidle, sizeof(keepidle));
        setsockopt(sock_, SOL_TCP, TCP_KEEPINTVL, &keepintvl, sizeof(keepintvl));
        setsockopt(sock_, SOL_TCP, TCP_KEEPCNT, &keepcnt, sizeof(keepcnt));
    } else {
        // leave failed socket cleaned up so next attempt starts fresh
        close(sock_);
        sock_ = -1;
    }
    return result;
}

ssize_t TcpClient::recvRaw(void* buffer, size_t size) {
    int s;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (sock_ < 0) return -1;
        s = sock_;
    }
    // Mutex를 푼 상태에서 recv (블로킹 허용)
    return ::recv(s, buffer, size, 0);
}
