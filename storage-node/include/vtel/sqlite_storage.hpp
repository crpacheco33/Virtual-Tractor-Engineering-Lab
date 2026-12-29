#pragma once

#include "vtel/storage_engine.hpp"

#include <cstdint>
#include <deque>
#include <string>

struct sqlite3;

namespace vtel {

inline constexpr std::size_t kStorageQueueCapacity = 1024;

class SqliteStorage : public StorageEngine {
public:
    explicit SqliteStorage(std::string path);
    ~SqliteStorage() override;

    SqliteStorage(const SqliteStorage&) = delete;
    SqliteStorage& operator=(const SqliteStorage&) = delete;

    bool open();
    void close();
    void set_available(bool available);

    bool append_batch(const std::vector<TelemetryRecord>& records) override;
    std::vector<TelemetryRecord> query_range(const std::string& run_id,
                                             const std::string& start_time_ns,
                                             const std::string& end_time_ns,
                                             std::size_t limit = 0) override;
    bool flush() override;
    StorageHealth health() const override;

    const std::string& path() const { return path_; }

private:
    bool write_record(const TelemetryRecord& record);

    std::string path_;
    sqlite3* db_ = nullptr;
    bool available_ = true;
    std::deque<TelemetryRecord> queue_;
    std::uint64_t dropped_ = 0;
};

}  // namespace vtel
