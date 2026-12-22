// main.cpp
#include "connect_node.hpp"
#include <fstream>
#include <chrono>

// #region agent log
static void agent_dbg_main(const char* msg) {
  try {
    std::ofstream ofs("/home/kiapi/teleoperation/.kiapi_log/debug-b8e712.log", std::ios::app);
    if (!ofs) return;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    ofs << "{\"sessionId\":\"b8e712\",\"runId\":\"pre-fix\",\"hypothesisId\":\"E\",\"location\":\"main.cpp\",\"message\":\""
        << msg << "\",\"data\":{},\"timestamp\":" << ms << "}\n";
  } catch (...) {}
}
// #endregion

int main(int argc, char *argv[]) {
  rclcpp::init(argc, argv);
  // #region agent log
  agent_dbg_main("main: after rclcpp::init, before spin");
  // #endregion
  auto node = std::make_shared<ConnectNode>();
  rclcpp::spin(node);
  // #region agent log
  agent_dbg_main("main: spin returned (SIGINT/shutdown path)");
  // #endregion
  rclcpp::shutdown();
  // #region agent log
  agent_dbg_main("main: after rclcpp::shutdown");
  // #endregion
  return 0;
}
