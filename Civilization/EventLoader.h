// ============================================================
// EventLoader.h - 外置事件表（events.txt）加载器
// 纯文本 key=value / [event] 分段，不依赖第三方 JSON/INI 库。
// ============================================================
#ifndef CIVILIZATION_EVENT_LOADER_H
#define CIVILIZATION_EVENT_LOADER_H

#include <string>

// 读取指定事件表；缺失或格式错误时返回 false，并保留空/部分有效事件，不抛异常。
bool load_story_events_file(const std::string& path);

// 按 CIV_EVENTS_PATH、data/events.txt、可执行文件旁 data/events.txt 的顺序查找。
bool load_story_events_default();

// 移除已加载的外置事件，保留 C++ 内置事件。
void clear_story_events();

#endif  // CIVILIZATION_EVENT_LOADER_H
