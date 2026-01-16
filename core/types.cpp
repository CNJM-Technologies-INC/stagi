// Core type definitions

namespace stagi {

enum class MigrationStage {
    PREFLIGHT,
    SNAPSHOT,
    PREPARE,
    SCHEMA,
    DATA,
    VERIFY,
    COMMIT,
    CLEANUP,
    COMPLETE,
    FAILED
};

enum class VerificationLevel {
    NONE,
    BASIC,      // Row counts only
    STANDARD,   // Row counts + checksums
    FULL        // Deep validation with sampling
};

struct Column {
    std::string name;
    std::string type;
    bool nullable;
    std::string default_value;
    bool primary_key;
    
    // Metadata for preserving original type information across migrations
    std::string original_type;      // Original type from source database
    std::string semantic_type;      // Semantic type hint (e.g., "boolean", "timestamp", "uuid")
    std::map<std::string, std::string> metadata;  // Additional metadata
};

struct ForeignKey {
    std::string name;
    std::string column;
    std::string referenced_table;
    std::string referenced_column;
};

struct Index {
    std::string name;
    std::vector<std::string> columns;
    bool unique;
};

struct Table {
    std::string name;
    std::vector<Column> columns;
    std::vector<ForeignKey> foreign_keys;
    std::vector<Index> indexes;
};

struct Schema {
    std::vector<Table> tables;
};

struct DataChunk {
    std::string table_name;
    size_t chunk_id;
    // Use optional to distinguish NULL from empty string
    std::vector<std::map<std::string, std::optional<std::string>>> rows;
};

struct MigrationConfig {
    std::string source_type;
    std::string source_connection;
    std::string target_type;
    std::string target_connection;
    
    std::vector<std::string> include_tables;
    std::vector<std::string> exclude_tables;
    std::map<std::string, std::string> type_mappings;
    
    size_t chunk_size = 10000;
    size_t parallel_tables = 4;
    size_t batch_size = 1000;
    
    size_t max_retries = 3;
    size_t retry_delay_ms = 1000;
    
    // Safety limits
    size_t max_row_size_mb = 100;  // Max size per row in MB
    size_t max_memory_mb = 2048;   // Max memory usage in MB
    
    VerificationLevel verification_level = VerificationLevel::STANDARD;
    bool backup_before_migration = true;
    size_t backup_retention_days = 7;
    
    // Transaction isolation
    std::string isolation_level = "REPEATABLE READ";  // or "SERIALIZABLE"
};

struct MigrationProgress {
    std::string migration_id;
    MigrationStage stage;
    std::string current_table;
    size_t tables_completed;
    size_t tables_total;
    size_t rows_migrated;
    size_t rows_total;
    std::chrono::system_clock::time_point start_time;
    std::chrono::system_clock::time_point last_update;
};

struct Capabilities {
    bool supports_transactions;
    bool supports_savepoints;
    bool supports_parallel_writes;
    bool supports_bulk_insert;
    size_t max_batch_size;
};

} // namespace stagi
