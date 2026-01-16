// Utility commands for Stagi CLI
// These are helper commands for testing, data generation, etc.

namespace stagi {

// Progress bar component - reusable across CLI commands
class ProgressBar {
private:
    size_t total;
    size_t current;
    int bar_width;
    std::chrono::steady_clock::time_point start_time;
    std::string prefix;
    
public:
    ProgressBar(size_t total_items, int width = 50, const std::string& prefix_text = "Progress")
        : total(total_items), current(0), bar_width(width), prefix(prefix_text) {
        start_time = std::chrono::steady_clock::now();
    }
    
    void update(size_t new_current) {
        current = new_current;
        display();
    }
    
    void increment(size_t amount = 1) {
        current += amount;
        display();
    }
    
    void complete() {
        current = total;
        display();
        std::cout << std::endl;
        
        // Show final statistics
        auto end_time = std::chrono::steady_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time).count();
        double seconds = duration / 1000.0;
        double rate = (seconds > 0) ? (total / seconds) : 0;
        
        std::cout << "[COMPLETE] " << total << " items in " << std::fixed << std::setprecision(2) 
                  << seconds << "s (" << std::setprecision(0) << rate << " items/sec)" << std::endl;
    }
    
private:
    void display() {
        int percent = (total > 0) ? (current * 100 / total) : 0;
        int filled = (total > 0) ? (current * bar_width / total) : 0;
        
        // Calculate elapsed time and rate
        auto now = std::chrono::steady_clock::now();
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - start_time).count();
        double seconds = elapsed / 1000.0;
        double rate = (seconds > 0) ? (current / seconds) : 0;
        
        // Calculate ETA
        double eta_seconds = (rate > 0 && current < total) ? ((total - current) / rate) : 0;
        
        std::cout << "\r" << prefix << ": [";
        for (int i = 0; i < bar_width; ++i) {
            if (i < filled) std::cout << "=";
            else if (i == filled) std::cout << ">";
            else std::cout << " ";
        }
        std::cout << "] " << percent << "% (" << current << "/" << total << ") ";
        std::cout << std::fixed << std::setprecision(0) << rate << " items/s";
        
        if (eta_seconds > 0 && current < total) {
            std::cout << " ETA: " << std::setprecision(0) << eta_seconds << "s";
        }
        
        std::cout << std::flush;
    }
};

// Column definition for test data generation
struct TestColumn {
    std::string name;
    std::string type;
    std::string generator;  // int, string, email, text, timestamp, uuid, random
    std::string pattern;    // Pattern for generation (e.g., "User{i}", "user{i}@test.com")
    bool nullable = false;
    
    TestColumn(const std::string& n, const std::string& t, const std::string& g, const std::string& p = "")
        : name(n), type(t), generator(g), pattern(p) {}
};

// Schema parser for test data generation
class TestSchemaParser {
public:
    static std::vector<TestColumn> parse_schema_string(const std::string& schema_str) {
        std::vector<TestColumn> columns;
        
        // Format: "id:int:auto,name:string:User{i},email:string:user{i}@test.com,data:text:Data {i}"
        std::stringstream ss(schema_str);
        std::string col_def;
        
        while (std::getline(ss, col_def, ',')) {
            auto parts = split(col_def, ':');
            if (parts.size() >= 3) {
                std::string name = parts[0];
                std::string type = parts[1];
                std::string generator = parts[2];
                std::string pattern = (parts.size() > 3) ? parts[3] : "";
                
                columns.push_back(TestColumn(name, type, generator, pattern));
            }
        }
        
        return columns;
    }
    
    static std::vector<TestColumn> get_default_schema() {
        return {
            TestColumn("id", "int", "auto", ""),
            TestColumn("name", "string", "pattern", "User{i}"),
            TestColumn("email", "string", "pattern", "user{i}@test.com"),
            TestColumn("data", "text", "pattern", "Data for user {i} with additional content"),
            TestColumn("created_at", "timestamp", "now", "")
        };
    }
    
private:
    static std::vector<std::string> split(const std::string& s, char delimiter) {
        std::vector<std::string> tokens;
        std::string token;
        std::istringstream tokenStream(s);
        while (std::getline(tokenStream, token, delimiter)) {
            tokens.push_back(token);
        }
        return tokens;
    }
};

// Data generator for test columns
class TestDataGenerator {
public:
    static std::string generate_value(const TestColumn& col, size_t row_num) {
        if (col.generator == "auto" || col.generator == "int") {
            return std::to_string(row_num);
        }
        else if (col.generator == "pattern") {
            return replace_pattern(col.pattern, row_num);
        }
        else if (col.generator == "uuid") {
            return generate_uuid();
        }
        else if (col.generator == "random") {
            return generate_random_string(20);
        }
        else if (col.generator == "now" || col.generator == "timestamp") {
            return "CURRENT_TIMESTAMP";
        }
        else if (col.generator == "text") {
            return "Lorem ipsum dolor sit amet, consectetur adipiscing elit. Row " + std::to_string(row_num);
        }
        
        return "";
    }
    
private:
    static std::string replace_pattern(const std::string& pattern, size_t row_num) {
        std::string result = pattern;
        std::string placeholder = "{i}";
        size_t pos = result.find(placeholder);
        while (pos != std::string::npos) {
            result.replace(pos, placeholder.length(), std::to_string(row_num));
            pos = result.find(placeholder, pos + std::to_string(row_num).length());
        }
        return result;
    }
    
    static std::string generate_uuid() {
        static std::random_device rd;
        static std::mt19937 gen(rd());
        static std::uniform_int_distribution<> dis(0, 15);
        
        const char* hex = "0123456789abcdef";
        std::string uuid = "xxxxxxxx-xxxx-4xxx-yxxx-xxxxxxxxxxxx";
        
        for (size_t i = 0; i < uuid.length(); ++i) {
            if (uuid[i] == 'x') {
                uuid[i] = hex[dis(gen)];
            } else if (uuid[i] == 'y') {
                uuid[i] = hex[(dis(gen) & 0x3) | 0x8];
            }
        }
        
        return uuid;
    }
    
    static std::string generate_random_string(size_t length) {
        static std::random_device rd;
        static std::mt19937 gen(rd());
        static std::uniform_int_distribution<> dis(0, 61);
        
        const char* chars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
        std::string result;
        result.reserve(length);
        
        for (size_t i = 0; i < length; ++i) {
            result += chars[dis(gen)];
        }
        
        return result;
    }
};

// Generate test data command
class GenerateTestDataCommand {
public:
    static int execute(int argc, char* argv[]) {
        std::string db_uri;
        std::string table_name = "test_table";
        std::string schema_str;
        size_t num_rows = 1000;
        size_t batch_size = 1000;
        
        // Parse arguments
        for (int i = 2; i < argc; i++) {
            std::string arg = argv[i];
            if (arg == "--target" && i + 1 < argc) {
                db_uri = argv[++i];
            }
            else if (arg == "--table" && i + 1 < argc) {
                table_name = argv[++i];
            }
            else if (arg == "--schema" && i + 1 < argc) {
                schema_str = argv[++i];
            }
            else if (arg == "--rows" && i + 1 < argc) {
                num_rows = std::stoul(argv[++i]);
            }
            else if (arg == "--batch-size" && i + 1 < argc) {
                batch_size = std::stoul(argv[++i]);
            }
        }
        
        if (db_uri.empty()) {
            print_usage();
            return 1;
        }
        
        try {
            std::string db_type, db_connection;
            parse_connection_string(db_uri, db_type, db_connection);
            
            // Parse schema
            std::vector<TestColumn> columns;
            if (!schema_str.empty()) {
                columns = TestSchemaParser::parse_schema_string(schema_str);
            } else {
                columns = TestSchemaParser::get_default_schema();
            }
            
            std::cout << "\n=== Generate Test Data ===" << std::endl;
            std::cout << "Target: " << db_type << "://" << db_connection << std::endl;
            std::cout << "Table: " << table_name << std::endl;
            std::cout << "Rows: " << num_rows << std::endl;
            std::cout << "Batch size: " << batch_size << std::endl;
            std::cout << "Columns: " << columns.size() << std::endl;
            std::cout << "=========================\n" << std::endl;
            
            std::cout << "Connecting to database..." << std::endl;
            auto adapter = AdapterFactory::create(db_type, db_connection);
            adapter->connect();
            
            // Create table
            std::cout << "Creating table '" << table_name << "'..." << std::endl;
            std::string create_sql = build_create_table_sql(db_type, table_name, columns, adapter.get());
            adapter->execute(create_sql);
            
            // Generate and insert data in batches
            std::cout << "Generating data..." << std::endl;
            adapter->begin_transaction();
            
            size_t inserted = 0;
            auto start_time = std::chrono::steady_clock::now();
            
            for (size_t batch_start = 0; batch_start < num_rows; batch_start += batch_size) {
                size_t batch_end = std::min(batch_start + batch_size, num_rows);
                size_t current_batch_size = batch_end - batch_start;
                
                // Build batch insert
                std::stringstream insert_sql;
                insert_sql << "INSERT INTO " << adapter->quote_identifier(table_name) << " (";
                
                // Column names (skip auto-increment columns)
                std::vector<TestColumn> insert_columns;
                for (const auto& col : columns) {
                    if (col.generator != "auto") {
                        insert_columns.push_back(col);
                    }
                }
                
                for (size_t c = 0; c < insert_columns.size(); ++c) {
                    if (c > 0) insert_sql << ", ";
                    insert_sql << adapter->quote_identifier(insert_columns[c].name);
                }
                insert_sql << ") VALUES ";
                
                // Generate rows
                for (size_t i = 0; i < current_batch_size; ++i) {
                    size_t row_num = batch_start + i + 1;
                    if (i > 0) insert_sql << ", ";
                    insert_sql << "(";
                    
                    for (size_t c = 0; c < insert_columns.size(); ++c) {
                        if (c > 0) insert_sql << ", ";
                        
                        std::string value = TestDataGenerator::generate_value(insert_columns[c], row_num);
                        
                        // Handle special values
                        if (value == "CURRENT_TIMESTAMP" || value == "NULL") {
                            insert_sql << value;
                        } else {
                            insert_sql << "'" << escape_sql(value) << "'";
                        }
                    }
                    
                    insert_sql << ")";
                }
                
                adapter->execute(insert_sql.str());
                inserted += current_batch_size;
                
                // Progress update
                int percent = (inserted * 100) / num_rows;
                auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start_time).count();
                double rows_per_sec = (elapsed > 0) ? (inserted * 1000.0 / elapsed) : 0;
                
                std::cout << "  Inserted " << inserted << "/" << num_rows 
                         << " rows (" << percent << "%) - " 
                         << std::fixed << std::setprecision(0) << rows_per_sec << " rows/sec" 
                         << std::endl;
            }
            
            adapter->commit();
            
            auto total_time = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start_time).count();
            double total_rows_per_sec = (total_time > 0) ? (num_rows * 1000.0 / total_time) : 0;
            
            std::cout << "\n[OK] Generated " << num_rows << " rows in " 
                     << (total_time / 1000.0) << " seconds" << std::endl;
            std::cout << "Average: " << std::fixed << std::setprecision(0) 
                     << total_rows_per_sec << " rows/sec" << std::endl;
            
            adapter->disconnect();
            return 0;
            
        } catch (const std::exception& e) {
            std::cerr << "[FAILED] " << e.what() << std::endl;
            return 1;
        }
    }
    
private:
    static std::string build_create_table_sql(const std::string& db_type, 
                                              const std::string& table_name,
                                              const std::vector<TestColumn>& columns,
                                              DatabaseAdapter* adapter) {
        std::stringstream create_sql;
        create_sql << "CREATE TABLE IF NOT EXISTS " << adapter->quote_identifier(table_name) << " (";
        
        for (size_t i = 0; i < columns.size(); ++i) {
            if (i > 0) create_sql << ", ";
            
            const auto& col = columns[i];
            create_sql << adapter->quote_identifier(col.name) << " ";
            
            // Map type to database-specific type
            std::string db_col_type = map_column_type(db_type, col);
            create_sql << db_col_type;
            
            // Add constraints
            if (col.generator == "auto") {
                if (db_type == "postgres") {
                    // SERIAL already includes auto-increment behavior
                    create_sql << " PRIMARY KEY";
                } else if (db_type == "mysql") {
                    create_sql << " AUTO_INCREMENT PRIMARY KEY";
                } else {
                    // SQLite
                    create_sql << " PRIMARY KEY AUTOINCREMENT";
                }
            }
            
            if (!col.nullable && col.generator != "auto") {
                // Don't add NOT NULL for auto columns (already implied by PRIMARY KEY)
            }
        }
        
        create_sql << ")";
        return create_sql.str();
    }
    
    static std::string map_column_type(const std::string& db_type, const TestColumn& col) {
        if (col.generator == "auto") {
            if (db_type == "postgres") return "SERIAL";
            if (db_type == "mysql") return "INT";
            return "INTEGER";  // For SQLite - PRIMARY KEY and AUTOINCREMENT added separately
        }
        
        if (col.type == "int" || col.type == "integer") {
            if (db_type == "postgres") return "INTEGER";
            if (db_type == "mysql") return "INT";
            return "INTEGER";
        }
        
        if (col.type == "string") {
            if (db_type == "postgres") return "VARCHAR(255)";
            if (db_type == "mysql") return "VARCHAR(255)";
            return "TEXT";
        }
        
        if (col.type == "text") {
            return "TEXT";
        }
        
        if (col.type == "timestamp") {
            if (db_type == "postgres") return "TIMESTAMP DEFAULT CURRENT_TIMESTAMP";
            if (db_type == "mysql") return "TIMESTAMP DEFAULT CURRENT_TIMESTAMP";
            return "TEXT DEFAULT CURRENT_TIMESTAMP";
        }
        
        if (col.type == "uuid") {
            if (db_type == "postgres") return "UUID";
            return "VARCHAR(36)";
        }
        
        return "TEXT";
    }
    
    static std::string escape_sql(const std::string& value) {
        std::string result;
        result.reserve(value.length());
        
        for (char c : value) {
            if (c == '\'') {
                result += "''";
            } else {
                result += c;
            }
        }
        
        return result;
    }
    
    static void parse_connection_string(const std::string& conn_str, 
                                       std::string& type, std::string& connection) {
        size_t pos = conn_str.find("://");
        if (pos != std::string::npos) {
            type = conn_str.substr(0, pos);
            connection = conn_str.substr(pos + 3);
        } else {
            type = "sqlite";
            connection = conn_str;
        }
    }
    
    static void print_usage() {
        std::cout << "\nGenerate Test Data (--gtd)\n";
        std::cout << "==========================\n\n";
        std::cout << "Creates a test database with synthetic data for testing migrations.\n\n";
        std::cout << "Usage:\n";
        std::cout << "  stagi --gtd --target <uri> [options]\n\n";
        std::cout << "Required:\n";
        std::cout << "  --target <uri>       Target database URI\n\n";
        std::cout << "Options:\n";
        std::cout << "  --table <name>       Table name (default: test_table)\n";
        std::cout << "  --rows <n>           Number of rows to generate (default: 1000)\n";
        std::cout << "  --batch-size <n>     Insert batch size (default: 1000)\n";
        std::cout << "  --schema <def>       Custom schema definition (see below)\n\n";
        std::cout << "Database URI Formats:\n";
        std::cout << "  SQLite:     sqlite://path/to/database.db\n";
        std::cout << "  PostgreSQL: postgres://user:password@host:port/database\n";
        std::cout << "  MySQL:      mysql://user:password@host:port/database\n\n";
        std::cout << "Schema Definition Format:\n";
        std::cout << "  --schema \"col1:type:generator:pattern,col2:type:generator:pattern,...\"\n\n";
        std::cout << "  Types: int, string, text, timestamp, uuid\n";
        std::cout << "  Generators:\n";
        std::cout << "    auto     - Auto-increment integer (PRIMARY KEY)\n";
        std::cout << "    pattern  - Use pattern with {i} placeholder for row number\n";
        std::cout << "    uuid     - Generate random UUID\n";
        std::cout << "    random   - Random alphanumeric string\n";
        std::cout << "    now      - Current timestamp\n";
        std::cout << "    text     - Lorem ipsum text\n\n";
        std::cout << "Default Schema:\n";
        std::cout << "  id:int:auto,name:string:pattern:User{i},email:string:pattern:user{i}@test.com,\n";
        std::cout << "  data:text:pattern:Data for user {i},created_at:timestamp:now\n\n";
        std::cout << "Examples:\n";
        std::cout << "  # Generate 1000 rows with default schema\n";
        std::cout << "  stagi --gtd --target sqlite://test.db\n\n";
        std::cout << "  # Generate 50000 rows in custom table\n";
        std::cout << "  stagi --gtd --target sqlite://large.db --table users --rows 50000\n\n";
        std::cout << "  # Custom schema with product data\n";
        std::cout << "  stagi --gtd --target sqlite://products.db --table products --rows 1000 \\\n";
        std::cout << "    --schema \"id:int:auto,sku:string:pattern:SKU-{i},name:string:pattern:Product {i},price:int:pattern:{i}\"\n\n";
        std::cout << "  # Generate orders with UUIDs\n";
        std::cout << "  stagi --gtd --target postgres://user:pass@localhost/shop --table orders --rows 5000 \\\n";
        std::cout << "    --schema \"id:int:auto,order_id:uuid:uuid,customer:string:pattern:Customer{i},total:int:pattern:{i}\"\n\n";
        std::cout << "  # Large dataset for performance testing\n";
        std::cout << "  stagi --gtd --target mysql://root:pass@localhost/testdb --rows 1000000 --batch-size 10000\n\n";
        std::cout << "Notes:\n";
        std::cout << "  - The table will be created if it doesn't exist\n";
        std::cout << "  - Use {i} in patterns to insert the row number\n";
        std::cout << "  - Larger batch sizes are faster but use more memory\n";
        std::cout << "  - Progress and performance metrics are shown during generation\n";
    }
};

} // namespace stagi
