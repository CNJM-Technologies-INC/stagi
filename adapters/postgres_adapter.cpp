#include <libpq-fe.h>

namespace stagi {

class PostgresAdapter : public DatabaseAdapter {
private:
    std::string connection_string;
    PGconn* conn;
    bool connected;
    bool in_transaction;
    
public:
    PostgresAdapter(const std::string& conn_str) 
        : connection_string(conn_str), conn(nullptr), connected(false), in_transaction(false) {}
    
    ~PostgresAdapter() {
        if (connected) disconnect();
    }
    
    void connect() override {
        if (connection_string.empty()) {
            throw std::runtime_error("PostgreSQL: Empty connection string");
        }
        
        // Parse connection string: user:password@host:port/database
        // Convert to libpq format: host=... port=... user=... password=... dbname=...
        std::string user, password, host, port, dbname;
        
        size_t at_pos = connection_string.find('@');
        size_t colon_pos = connection_string.find(':');
        size_t slash_pos = connection_string.find('/', at_pos);
        size_t port_colon = connection_string.find(':', colon_pos + 1);
        
        if (at_pos != std::string::npos && colon_pos != std::string::npos) {
            user = connection_string.substr(0, colon_pos);
            password = connection_string.substr(colon_pos + 1, at_pos - colon_pos - 1);
            
            if (port_colon != std::string::npos && port_colon < slash_pos) {
                host = connection_string.substr(at_pos + 1, port_colon - at_pos - 1);
                port = connection_string.substr(port_colon + 1, slash_pos - port_colon - 1);
            } else {
                host = connection_string.substr(at_pos + 1, slash_pos - at_pos - 1);
                port = "5432";
            }
            
            if (slash_pos != std::string::npos) {
                dbname = connection_string.substr(slash_pos + 1);
            }
        }
        
        std::string conninfo = "host=" + host + " port=" + port + " user=" + user + 
                              " password=" + password + " dbname=" + dbname + 
                              " connect_timeout=10";
        
        std::cout << "DEBUG: Connecting to PostgreSQL: host=" << host << " port=" << port << 
                     " user=" << user << " dbname=" << dbname << std::endl;
        
        conn = PQconnectdb(conninfo.c_str());
        
        std::cout << "DEBUG: Connection attempt completed" << std::endl;
        
        if (PQstatus(conn) != CONNECTION_OK) {
            std::string error = PQerrorMessage(conn);
            PQfinish(conn);
            conn = nullptr;
            throw std::runtime_error("PostgreSQL: Connection failed: " + error);
        }
        
        std::cout << "DEBUG: PostgreSQL connected successfully" << std::endl;
        connected = true;
    }
    
    void disconnect() override {
        if (in_transaction) {
            rollback();
        }
        if (conn) {
            PQfinish(conn);
            conn = nullptr;
        }
        connected = false;
    }
    
    bool is_connected() override {
        return connected && conn != nullptr && PQstatus(conn) == CONNECTION_OK;
    }
    
    Schema introspect_schema() override {
        if (!connected) throw std::runtime_error("Not connected");
        
        Schema schema;
        
        const char* sql = "SELECT table_name FROM information_schema.tables "
                         "WHERE table_schema = 'public' AND table_type = 'BASE TABLE'";
        
        PGresult* res = PQexec(conn, sql);
        if (PQresultStatus(res) != PGRES_TUPLES_OK) {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Failed to query tables: " + error);
        }
        
        std::vector<std::string> table_names;
        int rows = PQntuples(res);
        for (int i = 0; i < rows; ++i) {
            table_names.push_back(PQgetvalue(res, i, 0));
        }
        PQclear(res);
        
        for (const auto& table_name : table_names) {
            Table table;
            table.name = table_name;
            
            std::string col_sql = "SELECT column_name, data_type, is_nullable, column_default "
                                 "FROM information_schema.columns "
                                 "WHERE table_schema = 'public' AND table_name = '" + escape_sql(table_name) + "' "
                                 "ORDER BY ordinal_position";
            
            res = PQexec(conn, col_sql.c_str());
            if (PQresultStatus(res) == PGRES_TUPLES_OK) {
                int col_rows = PQntuples(res);
                for (int i = 0; i < col_rows; ++i) {
                    Column col;
                    col.name = PQgetvalue(res, i, 0);
                    col.type = PQgetvalue(res, i, 1);
                    col.nullable = std::string(PQgetvalue(res, i, 2)) == "YES";
                    col.default_value = PQgetisnull(res, i, 3) ? "" : PQgetvalue(res, i, 3);
                    col.primary_key = false;
                    
                    // Store original type and infer semantic type
                    col.original_type = col.type;
                    col.semantic_type = infer_semantic_type(col.type);
                    
                    table.columns.push_back(col);
                }
            }
            PQclear(res);
            
            // Get foreign keys
            std::string fk_sql = 
                "SELECT "
                "    tc.constraint_name, "
                "    kcu.column_name, "
                "    ccu.table_name AS foreign_table_name, "
                "    ccu.column_name AS foreign_column_name "
                "FROM information_schema.table_constraints AS tc "
                "JOIN information_schema.key_column_usage AS kcu "
                "    ON tc.constraint_name = kcu.constraint_name "
                "    AND tc.table_schema = kcu.table_schema "
                "JOIN information_schema.constraint_column_usage AS ccu "
                "    ON ccu.constraint_name = tc.constraint_name "
                "    AND ccu.table_schema = tc.table_schema "
                "WHERE tc.constraint_type = 'FOREIGN KEY' "
                "    AND tc.table_schema = 'public' "
                "    AND tc.table_name = '" + escape_sql(table_name) + "'";
            
            res = PQexec(conn, fk_sql.c_str());
            if (PQresultStatus(res) == PGRES_TUPLES_OK) {
                int fk_rows = PQntuples(res);
                for (int i = 0; i < fk_rows; ++i) {
                    ForeignKey fk;
                    fk.name = PQgetvalue(res, i, 0);
                    fk.column = PQgetvalue(res, i, 1);
                    fk.referenced_table = PQgetvalue(res, i, 2);
                    fk.referenced_column = PQgetvalue(res, i, 3);
                    table.foreign_keys.push_back(fk);
                }
            }
            PQclear(res);
            
            schema.tables.push_back(table);
        }
        
        return schema;
    }
    
    std::string infer_semantic_type(const std::string& pg_type) {
        std::string upper = to_upper(pg_type);
        
        if (upper.find("BOOL") != std::string::npos) return "boolean";
        if (upper.find("TIMESTAMP") != std::string::npos) return "timestamp";
        if (upper.find("DATE") != std::string::npos && upper.find("TIMESTAMP") == std::string::npos) return "date";
        if (upper.find("TIME") != std::string::npos && upper.find("TIMESTAMP") == std::string::npos) return "time";
        if (upper.find("UUID") != std::string::npos) return "uuid";
        if (upper.find("JSON") != std::string::npos) return "json";
        if (upper.find("SERIAL") != std::string::npos) return "serial";
        if (upper.find("INT") != std::string::npos || upper.find("BIGINT") != std::string::npos) return "integer";
        if (upper.find("NUMERIC") != std::string::npos || upper.find("DECIMAL") != std::string::npos) return "decimal";
        if (upper.find("REAL") != std::string::npos || upper.find("DOUBLE") != std::string::npos) return "float";
        if (upper.find("TEXT") != std::string::npos || upper.find("VARCHAR") != std::string::npos || upper.find("CHAR") != std::string::npos) return "string";
        if (upper.find("BYTEA") != std::string::npos) return "binary";
        
        return "unknown";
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
        
        PGresult* res = PQexec(conn, sql.str().c_str());
        if (PQresultStatus(res) != PGRES_COMMAND_OK) {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Failed to create table: " + error);
        }
        PQclear(res);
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
        
        PGresult* res = PQexec(conn, sql.str().c_str());
        if (PQresultStatus(res) != PGRES_COMMAND_OK) {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Failed to create index: " + error);
        }
        PQclear(res);
    }
    
    size_t get_row_count(const std::string& table_name) override {
        if (!connected) throw std::runtime_error("Not connected");
        
        std::string sql = "SELECT COUNT(*) FROM " + quote_identifier(table_name);
        PGresult* res = PQexec(conn, sql.c_str());
        
        if (PQresultStatus(res) != PGRES_TUPLES_OK) {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Failed to count rows: " + error);
        }
        
        size_t count = 0;
        if (PQntuples(res) > 0) {
            count = std::stoull(PQgetvalue(res, 0, 0));
        }
        PQclear(res);
        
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
        
        PGresult* res = PQexec(conn, sql.str().c_str());
        if (PQresultStatus(res) != PGRES_TUPLES_OK) {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Failed to read chunk: " + error);
        }
        
        int rows = PQntuples(res);
        int cols = PQnfields(res);
        
        std::vector<std::string> col_names;
        for (int i = 0; i < cols; ++i) {
            col_names.push_back(PQfname(res, i));
        }
        
        for (int r = 0; r < rows; ++r) {
            std::map<std::string, std::optional<std::string>> row;
            for (int c = 0; c < cols; ++c) {
                // Properly distinguish NULL from empty string
                if (PQgetisnull(res, r, c)) {
                    row[col_names[c]] = std::nullopt;  // NULL value
                } else {
                    row[col_names[c]] = std::string(PQgetvalue(res, r, c));  // Value (could be empty string)
                }
            }
            chunk.rows.push_back(row);
        }
        PQclear(res);
        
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
        sql << ") VALUES ";
        
        for (size_t row_idx = 0; row_idx < chunk.rows.size(); ++row_idx) {
            sql << "(";
            for (size_t col_idx = 0; col_idx < columns.size(); ++col_idx) {
                const auto& opt_value = chunk.rows[row_idx].at(columns[col_idx]);
                if (opt_value.has_value()) {
                    // Has value (could be empty string)
                    sql << "'" << escape_sql(opt_value.value()) << "'";
                } else {
                    // NULL value
                    sql << "NULL";
                }
                if (col_idx < columns.size() - 1) sql << ", ";
            }
            sql << ")";
            if (row_idx < chunk.rows.size() - 1) sql << ", ";
        }
        
        sql << " ON CONFLICT DO NOTHING";
        
        PGresult* res = PQexec(conn, sql.str().c_str());
        if (PQresultStatus(res) != PGRES_COMMAND_OK) {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Failed to insert rows: " + error);
        }
        PQclear(res);
    }
    
    void begin_transaction() override {
        if (!connected) throw std::runtime_error("Not connected");
        PGresult* res = PQexec(conn, "BEGIN");
        if (PQresultStatus(res) != PGRES_COMMAND_OK) {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Failed to begin transaction: " + error);
        }
        PQclear(res);
        in_transaction = true;
    }
    
    void commit() override {
        if (!connected) throw std::runtime_error("Not connected");
        PGresult* res = PQexec(conn, "COMMIT");
        if (PQresultStatus(res) != PGRES_COMMAND_OK) {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Failed to commit: " + error);
        }
        PQclear(res);
        in_transaction = false;
    }
    
    void rollback() override {
        if (!connected) throw std::runtime_error("Not connected");
        PGresult* res = PQexec(conn, "ROLLBACK");
        PQclear(res);
        in_transaction = false;
    }
    
    void create_savepoint(const std::string& name) override {
        if (!connected) throw std::runtime_error("Not connected");
        std::string sql = "SAVEPOINT " + name;
        PGresult* res = PQexec(conn, sql.c_str());
        if (PQresultStatus(res) != PGRES_COMMAND_OK) {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Failed to create savepoint: " + error);
        }
        PQclear(res);
    }
    
    void rollback_to_savepoint(const std::string& name) override {
        if (!connected) throw std::runtime_error("Not connected");
        std::string sql = "ROLLBACK TO SAVEPOINT " + name;
        PGresult* res = PQexec(conn, sql.c_str());
        PQclear(res);
    }
    
    void execute(const std::string& sql) override {
        if (!connected) throw std::runtime_error("Not connected");
        PGresult* res = PQexec(conn, sql.c_str());
        if (PQresultStatus(res) != PGRES_COMMAND_OK && PQresultStatus(res) != PGRES_TUPLES_OK) {
            std::string error = PQerrorMessage(conn);
            PQclear(res);
            throw std::runtime_error("Failed to execute SQL: " + error);
        }
        PQclear(res);
    }
    
    std::string compute_checksum(const std::string& table_name) override {
        if (!connected) throw std::runtime_error("Not connected");
        
        size_t hash = get_row_count(table_name);
        
        std::string sql = "SELECT * FROM " + quote_identifier(table_name);
        PGresult* res = PQexec(conn, sql.c_str());
        
        if (PQresultStatus(res) == PGRES_TUPLES_OK) {
            int rows = PQntuples(res);
            int cols = PQnfields(res);
            
            for (int r = 0; r < rows; ++r) {
                for (int c = 0; c < cols; ++c) {
                    if (!PQgetisnull(res, r, c)) {
                        const char* val = PQgetvalue(res, r, c);
                        for (const char* p = val; *p; ++p) {
                            hash = hash * 31 + *p;
                        }
                    }
                }
            }
        }
        PQclear(res);
        
        std::stringstream ss;
        ss << std::hex << hash;
        return ss.str();
    }
    
    Capabilities get_capabilities() override {
        Capabilities caps;
        caps.supports_transactions = true;
        caps.supports_savepoints = true;
        caps.supports_parallel_writes = true;
        caps.supports_bulk_insert = true;
        caps.max_batch_size = 1000;
        return caps;
    }
    
    std::string quote_identifier(const std::string& name) override {
        // PostgreSQL uses double quotes for identifiers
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
        
        if (upper_type == "INTEGER") return "BIGINT";
        if (upper_type == "TEXT") return "TEXT";
        if (upper_type == "REAL") return "DOUBLE PRECISION";
        if (upper_type == "BLOB") return "BYTEA";
        if (upper_type == "NUMERIC") return "NUMERIC";
        if (upper_type.find("VARCHAR") != std::string::npos) return upper_type;
        if (upper_type.find("CHAR") != std::string::npos) return "VARCHAR(255)";
        if (upper_type.find("INT") != std::string::npos) return "BIGINT";
        if (upper_type.find("FLOAT") != std::string::npos || 
            upper_type.find("DOUBLE") != std::string::npos) return "DOUBLE PRECISION";
        
        return "TEXT";
    }
    
private:
    std::string escape_sql(const std::string& str) {
        std::string result;
        for (char c : str) {
            if (c == '\'') result += "''";
            else if (c == '\\') result += "\\\\";
            else result += c;
        }
        return result;
    }
    
    std::string to_upper(const std::string& str) {
        std::string result = str;
        std::transform(result.begin(), result.end(), result.begin(), ::toupper);
        return result;
    }
};

struct PostgresAdapterRegistrar {
    PostgresAdapterRegistrar() {
        AdapterFactory::register_adapter("postgres", [](const std::string& conn) {
            return std::make_unique<PostgresAdapter>(conn);
        });
    }
};

static PostgresAdapterRegistrar postgres_registrar;

} // namespace stagi
