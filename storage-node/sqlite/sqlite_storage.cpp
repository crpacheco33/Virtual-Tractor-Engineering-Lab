#include "vtel/sqlite_storage.hpp"

#include "sqlite3.h"
#include "vtel/storage_path.hpp"

#include <cstdint>

namespace vtel {

SqliteStorage::SqliteStorage(std::string path) : path_(std::move(path)) {}

SqliteStorage::~SqliteStorage() {
    close();
}

bool SqliteStorage::open() {
    close();
    if (storage_path_is_forbidden(path_)) {
        return false;
    }
    if (sqlite3_open(path_.c_str(), &db_) != SQLITE_OK) {
        close();
        return false;
    }

    const char* sql =
        "CREATE TABLE IF NOT EXISTS telemetry ("
        "id INTEGER PRIMARY KEY,"
        "schema_version INTEGER NOT NULL,"
        "run_id TEXT NOT NULL,"
        "source_id TEXT NOT NULL,"
        "sequence TEXT NOT NULL,"
        "simulation_time_ns TEXT NOT NULL,"
        "signal TEXT NOT NULL,"
        "value REAL NOT NULL,"
        "unit TEXT NOT NULL,"
        "quality TEXT NOT NULL,"
        "provenance TEXT NOT NULL"
        ");"
        "CREATE INDEX IF NOT EXISTS idx_telemetry_run_time "
        "ON telemetry(run_id, simulation_time_ns);"
        "CREATE INDEX IF NOT EXISTS idx_telemetry_signal "
        "ON telemetry(run_id, signal, source_id);";
    char* error = nullptr;
    if (sqlite3_exec(db_, sql, nullptr, nullptr, &error) != SQLITE_OK) {
        sqlite3_free(error);
        close();
        return false;
    }
    available_ = true;
    return true;
}

void SqliteStorage::close() {
    if (db_ != nullptr) {
        sqlite3_close(db_);
        db_ = nullptr;
    }
}

void SqliteStorage::set_available(bool available) {
    available_ = available;
}

bool SqliteStorage::write_record(const TelemetryRecord& record) {
    if (db_ == nullptr) {
        return false;
    }
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT INTO telemetry(schema_version, run_id, source_id, sequence, simulation_time_ns, "
        "signal, value, unit, quality, provenance) VALUES(?,?,?,?,?,?,?,?,?,?)";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }
    sqlite3_bind_int(stmt, 1, record.schema_version);
    sqlite3_bind_text(stmt, 2, record.run_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, record.source_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 4, record.sequence.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5, record.simulation_time_ns.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, record.signal.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 7, record.value);
    sqlite3_bind_text(stmt, 8, record.unit.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 9, record.quality.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 10, record.provenance.c_str(), -1, SQLITE_TRANSIENT);
    const bool ok = sqlite3_step(stmt) == SQLITE_DONE;
    sqlite3_finalize(stmt);
    return ok;
}

bool SqliteStorage::append_batch(const std::vector<TelemetryRecord>& records) {
    if (!available_ || db_ == nullptr) {
        dropped_ += records.size();
        return false;
    }
    for (const auto& record : records) {
        if (queue_.size() >= kStorageQueueCapacity) {
            ++dropped_;
            continue;
        }
        queue_.push_back(record);
    }
    return flush();
}

bool SqliteStorage::flush() {
    if (!available_ || db_ == nullptr) {
        return false;
    }
    while (!queue_.empty()) {
        if (!write_record(queue_.front())) {
            return false;
        }
        queue_.pop_front();
    }
    return true;
}

std::vector<TelemetryRecord> SqliteStorage::query_range(const std::string& run_id,
                                                       const std::string& start_time_ns,
                                                       const std::string& end_time_ns) {
    std::vector<TelemetryRecord> rows;
    if (db_ == nullptr) {
        return rows;
    }
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT schema_version, run_id, source_id, sequence, simulation_time_ns, signal, value, "
        "unit, quality, provenance FROM telemetry "
        "WHERE run_id = ? AND CAST(simulation_time_ns AS INTEGER) >= CAST(? AS INTEGER) "
        "AND CAST(simulation_time_ns AS INTEGER) <= CAST(? AS INTEGER) "
        "ORDER BY CAST(simulation_time_ns AS INTEGER), id";
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return rows;
    }
    sqlite3_bind_text(stmt, 1, run_id.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, start_time_ns.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, end_time_ns.c_str(), -1, SQLITE_TRANSIENT);
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        TelemetryRecord record;
        record.schema_version = sqlite3_column_int(stmt, 0);
        record.run_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        record.source_id = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        record.sequence = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
        record.simulation_time_ns = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
        record.signal = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
        record.value = sqlite3_column_double(stmt, 6);
        record.unit = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 7));
        record.quality = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 8));
        record.provenance = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 9));
        rows.push_back(record);
    }
    sqlite3_finalize(stmt);
    return rows;
}

StorageHealth SqliteStorage::health() const {
    StorageHealth health;
    health.backend = "sqlite";
    health.available = available_ && db_ != nullptr;
    health.detail = health.available ? path_ : "storage unavailable";
    health.queued = queue_.size();
    health.dropped = dropped_;
    return health;
}

}  // namespace vtel
