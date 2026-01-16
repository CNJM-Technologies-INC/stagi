// SQLite adapter implementation
#include <sqlite3.h>

namespace stagi {

class SQLiteAdapter : public DatabaseAdapter {
private:
    std::string db_path;
    sqlite3* db;
    bool connected;
    bool in_transaction;
    
public:
    SQLiteAdapter(const std::string& conn_str) 
        : db_path(conn_str), db(nullptr), connected(false), in_transaction(false) {}
    
    ~SQLiteAdapter() {
        if (connected) disconnect();
    }
    
    void connect() override {
        if (db_path.empty()) {
            throw std::runtime_error("SQLite: Empty database path");
        }
        
        int rc = sqlite3_open(db_path.c_str(), &db);
        if (rc != SQLITE_OK) {
            std::string error = sqlite3_errmsg(db);
            sqlite3_close(db);
            throw std::runtime_error("SQLite: Failed to open database: " + error);
        }
        
        connected = true;
    }
    
    void disconnect() override {
        if (in_transaction) {
            rollback();
        }
        if (db) {
            sqlite3_close(db);
            db = nullptr;
        }
        connected = false;
    }
    
    bool is_connected() override {
        return connected && db != nullptr;
    }
    
    Schema introspect_schema() override {
        if (!connected) throw std::runtime_error("Not connected");
        
        Schema schema;
        
        // Get all tables
        const char* sql = "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%' AND name != '__stagi_metadata__'";
        sqlite3_stmt* stmt;
        
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to query tables: " + std::string(sqlite3_errmsg(db)));
        }
        
        std::vector<std::string> table_names;
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            const char* name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
            if (name) table_names.push_back(name);
        }
        sqlite3_finalize(stmt);
        
        // Get schema for each table
        for (const auto& table_name : table_names) {
            Table table;
            table.name = table_name;
            
            std::string pragma_sql = "PRAGMA table_info(" + quote_identifier(table_name) + ")";
            if (sqlite3_prepare_v2(db, pragma_sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
                continue;
            }
            
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                Column col;
                col.name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
                col.type = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
                col.nullable = sqlite3_column_int(stmt, 3) == 0;
                const char* dflt = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
                col.default_value = dflt ? dflt : "";
                col.primary_key = sqlite3_column_int(stmt, 5) > 0;
                table.columns.push_back(col);
            }
            sqlite3_finalize(stmt);
            
            // Get foreign keys
            std::string fk_sql = "PRAGMA foreign_key_list(" + quote_identifier(table_name) + ")";
            if (sqlite3_prepare_v2(db, fk_sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
                while (sqlite3_step(stmt) == SQLITE_ROW) {
                    ForeignKey fk;
                    fk.name = table_name + "_fk_" + std::to_string(sqlite3_column_int(stmt, 0));
                    fk.column = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
                    fk.referenced_table = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
                    fk.referenced_column = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 4));
                    table.foreign_keys.push_back(fk);
                }
                sqlite3_finalize(stmt);
            }
            
            // Load metadata if available
            load_table_metadata(table);
            
            schema.tables.push_back(table);
        }
        
        return schema;
    }
    
    void create_table(const Table& table) override {
        if (!connected) throw std::runtime_error("Not connected");
        
        std::stringstream sql;
        sql << "CREATE TABLE IF NOT EXISTS " << quote_identifier(table.name) << " (";
        
        std::vector<std::string> pk_cols;
        for (size_t i = 0; i < table.columns.size(); ++i) {
            const auto& col = table.columns[i];
            sql << quote_identifier(col.name) << " " << col.type;
            if (!col.nullable) sql << " NOT NULL";
            if (!col.default_value.empty()) sql << " DEFAULT " << col.default_value;
            if (col.primary_key) pk_cols.push_back(col.name);
            if (i < table.columns.size() - 1) sql << ", ";
        }
        
        if (!pk_cols.empty()) {
            sql << ", PRIMARY KEY (";
            for (size_t i = 0; i < pk_cols.size(); ++i) {
                sql << quote_identifier(pk_cols[i]);
                if (i < pk_cols.size() - 1) sql << ", ";
            }
            sql << ")";
        }
        
        sql << ")";
        
        char* err_msg = nullptr;
        if (sqlite3_exec(db, sql.str().c_str(), nullptr, nullptr, &err_msg) != SQLITE_OK) {
            std::string error = err_msg ? err_msg : "Unknown error";
            sqlite3_free(err_msg);
            throw std::runtime_error("Failed to create table: " + error);
        }
        
        // Store metadata about original types for reverse migrations
        store_table_metadata(table);
    }
    
    void store_table_metadata(const Table& table) {
        // Create metadata table if it doesn't exist
        const char* create_meta = 
            "CREATE TABLE IF NOT EXISTS __stagi_metadata__ ("
            "table_name TEXT NOT NULL, "
            "column_name TEXT NOT NULL, "
            "original_type TEXT, "
            "semantic_type TEXT, "
            "metadata_json TEXT, "
            "PRIMARY KEY (table_name, column_name))";
        
        char* err_msg = nullptr;
        sqlite3_exec(db, create_meta, nullptr, nullptr, &err_msg);
        if (err_msg) sqlite3_free(err_msg);
        
        // Insert metadata for each column
        for (const auto& col : table.columns) {
            if (!col.original_type.empty() || !col.semantic_type.empty()) {
                std::stringstream insert_sql;
                insert_sql << "INSERT OR REPLACE INTO __stagi_metadata__ "
                          << "(table_name, column_name, original_type, semantic_type) VALUES ("
                          << "'" << table.name << "', "
                          << "'" << col.name << "', "
                          << "'" << col.original_type << "', "
                          << "'" << col.semantic_type << "')";
                
                sqlite3_exec(db, insert_sql.str().c_str(), nullptr, nullptr, &err_msg);
                if (err_msg) sqlite3_free(err_msg);
            }
        }
    }
    
    void load_table_metadata(Table& table) {
        std::string sql = "SELECT column_name, original_type, semantic_type "
                         "FROM __stagi_metadata__ WHERE table_name = '" + table.name + "'";
        
        sqlite3_stmt* stmt;
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            std::map<std::string, std::pair<std::string, std::string>> metadata;
            
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                std::string col_name = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
                std::string orig_type = sqlite3_column_text(stmt, 1) ? 
                    reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1)) : "";
                std::string sem_type = sqlite3_column_text(stmt, 2) ? 
                    reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2)) : "";
                
                metadata[col_name] = {orig_type, sem_type};
            }
            sqlite3_finalize(stmt);
            
            // Apply metadata to columns
            for (auto& col : table.columns) {
                if (metadata.count(col.name)) {
                    col.original_type = metadata[col.name].first;
                    col.semantic_type = metadata[col.name].second;
                }
            }
        }
    }
    
    void create_index(const std::string& table_name, const Index& index) override {
        if (!connected) throw std::runtime_error("Not connected");
        
        std::stringstream sql;
        sql << "CREATE ";
        if (index.unique) sql << "UNIQUE ";
        sql << "INDEX IF NOT EXISTS " << quote_identifier(index.name) 
            << " ON " << quote_identifier(table_name) << " (";
        for (size_t i = 0; i < index.columns.size(); ++i) {
            sql << quote_identifier(index.columns[i]);
            if (i < index.columns.size() - 1) sql << ", ";
        }
        sql << ")";
        
        char* err_msg = nullptr;
        if (sqlite3_exec(db, sql.str().c_str(), nullptr, nullptr, &err_msg) != SQLITE_OK) {
            std::string error = err_msg ? err_msg : "Unknown error";
            sqlite3_free(err_msg);
            throw std::runtime_error("Failed to create index: " + error);
        }
    }
    
    size_t get_row_count(const std::string& table_name) override {
        if (!connected) throw std::runtime_error("Not connected");
        
        std::string sql = "SELECT COUNT(*) FROM " + quote_identifier(table_name);
        sqlite3_stmt* stmt;
        
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to count rows: " + std::string(sqlite3_errmsg(db)));
        }
        
        size_t count = 0;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            count = sqlite3_column_int64(stmt, 0);
        }
        sqlite3_finalize(stmt);
        
        return count;
    }
    
    DataChunk read_chunk(const std::string& table_name, size_t offset, size_t limit) override {
        if (!connected) throw std::runtime_error("Not connected");
        
        DataChunk chunk;
        chunk.table_name = table_name;
        chunk.chunk_id = offset / limit;
        
        std::stringstream sql;
        sql << "SELECT * FROM " << quote_identifier(table_name) 
            << " LIMIT " << limit << " OFFSET " << offset;
        
        sqlite3_stmt* stmt;
        if (sqlite3_prepare_v2(db, sql.str().c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to read chunk: " + std::string(sqlite3_errmsg(db)));
        }
        
        int col_count = sqlite3_column_count(stmt);
        std::vector<std::string> col_names;
        for (int i = 0; i < col_count; ++i) {
            col_names.push_back(sqlite3_column_name(stmt, i));
        }
        
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            std::map<std::string, std::optional<std::string>> row;
            for (int i = 0; i < col_count; ++i) {
                // Properly distinguish NULL from empty string
                if (sqlite3_column_type(stmt, i) == SQLITE_NULL) {
                    row[col_names[i]] = std::nullopt;  // NULL value
                } else {
                    const char* val = reinterpret_cast<const char*>(sqlite3_column_text(stmt, i));
                    row[col_names[i]] = val ? std::string(val) : "";  // Empty string or value
                }
            }
            chunk.rows.push_back(row);
        }
        sqlite3_finalize(stmt);
        
        return chunk;
    }
    
    void write_chunk(const DataChunk& chunk) override {
        if (!connected) throw std::runtime_error("Not connected");
        if (chunk.rows.empty()) return;
        
        std::vector<std::string> columns;
        for (const auto& [col, _] : chunk.rows[0]) {
            columns.push_back(col);
        }
        
        std::stringstream sql;
        sql << "INSERT INTO " << quote_identifier(chunk.table_name) << " (";
        for (size_t i = 0; i < columns.size(); ++i) {
            sql << quote_identifier(columns[i]);
            if (i < columns.size() - 1) sql << ", ";
        }
        sql << ") VALUES (";
        for (size_t i = 0; i < columns.size(); ++i) {
            sql << "?";
            if (i < columns.size() - 1) sql << ", ";
        }
        sql << ")";
        
        sqlite3_stmt* stmt;
        if (sqlite3_prepare_v2(db, sql.str().c_str(), -1, &stmt, nullptr) != SQLITE_OK) {
            throw std::runtime_error("Failed to prepare insert: " + std::string(sqlite3_errmsg(db)));
        }
        
        for (const auto& row : chunk.rows) {
            for (size_t i = 0; i < columns.size(); ++i) {
                const auto& opt_value = row.at(columns[i]);
                if (opt_value.has_value()) {
                    // Has value (could be empty string)
                    sqlite3_bind_text(stmt, i + 1, opt_value.value().c_str(), -1, SQLITE_TRANSIENT);
                } else {
                    // NULL value
                    sqlite3_bind_null(stmt, i + 1);
                }
            }
            
            if (sqlite3_step(stmt) != SQLITE_DONE) {
                sqlite3_finalize(stmt);
                throw std::runtime_error("Failed to insert row: " + std::string(sqlite3_errmsg(db)));
            }
            sqlite3_reset(stmt);
        }
        sqlite3_finalize(stmt);
    }
    
    void begin_transaction() override {
        if (!connected) throw std::runtime_error("Not connected");
        char* err_msg = nullptr;
        if (sqlite3_exec(db, "BEGIN TRANSACTION", nullptr, nullptr, &err_msg) != SQLITE_OK) {
            std::string error = err_msg ? err_msg : "Unknown error";
            sqlite3_free(err_msg);
            throw std::runtime_error("Failed to begin transaction: " + error);
        }
        in_transaction = true;
    }
    
    void commit() override {
        if (!connected) throw std::runtime_error("Not connected");
        char* err_msg = nullptr;
        if (sqlite3_exec(db, "COMMIT", nullptr, nullptr, &err_msg) != SQLITE_OK) {
            std::string error = err_msg ? err_msg : "Unknown error";
            sqlite3_free(err_msg);
            throw std::runtime_error("Failed to commit: " + error);
        }
        in_transaction = false;
    }
    
    void rollback() override {
        if (!connected) throw std::runtime_error("Not connected");
        char* err_msg = nullptr;
        sqlite3_exec(db, "ROLLBACK", nullptr, nullptr, &err_msg);
        if (err_msg) sqlite3_free(err_msg);
        in_transaction = false;
    }
    
    void create_savepoint(const std::string& name) override {
        if (!connected) throw std::runtime_error("Not connected");
        std::string sql = "SAVEPOINT " + name;
        char* err_msg = nullptr;
        if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err_msg) != SQLITE_OK) {
            std::string error = err_msg ? err_msg : "Unknown error";
            sqlite3_free(err_msg);
            throw std::runtime_error("Failed to create savepoint: " + error);
        }
    }
    
    void rollback_to_savepoint(const std::string& name) override {
        if (!connected) throw std::runtime_error("Not connected");
        std::string sql = "ROLLBACK TO " + name;
        char* err_msg = nullptr;
        sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err_msg);
        if (err_msg) sqlite3_free(err_msg);
    }
    
    void execute(const std::string& sql) override {
        if (!connected) throw std::runtime_error("Not connected");
        char* err_msg = nullptr;
        if (sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &err_msg) != SQLITE_OK) {
            std::string error = err_msg ? err_msg : "Unknown error";
            sqlite3_free(err_msg);
            throw std::runtime_error("Failed to execute SQL: " + error);
        }
    }
    
    std::string compute_checksum(const std::string& table_name) override {
        if (!connected) throw std::runtime_error("Not connected");
        
        size_t hash = get_row_count(table_name);
        
        std::string sql = "SELECT * FROM " + table_name;
        sqlite3_stmt* stmt;
        
        if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) == SQLITE_OK) {
            int col_count = sqlite3_column_count(stmt);
            
            while (sqlite3_step(stmt) == SQLITE_ROW) {
                for (int i = 0; i < col_count; ++i) {
                    const char* val = reinterpret_cast<const char*>(sqlite3_column_text(stmt, i));
                    if (val) {
                        for (const char* p = val; *p; ++p) {
                            hash = hash * 31 + *p;
                        }
                    }
                }
            }
            sqlite3_finalize(stmt);
        }
        
        std::stringstream ss;
        ss << std::hex << hash;
        return ss.str();
    }
    
    Capabilities get_capabilities() override {
        Capabilities caps;
        caps.supports_transactions = true;
        caps.supports_savepoints = true;
        caps.supports_parallel_writes = false;
        caps.supports_bulk_insert = true;
        caps.max_batch_size = 500;
        return caps;
    }
    
    std::string quote_identifier(const std::string& name) override {
        // SQLite uses double quotes for identifiers
        std::string result = "\"";
        for (char c : name) {
            if (c == '"') result += "\"\"";  // Escape quotes by doubling
            else result += c;
        }
        result += "\"";
        return result;
    }
    
    std::string map_type(const std::string& source_type) override {
        std::string upper_type = to_upper(source_type);
        
        // Handle Postgres types
        if (upper_type.find("SERIAL") != std::string::npos || 
            upper_type.find("BIGSERIAL") != std::string::npos) return "INTEGER";
        if (upper_type.find("SMALLINT") != std::string::npos) return "INTEGER";
        if (upper_type.find("BIGINT") != std::string::npos) return "INTEGER";
        if (upper_type.find("INT") != std::string::npos) return "INTEGER";
        if (upper_type.find("CHARACTER VARYING") != std::string::npos) return "TEXT";
        if (upper_type.find("VARCHAR") != std::string::npos) return "TEXT";
        if (upper_type.find("CHAR") != std::string::npos) return "TEXT";
        if (upper_type.find("TEXT") != std::string::npos) return "TEXT";
        if (upper_type.find("TIMESTAMP") != std::string::npos) return "TEXT";
        if (upper_type.find("DATE") != std::string::npos) return "TEXT";
        if (upper_type.find("TIME") != std::string::npos) return "TEXT";
        if (upper_type.find("BOOLEAN") != std::string::npos) return "INTEGER";
        if (upper_type.find("BOOL") != std::string::npos) return "INTEGER";
        if (upper_type.find("DOUBLE PRECISION") != std::string::npos) return "REAL";
        if (upper_type.find("REAL") != std::string::npos) return "REAL";
        if (upper_type.find("FLOAT") != std::string::npos) return "REAL";
        if (upper_type.find("NUMERIC") != std::string::npos) return "REAL";
        if (upper_type.find("DECIMAL") != std::string::npos) return "REAL";
        if (upper_type.find("BYTEA") != std::string::npos) return "BLOB";
        if (upper_type.find("BLOB") != std::string::npos) return "BLOB";
        if (upper_type.find("BINARY") != std::string::npos) return "BLOB";
        if (upper_type.find("UUID") != std::string::npos) return "TEXT";
        if (upper_type.find("JSON") != std::string::npos) return "TEXT";
        if (upper_type.find("ARRAY") != std::string::npos) return "TEXT";
        
        // Default fallback
        return "TEXT";
    }
    
private:
    std::string to_upper(const std::string& str) {
        std::string result = str;
        std::transform(result.begin(), result.end(), result.begin(), ::toupper);
        return result;
    }
};

// Register SQLite adapter
struct SQLiteAdapterRegistrar {
    SQLiteAdapterRegistrar() {
        AdapterFactory::register_adapter("sqlite", [](const std::string& conn) {
            return std::make_unique<SQLiteAdapter>(conn);
        });
    }
};

static SQLiteAdapterRegistrar sqlite_registrar;

} // namespace stagi
