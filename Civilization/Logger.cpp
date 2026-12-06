#include "Logger.h"

#include <iostream>
#include <fstream>
#include <string>
#include <streambuf>

namespace {

// 丢弃所有写入的缓冲区，用于关闭控制台输出
class NullStreamBuffer : public std::streambuf {
protected:
    int overflow(int ch) override {
        return ch;
    }
    std::streamsize xsputn(const char*, std::streamsize count) override {
        return count;
    }
};

// 将写入内容同时转发到主缓冲区与日志文件（tee）
class TeeStreamBuffer : public std::streambuf {
public:
    TeeStreamBuffer() : primary_(nullptr), secondary_(nullptr) {}
    void init(std::streambuf* primary, std::streambuf* secondary) {
        primary_ = primary;
        secondary_ = secondary;
    }
protected:
    int overflow(int ch) override {
        if (ch == EOF) return traits_type::not_eof(ch);
        if (primary_) primary_->sputc(static_cast<char>(ch));
        if (secondary_) secondary_->sputc(static_cast<char>(ch));
        return ch;
    }
    std::streamsize xsputn(const char* s, std::streamsize count) override {
        if (primary_) primary_->sputn(s, count);
        if (secondary_) secondary_->sputn(s, count);
        return count;
    }
    int sync() override {
        if (primary_) primary_->pubsync();
        if (secondary_) secondary_->pubsync();
        return 0;
    }
private:
    std::streambuf* primary_;
    std::streambuf* secondary_;
};

NullStreamBuffer g_null_buffer;
std::streambuf* g_cout_buffer = nullptr;

}  // namespace

void init_console_log(bool enabled) {
    if (g_cout_buffer == nullptr) {
        g_cout_buffer = std::cout.rdbuf();
    }
    std::cout.rdbuf(enabled ? g_cout_buffer : &g_null_buffer);
}

void init_console_capture(const std::string& path) {
    // 堆分配且不释放：作为进程级 stdout 重定向，避免退出期析构顺序问题
    static std::ofstream* capture = nullptr;
    static TeeStreamBuffer* tee = nullptr;
    if (capture != nullptr) return;
    capture = new std::ofstream(path, std::ios::out);
    if (!*capture) {
        std::cerr << "无法创建控制台日志文件: " << path << std::endl;
        delete capture;
        capture = nullptr;
        return;
    }
    tee = new TeeStreamBuffer();
    tee->init(std::cout.rdbuf(), capture->rdbuf());
    std::cout.rdbuf(tee);
}
