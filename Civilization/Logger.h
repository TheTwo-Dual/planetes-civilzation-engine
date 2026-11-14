// ============================================================
// Logger.h - 控制台日志开关
// 关闭后屏蔽所有 std::cout 常规日志输出，std::cerr 错误信息仍保留
// ============================================================
#ifndef CIVILIZATION_LOGGER_H
#define CIVILIZATION_LOGGER_H

#include <string>

// 初始化控制台日志开关，应在 main 起始处调用一次
void init_console_log(bool enabled);

// 将 stdout 内容同时写入指定文件（调试模式下另存控制台日志）
void init_console_capture(const std::string& path);

#endif // CIVILIZATION_LOGGER_H
