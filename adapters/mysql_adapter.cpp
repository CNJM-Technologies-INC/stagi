// MySQL adapter implementation
#include <mysql/mysql.h>

namespace stagi {

class MySQLAdapter : public DatabaseAdapter {
private:
    std::string connection_string;
    MYSQL* mysql;
    bool connected;
    bool in_transaction;
    
    struct ConnectionParams {
        std::string host = "localhost";
        std::string user;
        std::string password;
        std::string database;
        unsigned int port = 3306;
    };
    
    ConnectionParams parse_connection_string(const std::string& conn_str) {
        ConnectionParams params;
        
        // Format: user:password@host:port/database
        size_t at_pos = conn_str.find('@');
        if (at_pos != std::string::npos) {
            std::string user_pass = conn_str.substr(0, at_pos);
            size_t colon_pos = user_pass.find(':');
            if (colon_pos != std::string::npos) {
                params.user = user_pass.substr(0, colon_pos);
                params.password = user_pass.substr(colon_pos + 1);
            } else {
                params.user = user_pass;
            }
            
            std::string host_db = conn_str.substr(at_pos + 1);
            size_t slash_pos = host_db.find('/');
            if (slash_pos != std::string::npos) {
                std::string host_port = host_db.substr(0, slash_pos);
                params.database = host_db.substr(slash_pos + 1);
                
                size_t port_pos = host_port.find(':');
                if (port_pos != std::string::npos) {
                    params.host = host_port.substr(0, port_pos);
                    params.port = std::stoi(host_port.substr(port_pos + 1));
                } else {
                    params.host = host_port;
                }
            }
        }
        
        return params;
    }
    
public:
    MySQLAdapter(const std::string& conn_str) 
        : connection_string(conn_str), mysql(nullptr), connected(false), in_transaction(false) {}
    
    ~MySQLAdapter() {
        if (connected) disconnect();
    }
    
    void connect() override {
        if (connection_string.empty()) {
            throw std::runtime_error("MySQL: Empty connection string");
        }
        
        mysql = mysql_init(nullptr);
        if (!mysql) {
            throw std::runtime_error("MySQL: Failed to initialize");
        }
        
        auto params = parse_connection_string(connection_string);
        
        if (!mysql_real_connect(mysql, params.host.c_str(), params.user.c_str(),
                               params.password.c_str(), params.database.c_str(),
                               params.port, nullptr, 0)) {
            std::string error = mysql_error(mysql);
            mysql_close(mysql);
            mysql = nullptr;
            throw std::runtime_error("MySQL: Connection failed: " + error);
        }
        
        connected = true;
    }
    
    void disconnect() override {
        if (in_transaction) {
            rollback();
        }
        if (mysql) {
            mysql_close(mysql);
            mysql = nullptr;
        }
        connected = false;
    }
    
    bool is_connected() override {
        return connected && mysql != nullptr;
    }
    
    Schema introspect_schema() override {
        if (!connected) throw std::runtime_error("Not connected");
        
        Schema schema;
        
        // Get all tables
        if (mysql_query(mysql, "SHOW TABLES") != 0) {
            throw std::runtime_error("Failed to query tables: " + std::string(mysql_error(mysql)));
        }
        
        MYSQL_RES* res = mysql_store_result(mysql);
        if (!res) {
            throw std::runtime_error("Failed to get result: " + std::string(mysql_error(mysql)));
        }
        
        std::vector<std::string> table_names;
        MYSQL_ROW row;
        while ((row = mysql_fetch_row(res))) {
            if (row[0]) table_names.push_back(row[0]);
        }
        mysql_free_result(res);
        
        // Get columns for each table
        for (const auto& table_name : table_names) {
            Table table;
            table.name = table_name;
            
            std::string desc_sql = "DESCRIBE " + quote_identifier(table_name);
            if (mysql_query(mysql, desc_sql.c_str()) != 0) {
                continue;
            }
            
            res = mysql_store_result(mysql);
            if (res) {
                while ((row = mysql_fetch_row(res))) {
                    Column col;
                    col.name = row[0] ? row[0] : "";
                    col.type = row[1] ? row[1] : "";
                    col.nullable = row[2] && std::string(row[2]) == "YES";
                    col.default_value = row[4] ? row[4] : "";
                    col.primary_key = row[3] && std::string(row[3]) == "PRI";
                    table.columns.push_back(col);
                }
                mysql_free_result(res);
            }
            
            // Get foreign keys
            std::string fk_sql = 
                "SELECT "
                "    CONSTRAINT_NAME, "
                "    COLUMN_NAME, "
                "    REFERENCED_TABLE_NAME, "
                "    REFERENCED_COLUMN_NAME "
                "FROM INFORMATION_SCHEMA.KEY_COLUMN_USAGE "
                "WHERE TABLE_SCHEMA = DATABASE() "
                "    AND TABLE_NAME = '" + escape_sql(table_name) + "' "
                "    AND REFERENCED_TABLE_NAME IS NOT NULL";
            
            if (mysql_query(mysql, fk_sql.c_str()) == 0) {
                res = mysql_store_result(mysql);
                if (res) {
                    while ((row = mysql_fetch_row(res))) {
                        ForeignKey fk;
                        fk.name = row[0] ? row[0] : "";
                        fk.column = row[1] ? row[1] : "";
                        fk.referenced_table = row[2] ? row[2] : "";
                        fk.referenced_column = row[3] ? row[3] : "";
                        table.foreign_keys.push_back(fk);
                    }
                    mysql_free_result(res);
                }
            }
            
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
        
        sql << ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4";
        
        if (mysql_query(mysql, sql.str().c_str()) != 0) {
            throw std::runtime_error("Failed to create table: " + std::string(mysql_error(mysql)));
        }
    }
    
    void create_index(const std::string& table_name, const Index& index) override {
        if (!connected) throw std::runtime_error("Not connected");
        
        std::stringstream sql;
        sql << "CREATE ";
        if (index.unique) sql << "UNIQUE ";
        sql << "INDEX " << quote_identifier(index.name) 
            << " ON " << quote_identifier(table_name) << " (";
        for (size_t i = 0; i < index.columns.size(); ++i) {
            sql << quote_identifier(index.columns[i]);
            if (i < index.columns.size() - 1) sql << ", ";
        }
        sql << ")";
        
        if (mysql_query(mysql, sql.str().c_str()) != 0) {
            throw std::runtime_error("Failed to create index: " + std::string(mysql_error(mysql)));
        }
    }
    
    size_t get_row_count(const std::string& table_name) override {
        if (!connected) throw std::runtime_error("Not connected");
        
        std::string sql = "SELECT COUNT(*) FROM " + quote_identifier(table_name);
        if (mysql_query(mysql, sql.c_str()) != 0) {
            throw std::runtime_error("Failed to count rows: " + std::string(mysql_error(mysql)));
        }
        
        MYSQL_RES* res = mysql_store_result(mysql);
        if (!res) {
            throw std::runtime_error("Failed to get result: " + std::string(mysql_error(mysql)));
        }
        
        size_t count = 0;
        MYSQL_ROW row = mysql_fetch_row(res);
        if (row && row[0]) {
            count = std::stoull(row[0]);
        }
        mysql_free_result(res);
        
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
        
        if (mysql_query(mysql, sql.str().c_str()) != 0) {
            throw std::runtime_error("Failed to read chunk: " + std::string(mysql_error(mysql)));
        }
        
        MYSQL_RES* res = mysql_store_result(mysql);
        if (!res) {
            throw std::runtime_error("Failed to get result: " + std::string(mysql_error(mysql)));
        }
        
        unsigned int num_fields = mysql_num_fields(res);
        MYSQL_FIELD* fields = mysql_fetch_fields(res);
        
        std::vector<std::string> col_names;
        for (unsigned int i = 0; i < num_fields; ++i) {
            col_names.push_back(fields[i].name);
        }
        
        MYSQL_ROW row;
        while ((row = mysql_fetch_row(res))) {
            std::map<std::string, std::optional<std::string>> data_row;
            for (unsigned int i = 0; i < num_fields; ++i) {
                if (row[i]) {
                    data_row[col_names[i]] = std::string(row[i]);
                } else {
                    data_row[col_names[i]] = std::nullopt;
                }
            }
            chunk.rows.push_back(data_row);
        }
        mysql_free_result(res);
        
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
                    sql << "'" << escape_sql(opt_value.value()) << "'";
                } else {
                    sql << "NULL";
                }
                if (col_idx < columns.size() - 1) sql << ", ";
            }
            sql << ")";
            if (row_idx < chunk.rows.size() - 1) sql << ", ";
        }
        
        sql << " ON DUPLICATE KEY UPDATE " << quote_identifier(columns[0]) 
            << "=" << quote_identifier(columns[0]);
        
        if (mysql_query(mysql, sql.str().c_str()) != 0) {
            throw std::runtime_error("Failed to insert rows: " + std::string(mysql_error(mysql)));
        }
    }
    
    void begin_transaction() override {
        if (!connected) throw std::runtime_error("Not connected");
        if (mysql_query(mysql, "START TRANSACTION") != 0) {
            throw std::runtime_error("Failed to begin transaction: " + std::string(mysql_error(mysql)));
        }
        in_transaction = true;
    }
    
    void commit() override {
        if (!connected) throw std::runtime_error("Not connected");
        if (mysql_query(mysql, "COMMIT") != 0) {
            throw std::runtime_error("Failed to commit: " + std::string(mysql_error(mysql)));
        }
        in_transaction = false;
    }
    
    void rollback() override {
        if (!connected) throw std::runtime_error("Not connected");
        mysql_query(mysql, "ROLLBACK");
        in_transaction = false;
    }
    
    void create_savepoint(const std::string& name) override {
        if (!connected) throw std::runtime_error("Not connected");
        std::string sql = "SAVEPOINT " + name;
        if (mysql_query(mysql, sql.c_str()) != 0) {
            throw std::runtime_error("Failed to create savepoint: " + std::string(mysql_error(mysql)));
        }
    }
    
    void rollback_to_savepoint(const std::string& name) override {
        if (!connected) throw std::runtime_error("Not connected");
        std::string sql = "ROLLBACK TO SAVEPOINT " + name;
        mysql_query(mysql, sql.c_str());
    }
    
    void execute(const std::string& sql) override {
        if (!connected) throw std::runtime_error("Not connected");
        if (mysql_query(mysql, sql.c_str()) != 0) {
            throw std::runtime_error("Failed to execute SQL: " + std::string(mysql_error(mysql)));
        }
    }
    
    std::string compute_checksum(const std::string& table_name) override {
        if (!connected) throw std::runtime_error("Not connected");
        
        size_t hash = get_row_count(table_name);
        
        std::string sql = "SELECT * FROM " + quote_identifier(table_name);
        if (mysql_query(mysql, sql.c_str()) == 0) {
            MYSQL_RES* res = mysql_store_result(mysql);
            if (res) {
                unsigned int num_fields = mysql_num_fields(res);
                MYSQL_ROW row;
                
                while ((row = mysql_fetch_row(res))) {
                    for (unsigned int i = 0; i < num_fields; ++i) {
                        if (row[i]) {
                            for (const char* p = row[i]; *p; ++p) {
                                hash = hash * 31 + *p;
                            }
                        }
                    }
                }
                mysql_free_result(res);
            }
        }
        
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
        // MySQL uses backticks for identifiers
        std::string result = "`";
        for (char c : name) {
            if (c == '`') result += "``";  // Escape backticks by doubling
            else result += c;
        }
        result += "`";
        return result;
    }
    
    std::string map_type(const std::string& source_type) override {
        std::string upper_type = to_upper(source_type);
        
        if (upper_type == "INTEGER") return "BIGINT";
        if (upper_type == "TEXT") return "TEXT";
        if (upper_type == "REAL") return "DOUBLE";
        if (upper_type == "BLOB") return "BLOB";
        if (upper_type == "NUMERIC") return "DECIMAL(10,2)";
        if (upper_type.find("VARCHAR") != std::string::npos) return upper_type;
        if (upper_type.find("CHAR") != std::string::npos) return "VARCHAR(255)";
        if (upper_type.find("INT") != std::string::npos) return "BIGINT";
        if (upper_type.find("FLOAT") != std::string::npos || 
            upper_type.find("DOUBLE") != std::string::npos) return "DOUBLE";
        
        return "TEXT";
    }
    
private:
    std::string escape_sql(const std::string& str) {
        std::string result;
        result.reserve(str.size() * 2);
        
        for (char c : str) {
            if (c == '\'' || c == '\\' || c == '"') {
                result += '\\';
            }
            result += c;
        }
        return result;
    }
    
    std::string to_upper(const std::string& str) {
        std::string result = str;
        std::transform(result.begin(), result.end(), result.begin(), ::toupper);
        return result;
    }
};

struct MySQLAdapterRegistrar {
    MySQLAdapterRegistrar() {
        AdapterFactory::register_adapter("mysql", [](const std::string& conn) {
            return std::make_unique<MySQLAdapter>(conn);
        });
        AdapterFactory::register_adapter("mariadb", [](const std::string& conn) {
            return std::make_unique<MySQLAdapter>(conn);
        });
    }
};

static MySQLAdapterRegistrar mysql_registrar;

} // namespace stagi
