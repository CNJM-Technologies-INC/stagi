// Interactive Generate Test Data - User-friendly wizard
// Makes test data generation accessible to everyone

namespace stagi {

class InteractiveGTD {
public:
    static int run() {
        std::cout << "\n";
        std::cout << "============================================================\n";
        std::cout << "         STAGI - Generate Test Data Wizard                 \n";
        std::cout << "  Create synthetic test data for database migration testing \n";
        std::cout << "============================================================\n\n";
        
        // Step 1: Choose database type
        std::string db_type = prompt_database_type();
        if (db_type.empty()) return 1;
        
        // Step 2: Get connection details
        std::string connection_uri = prompt_connection_details(db_type);
        if (connection_uri.empty()) return 1;
        
        // Step 3: Test connection
        if (!test_connection(db_type, connection_uri)) {
            std::cout << "\n[ERROR] Connection failed. Would you like to try again? (y/n): ";
            std::string retry;
            std::getline(std::cin, retry);
            if (retry == "y" || retry == "Y" || retry == "yes") {
                return run();  // Restart
            }
            return 1;
        }
        
        // Step 4: Table configuration
        std::string table_name = prompt_table_name();
        if (table_name.empty()) return 1;
        
        // Step 5: Schema configuration
        std::vector<TestColumn> columns = prompt_schema();
        if (columns.empty()) return 1;
        
        // Step 6: Data generation settings
        size_t num_rows = prompt_row_count();
        size_t batch_size = prompt_batch_size(num_rows);
        
        // Step 7: Summary and confirmation
        if (!show_summary_and_confirm(db_type, connection_uri, table_name, columns, num_rows, batch_size)) {
            std::cout << "\n[CANCELLED] Operation cancelled by user.\n";
            return 1;
        }
        
        // Step 8: Execute
        return execute_generation(db_type, connection_uri, table_name, columns, num_rows, batch_size);
    }
    
private:
    static std::string prompt_database_type() {
        std::cout << "Step 1: Choose Database Type\n";
        std::cout << "----------------------------\n";
        std::cout << "  1) SQLite    - Local file database (easiest)\n";
        std::cout << "  2) PostgreSQL - Enterprise database\n";
        std::cout << "  3) MySQL     - Popular open-source database\n";
        std::cout << "\nEnter your choice (1-3): ";
        
        std::string choice;
        std::getline(std::cin, choice);
        
        if (choice == "1") return "sqlite";
        if (choice == "2") return "postgres";
        if (choice == "3") return "mysql";
        
        std::cout << "[ERROR] Invalid choice. Please enter 1, 2, or 3.\n";
        return prompt_database_type();
    }
    
    static std::string prompt_connection_details(const std::string& db_type) {
        std::cout << "\nStep 2: Connection Details\n";
        std::cout << "---------------------------\n";
        
        if (db_type == "sqlite") {
            return prompt_sqlite_connection();
        } else if (db_type == "postgres") {
            return prompt_postgres_connection();
        } else if (db_type == "mysql") {
            return prompt_mysql_connection();
        }
        
        return "";
    }
    
    static std::string prompt_sqlite_connection() {
        std::cout << "Enter database file path (e.g., test.db or ./data/test.db): ";
        std::string path;
        std::getline(std::cin, path);
        
        if (path.empty()) {
            std::cout << "[ERROR] Path cannot be empty.\n";
            return prompt_sqlite_connection();
        }
        
        return path;
    }
    
    static std::string prompt_postgres_connection() {
        std::string host, port, database, user, password;
        
        std::cout << "Host (default: localhost): ";
        std::getline(std::cin, host);
        if (host.empty()) host = "localhost";
        
        std::cout << "Port (default: 5432): ";
        std::getline(std::cin, port);
        if (port.empty()) port = "5432";
        
        std::cout << "Database name: ";
        std::getline(std::cin, database);
        if (database.empty()) {
            std::cout << "[ERROR] Database name is required.\n";
            return prompt_postgres_connection();
        }
        
        std::cout << "Username (default: postgres): ";
        std::getline(std::cin, user);
        if (user.empty()) user = "postgres";
        
        std::cout << "Password: ";
        std::getline(std::cin, password);
        
        // Build connection string
        std::stringstream uri;
        uri << user;
        if (!password.empty()) {
            uri << ":" << password;
        }
        uri << "@" << host << ":" << port << "/" << database;
        
        return uri.str();
    }
    
    static std::string prompt_mysql_connection() {
        std::string host, port, database, user, password;
        
        std::cout << "Host (default: localhost): ";
        std::getline(std::cin, host);
        if (host.empty()) host = "localhost";
        
        std::cout << "Port (default: 3306): ";
        std::getline(std::cin, port);
        if (port.empty()) port = "3306";
        
        std::cout << "Database name: ";
        std::getline(std::cin, database);
        if (database.empty()) {
            std::cout << "[ERROR] Database name is required.\n";
            return prompt_mysql_connection();
        }
        
        std::cout << "Username (default: root): ";
        std::getline(std::cin, user);
        if (user.empty()) user = "root";
        
        std::cout << "Password: ";
        std::getline(std::cin, password);
        
        // Build connection string
        std::stringstream uri;
        uri << user;
        if (!password.empty()) {
            uri << ":" << password;
        }
        uri << "@" << host << ":" << port << "/" << database;
        
        return uri.str();
    }
    
    static bool test_connection(const std::string& db_type, const std::string& connection) {
        std::cout << "\n[TESTING] Testing connection to " << db_type << "...\n";
        
        try {
            auto adapter = AdapterFactory::create(db_type, connection);
            adapter->connect();
            adapter->disconnect();
            std::cout << "[OK] Connection successful!\n";
            return true;
        } catch (const std::exception& e) {
            std::cout << "[ERROR] Connection failed: " << e.what() << "\n";
            std::cout << "\n[TIP] Tips:\n";
            if (db_type == "sqlite") {
                std::cout << "  - Make sure the directory exists\n";
                std::cout << "  - Check file permissions\n";
            } else {
                std::cout << "  - Verify the database server is running\n";
                std::cout << "  - Check username and password\n";
                std::cout << "  - Ensure the database exists\n";
                std::cout << "  - Check firewall settings\n";
            }
            return false;
        }
    }
    
    static std::string prompt_table_name() {
        std::cout << "\nStep 3: Table Configuration\n";
        std::cout << "----------------------------\n";
        std::cout << "Enter table name (default: test_table): ";
        
        std::string name;
        std::getline(std::cin, name);
        
        if (name.empty()) {
            name = "test_table";
        }
        
        // Validate table name
        if (!is_valid_identifier(name)) {
            std::cout << "[ERROR] Invalid table name. Use only letters, numbers, and underscores.\n";
            return prompt_table_name();
        }
        
        return name;
    }
    
    static std::vector<TestColumn> prompt_schema() {
        std::cout << "\nStep 4: Table Schema\n";
        std::cout << "--------------------\n";
        std::cout << "Choose schema option:\n";
        std::cout << "  1) Use default schema (id, name, email, data, created_at)\n";
        std::cout << "  2) Create custom schema\n";
        std::cout << "\nEnter your choice (1-2): ";
        
        std::string choice;
        std::getline(std::cin, choice);
        
        if (choice == "1") {
            std::cout << "\n[OK] Using default schema:\n";
            std::cout << "       (id, name, email, data, created_at)\n\n";
            auto cols = TestSchemaParser::get_default_schema();
            display_schema(cols);
            return cols;
        } else if (choice == "2") {
            return prompt_custom_schema();
        } else {
            std::cout << "[ERROR] Invalid choice. Please enter 1 or 2.\n";
            return prompt_schema();
        }
    }
    
    static std::vector<TestColumn> prompt_custom_schema() {
        std::vector<TestColumn> columns;
        
        std::cout << "\n[DEFINE] Define your columns\n";
        std::cout << "[NOTE] An auto-increment 'id' column will be added automatically.\n";
        std::cout << "       Press Enter with empty name when finished.\n\n";
        
        int col_num = 1;
        while (true) {
            std::cout << "Column " << col_num << ":\n";
            
            std::cout << "  Name (or press Enter to finish): ";
            std::string name;
            std::getline(std::cin, name);
            
            if (name.empty()) {
                break;  // Allow finishing with no custom columns
            }
            
            if (!is_valid_identifier(name)) {
                std::cout << "[ERROR] Invalid column name. Use only letters, numbers, and underscores.\n";
                continue;
            }
            
            // Prevent reserved column name
            if (name == "id") {
                std::cout << "[ERROR] Column name 'id' is reserved for the auto-increment primary key.\n";
                std::cout << "        Please choose a different name.\n";
                continue;
            }
            
            std::cout << "  Type (int/string/text/timestamp/uuid): ";
            std::string type;
            std::getline(std::cin, type);
            
            if (type != "int" && type != "string" && type != "text" && type != "timestamp" && type != "uuid") {
                std::cout << "[ERROR] Invalid type. Choose: int, string, text, timestamp, or uuid\n";
                continue;
            }
            
            std::cout << "  Generator (pattern/uuid/random/now): ";
            std::string generator;
            std::getline(std::cin, generator);
            
            // Validate generator (no 'auto' for custom columns)
            if (generator == "auto") {
                std::cout << "[ERROR] 'auto' generator is only for the 'id' column (added automatically).\n";
                std::cout << "        Choose: pattern, uuid, random, or now\n";
                continue;
            }
            
            if (generator != "pattern" && generator != "uuid" && generator != "random" && generator != "now") {
                std::cout << "[ERROR] Invalid generator. Choose: pattern, uuid, random, or now\n";
                continue;
            }
            
            std::string pattern;
            if (generator == "pattern") {
                std::cout << "  Pattern (use {i} for row number, e.g., User{i}): ";
                std::getline(std::cin, pattern);
                
                if (pattern.empty()) {
                    std::cout << "[ERROR] Pattern cannot be empty for 'pattern' generator.\n";
                    continue;
                }
            }
            
            columns.push_back(TestColumn(name, type, generator, pattern));
            std::cout << "[OK] Column added!\n\n";
            col_num++;
        }
        
        // Add auto-increment id column at the beginning
        std::vector<TestColumn> final_columns;
        final_columns.push_back(TestColumn("id", "int", "auto", ""));
        final_columns.insert(final_columns.end(), columns.begin(), columns.end());
        
        std::cout << "\n[OK] Schema defined (with auto-increment 'id' column):\n";
        display_schema(final_columns);
        
        return final_columns;
    }
    
    static void display_schema(const std::vector<TestColumn>& columns) {
        std::cout << "+----------------+----------+------------+---------------------+\n";
        std::cout << "| Column Name    | Type     | Generator  | Pattern             |\n";
        std::cout << "+----------------+----------+------------+---------------------+\n";
        
        for (const auto& col : columns) {
            std::cout << "| " << std::left << std::setw(15) << col.name 
                     << " | " << std::setw(8) << col.type
                     << " | " << std::setw(10) << col.generator
                     << " | " << std::setw(19) << (col.pattern.empty() ? "-" : col.pattern) << " |\n";
        }
        
        std::cout << "+----------------+----------+------------+---------------------+\n";
    }
    
    static size_t prompt_row_count() {
        std::cout << "\nStep 5: Data Volume\n";
        std::cout << "-------------------\n";
        std::cout << "How many rows do you want to generate?\n";
        std::cout << "  Suggestions:\n";
        std::cout << "    - Small test: 1,000 rows\n";
        std::cout << "    - Medium test: 10,000 rows\n";
        std::cout << "    - Large test: 100,000 rows\n";
        std::cout << "    - Stress test: 1,000,000+ rows\n";
        std::cout << "\nEnter number of rows (default: 1000): ";
        
        std::string input;
        std::getline(std::cin, input);
        
        if (input.empty()) {
            return 1000;
        }
        
        try {
            size_t rows = std::stoul(input);
            if (rows == 0) {
                std::cout << "[ERROR] Number of rows must be greater than 0.\n";
                return prompt_row_count();
            }
            if (rows > 10000000) {
                std::cout << "[WARNING] That's a lot of rows! Are you sure? (y/n): ";
                std::string confirm;
                std::getline(std::cin, confirm);
                if (confirm != "y" && confirm != "Y") {
                    return prompt_row_count();
                }
            }
            return rows;
        } catch (...) {
            std::cout << "[ERROR] Invalid number. Please enter a valid integer.\n";
            return prompt_row_count();
        }
    }
    
    static size_t prompt_batch_size(size_t total_rows) {
        std::cout << "\nStep 6: Batch Size\n";
        std::cout << "------------------\n";
        std::cout << "Batch size controls how many rows are inserted at once.\n";
        std::cout << "  - Larger batches = faster but more memory\n";
        std::cout << "  - Smaller batches = slower but safer\n";
        std::cout << "\nRecommended batch size: ";
        
        size_t recommended = 1000;
        if (total_rows > 100000) recommended = 5000;
        if (total_rows > 1000000) recommended = 10000;
        
        std::cout << recommended << "\n";
        std::cout << "Enter batch size (or press Enter for recommended): ";
        
        std::string input;
        std::getline(std::cin, input);
        
        if (input.empty()) {
            return recommended;
        }
        
        try {
            size_t batch = std::stoul(input);
            if (batch == 0) {
                std::cout << "[ERROR] Batch size must be greater than 0.\n";
                return prompt_batch_size(total_rows);
            }
            if (batch > total_rows) {
                std::cout << "[WARNING] Batch size is larger than total rows. Using " << total_rows << " instead.\n";
                return total_rows;
            }
            return batch;
        } catch (...) {
            std::cout << "[ERROR] Invalid number. Please enter a valid integer.\n";
            return prompt_batch_size(total_rows);
        }
    }
    
    static bool show_summary_and_confirm(const std::string& db_type, 
                                        const std::string& connection,
                                        const std::string& table_name,
                                        const std::vector<TestColumn>& columns,
                                        size_t num_rows,
                                        size_t batch_size) {
        std::cout << "\n";
        std::cout << "+============================================================+\n";
        std::cout << "|                    SUMMARY                                 |\n";
        std::cout << "+============================================================+\n\n";
        
        std::cout << "Database Type:    " << db_type << "\n";
        std::cout << "Connection:       " << connection << "\n";
        std::cout << "Table Name:       " << table_name << "\n";
        std::cout << "Number of Rows:   " << num_rows << "\n";
        std::cout << "Batch Size:       " << batch_size << "\n";
        std::cout << "Number of Columns: " << columns.size() << "\n\n";
        
        display_schema(columns);
        
        // Estimate time
        double estimated_seconds = (num_rows / 10000.0) * 1.0;  // Rough estimate
        std::cout << "\n[ESTIMATE] Estimated time: ~" << std::fixed << std::setprecision(1) 
                 << estimated_seconds << " seconds\n";
        
        std::cout << "\n[WARNING] This will create/modify the table '" << table_name << "'.\n";
        std::cout << "Are you sure you want to proceed? (yes/no): ";
        
        std::string confirm;
        std::getline(std::cin, confirm);
        
        return (confirm == "yes" || confirm == "YES" || confirm == "y" || confirm == "Y");
    }
    
    static int execute_generation(const std::string& db_type,
                                  const std::string& connection,
                                  const std::string& table_name,
                                  const std::vector<TestColumn>& columns,
                                  size_t num_rows,
                                  size_t batch_size) {
        std::cout << "\n";
        std::cout << "+============================================================+\n";
        std::cout << "|              GENERATING TEST DATA                          |\n";
        std::cout << "+============================================================+\n\n";
        
        try {
            auto adapter = AdapterFactory::create(db_type, connection);
            adapter->connect();
            
            // Check if table already exists
            bool table_exists = false;
            try {
                size_t count = adapter->get_row_count(table_name);
                table_exists = true;
                
                // Table exists - ask user what to do
                std::cout << "\n[WARNING] Table '" << table_name << "' already exists with " << count << " rows.\n";
                std::cout << "What would you like to do?\n";
                std::cout << "  1) Drop and recreate (WARNING: deletes all existing data)\n";
                std::cout << "  2) Append to existing table\n";
                std::cout << "  3) Cancel and choose a different table name\n";
                std::cout << "\nEnter your choice (1-3): ";
                
                std::string choice;
                std::getline(std::cin, choice);
                
                if (choice == "1") {
                    std::cout << "\n[CONFIRM] Are you ABSOLUTELY SURE you want to delete all data? (type 'DELETE' to confirm): ";
                    std::string confirm;
                    std::getline(std::cin, confirm);
                    
                    if (confirm != "DELETE") {
                        std::cout << "[CANCELLED] Operation cancelled. No changes made.\n";
                        adapter->disconnect();
                        return 0;
                    }
                    
                    std::cout << "[DROP] Dropping existing table...\n";
                    std::string drop_sql = "DROP TABLE " + adapter->quote_identifier(table_name);
                    adapter->execute(drop_sql);
                    table_exists = false;
                } else if (choice == "2") {
                    std::cout << "[APPEND] Will append to existing table...\n";
                    // Don't create table, just insert data
                } else {
                    std::cout << "[CANCELLED] Operation cancelled.\n";
                    adapter->disconnect();
                    return 0;
                }
            } catch (...) {
                // Table doesn't exist, which is fine
                table_exists = false;
            }
            
            // Create table if it doesn't exist
            if (!table_exists) {
                std::cout << "[CREATE] Creating table...\n";
                std::string create_sql = build_create_table_sql(db_type, table_name, columns, adapter.get());
                
                // Display the SQL being executed
                std::cout << "\n[SQL] Table creation statement:\n";
                std::cout << "--------------------------------------\n";
                std::cout << create_sql << ";\n";
                std::cout << "--------------------------------------\n\n";
                
                adapter->execute(create_sql);
                std::cout << "[OK] Table created\n\n";
            } else {
                std::cout << "\n";
            }
            
            // Generate data
            std::cout << "[GENERATE] Generating " << num_rows << " rows...\n\n";
            adapter->begin_transaction();
            
            size_t inserted = 0;
            ProgressBar progress(num_rows, 50, "Inserting");
            
            for (size_t batch_start = 0; batch_start < num_rows; batch_start += batch_size) {
                size_t batch_end = std::min(batch_start + batch_size, num_rows);
                size_t current_batch_size = batch_end - batch_start;
                
                std::string insert_sql = build_insert_sql(table_name, columns, batch_start, current_batch_size, adapter.get());
                adapter->execute(insert_sql);
                
                inserted += current_batch_size;
                progress.update(inserted);
            }
            
            progress.complete();
            
            std::cout << "\n[COMMIT] Committing transaction...\n";
            adapter->commit();
            
            std::cout << "\n";
            std::cout << "+============================================================+\n";
            std::cout << "|                    SUCCESS!                                |\n";
            std::cout << "+============================================================+\n\n";
            std::cout << "[TABLE] Table: " << table_name << "\n";
            std::cout << "[DATABASE] Database: " << db_type << "://" << connection << "\n\n";
            
            adapter->disconnect();
            return 0;
            
        } catch (const std::exception& e) {
            std::string error_msg = e.what();
            std::cout << "\n[ERROR] Error: " << error_msg << "\n";
            
            // Provide specific help based on error type
            if (error_msg.find("more than one primary key") != std::string::npos) {
                std::cout << "\n[TIP] This error usually means:\n";
                std::cout << "  - The table already exists with a different schema\n";
                std::cout << "  - Solution 1: Delete the database file:\n";
                if (db_type == "sqlite") {
                    std::cout << "      del " << connection << "\n";
                }
                std::cout << "  - Solution 2: Run the wizard again and choose option 1 to drop the table\n";
                std::cout << "  - Solution 3: Choose a different table name\n";
            } else if (error_msg.find("permission") != std::string::npos || 
                       error_msg.find("denied") != std::string::npos) {
                std::cout << "\n[TIP] Permission issues:\n";
                std::cout << "  - Check that you have write access to the database location\n";
                std::cout << "  - Try running as administrator (Windows) or with sudo (Linux)\n";
            } else if (error_msg.find("connect") != std::string::npos || 
                       error_msg.find("connection") != std::string::npos) {
                std::cout << "\n[TIP] Connection issues:\n";
                std::cout << "  - Verify the database server is running\n";
                std::cout << "  - Check your connection credentials\n";
                std::cout << "  - Ensure the database exists\n";
            } else {
                std::cout << "\n[TIP] Common issues:\n";
                std::cout << "  - Verify database permissions\n";
                std::cout << "  - Ensure the database file/server is accessible\n";
                std::cout << "  - Check that your schema is valid\n";
            }
            
            return 1;
        }
    }
    
    static std::string build_create_table_sql(const std::string& db_type,
                                              const std::string& table_name,
                                              const std::vector<TestColumn>& columns,
                                              DatabaseAdapter* adapter) {
        std::stringstream create_sql;
        create_sql << "CREATE TABLE IF NOT EXISTS " << adapter->quote_identifier(table_name) << " (";
        
        bool has_primary_key = false;
        for (size_t i = 0; i < columns.size(); ++i) {
            if (i > 0) create_sql << ", ";
            
            const auto& col = columns[i];
            create_sql << adapter->quote_identifier(col.name) << " ";
            
            std::string db_col_type = map_column_type(db_type, col);
            create_sql << db_col_type;
            
            if (col.generator == "auto") {
                if (has_primary_key) {
                    throw std::runtime_error("Multiple auto-increment columns detected. Only one PRIMARY KEY allowed.");
                }
                
                if (db_type == "mysql") {
                    create_sql << " AUTO_INCREMENT PRIMARY KEY";
                } else if (db_type == "sqlite") {
                    create_sql << " PRIMARY KEY AUTOINCREMENT";
                } else if (db_type == "postgres") {
                    // SERIAL already includes auto-increment behavior
                    create_sql << " PRIMARY KEY";
                }
                has_primary_key = true;
            }
        }
        
        create_sql << ")";
        return create_sql.str();
    }
    
    static std::string build_insert_sql(const std::string& table_name,
                                        const std::vector<TestColumn>& columns,
                                        size_t batch_start,
                                        size_t batch_size,
                                        DatabaseAdapter* adapter) {
        std::stringstream insert_sql;
        insert_sql << "INSERT INTO " << adapter->quote_identifier(table_name) << " (";
        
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
        
        for (size_t i = 0; i < batch_size; ++i) {
            size_t row_num = batch_start + i + 1;
            if (i > 0) insert_sql << ", ";
            insert_sql << "(";
            
            for (size_t c = 0; c < insert_columns.size(); ++c) {
                if (c > 0) insert_sql << ", ";
                
                std::string value = TestDataGenerator::generate_value(insert_columns[c], row_num);
                
                if (value == "CURRENT_TIMESTAMP" || value == "NULL") {
                    insert_sql << value;
                } else {
                    insert_sql << "'" << escape_sql(value) << "'";
                }
            }
            
            insert_sql << ")";
        }
        
        return insert_sql.str();
    }
    
    static std::string map_column_type(const std::string& db_type, const TestColumn& col) {
        if (col.generator == "auto") {
            if (db_type == "postgres") return "SERIAL";
            if (db_type == "mysql") return "INT";
            return "INTEGER";  // For SQLite - PRIMARY KEY and AUTOINCREMENT added separately
        }
        
        if (col.type == "int") {
            return (db_type == "mysql") ? "INT" : "INTEGER";
        }
        
        if (col.type == "string") {
            if (db_type == "sqlite") return "TEXT";
            return "VARCHAR(255)";
        }
        
        if (col.type == "text") return "TEXT";
        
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
    
    static bool is_valid_identifier(const std::string& name) {
        if (name.empty()) return false;
        
        for (char c : name) {
            if (!std::isalnum(c) && c != '_') {
                return false;
            }
        }
        
        return true;
    }
};

} // namespace stagi
