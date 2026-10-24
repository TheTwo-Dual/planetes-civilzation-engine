// ============================================================
// MemorySnapshot.h - in-memory SnapshotWriter / SnapshotReader
//
// A backend used by the serialization contract tests. It stores the
// primitive writes back-to-back in a byte buffer so a serializer can
// be round-tripped without committing to an on-disk format.
// ============================================================
#ifndef CIVILIZATION_MEMORYSNAPSHOT_H
#define CIVILIZATION_MEMORYSNAPSHOT_H

#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "contracts/ISerializable.h"

class MemorySnapshotWriter : public SnapshotWriter {
public:
    void write_u32(uint32_t value) override { append(&value, sizeof(value)); }
    void write_i64(int64_t value) override { append(&value, sizeof(value)); }
    void write_double(double value) override { append(&value, sizeof(value)); }
    void write_string(const std::string& value) override {
        write_u32(static_cast<uint32_t>(value.size()));
        append(value.data(), value.size());
    }

    const std::vector<uint8_t>& bytes() const { return buf_; }
    size_t size() const { return buf_.size(); }

private:
    void append(const void* data, size_t size) {
        const uint8_t* first = static_cast<const uint8_t*>(data);
        buf_.insert(buf_.end(), first, first + size);
    }

    std::vector<uint8_t> buf_;
};

class MemorySnapshotReader : public SnapshotReader {
public:
    explicit MemorySnapshotReader(const std::vector<uint8_t>& bytes) : buf_(bytes) {}

    uint32_t read_u32() override {
        uint32_t value = 0;
        read(&value, sizeof(value));
        return value;
    }

    int64_t read_i64() override {
        int64_t value = 0;
        read(&value, sizeof(value));
        return value;
    }

    double read_double() override {
        double value = 0.0;
        read(&value, sizeof(value));
        return value;
    }

    std::string read_string() override {
        uint32_t size = read_u32();
        if (size > buf_.size() - pos_) throw std::runtime_error("snapshot underflow");
        std::string value(reinterpret_cast<const char*>(buf_.data() + pos_), size);
        pos_ += size;
        return value;
    }

    bool eof() const { return pos_ == buf_.size(); }
    size_t remaining() const { return buf_.size() - pos_; }

private:
    void read(void* out, size_t size) {
        if (size > buf_.size() - pos_) throw std::runtime_error("snapshot underflow");
        std::memcpy(out, buf_.data() + pos_, size);
        pos_ += size;
    }

    const std::vector<uint8_t>& buf_;
    size_t pos_ = 0;
};

#endif // CIVILIZATION_MEMORYSNAPSHOT_H
