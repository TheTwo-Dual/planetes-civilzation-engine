// ============================================================
// ISerializable.h - serialization contract + version negotiation
//
// Phase 4 delivers the contract only: how a System State declares
// its schema version and moves its fields through a SnapshotWriter
// / SnapshotReader. The concrete byte format is intentionally left
// to a future backend; this phase ships an in-memory backend for
// contract and round-trip testing.
// ============================================================
#ifndef CIVILIZATION_ISERIALIZABLE_H
#define CIVILIZATION_ISERIALIZABLE_H

#include <cstdint>
#include <string>

// Global schema version understood by this build. A snapshot whose
// header records a higher version is rejected (see read_snapshot_header).
static constexpr uint32_t kSnapshotSchemaVersion = 20;

class SnapshotWriter {
public:
    virtual ~SnapshotWriter() = default;

    virtual void write_u32(uint32_t value) = 0;
    virtual void write_i64(int64_t value) = 0;
    virtual void write_double(double value) = 0;
    virtual void write_string(const std::string& value) = 0;
};

class SnapshotReader {
public:
    virtual ~SnapshotReader() = default;

    virtual uint32_t read_u32() = 0;
    virtual int64_t read_i64() = 0;
    virtual double read_double() = 0;
    virtual std::string read_string() = 0;
};

class ISerializable {
public:
    virtual ~ISerializable() = default;

    virtual uint32_t schema_version() const = 0;
    virtual void serialize_into(SnapshotWriter& out) const = 0;
    virtual void deserialize_from(SnapshotReader& in) = 0;
};

// Version-negotiation helpers. The header carries the writer's schema
// version; readers accept versions <= kSnapshotSchemaVersion and reject
// newer ones without consuming the payload.
inline void write_snapshot_header(SnapshotWriter& out, uint32_t version) {
    out.write_u32(version);
}

inline bool read_snapshot_header(SnapshotReader& in, uint32_t& version) {
    version = in.read_u32();
    return version <= kSnapshotSchemaVersion;
}

#endif // CIVILIZATION_ISERIALIZABLE_H
