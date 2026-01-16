// Command-line interface

namespace stagi {

class CLI {
public:
    int run(int argc, char* argv[]) {
        if (argc < 2) {
            print_usage();
            return 1;
        }
        
        std::string command = argv[1];
        
        if (command == "migrate") {
            return cmd_migrate(argc, argv);
        }
        else if (command == "describe") {
            return cmd_describe(argc, argv);
        }
        else if (command == "verify") {
            return cmd_verify(argc, argv);
        }
        else if (command == "status") {
            return cmd_status(argc, argv);
        }
        else if (command == "resume") {
            return cmd_resume(argc, argv);
        }
        else if (command == "--gtd" || command == "generate-test-data") {
            // Check if running in interactive mode (no --target specified)
            bool has_target = false;
            for (int i = 2; i < argc; i++) {
                if (std::string(argv[i]) == "--target") {
                    has_target = true;
                    break;
                }
            }
            
            if (!has_target) {
                // Interactive mode
                return InteractiveGTD::run();
            } else {
                // Command-line mode
                return GenerateTestDataCommand::execute(argc, argv);
            }
        }
        else if (command == "list-adapters") {
            return cmd_list_adapters();
        }
        else if (command == "version") {
            std::cout << "Stagi v" << STAGI_VERSION << std::endl;
            return 0;
        }
        else if (command == "help" || command == "--help" || command == "-h") {
            print_usage();
            return 0;
        }
        else {
            std::cerr << "Unknown command: " << command << std::endl;
            print_usage();
            return 0;
        }
    }
    
private:
    int cmd_migrate(int argc, char* argv[]) {
        MigrationConfig config;
        std::string config_file;
        
        // Parse arguments
        for (int i = 2; i < argc; i++) {
            std::string arg = argv[i];
            
            if (arg == "--config" && i + 1 < argc) {
                config_file = argv[++i];
            }
            else if (arg == "--source" && i + 1 < argc) {
                std::string source = argv[++i];
                parse_connection_string(source, config.source_type, config.source_connection);
            }
            else if (arg == "--target" && i + 1 < argc) {
                std::string target = argv[++i];
                parse_connection_string(target, config.target_type, config.target_connection);
            }
            else if (arg == "--chunk-size" && i + 1 < argc) {
                config.chunk_size = std::stoul(argv[++i]);
            }
            else if (arg == "--verify" && i + 1 < argc) {
                std::string level = argv[++i];
                if (level == "none") config.verification_level = VerificationLevel::NONE;
                else if (level == "basic") config.verification_level = VerificationLevel::BASIC;
                else if (level == "standard") config.verification_level = VerificationLevel::STANDARD;
                else if (level == "full") config.verification_level = VerificationLevel::FULL;
            }
        }
        
        // Load config file if specified
        if (!config_file.empty()) {
            try {
                config = ConfigParser::parse_file(config_file);
            } catch (const std::exception& e) {
                std::cerr << "Error loading config: " << e.what() << std::endl;
                return 1;
            }
        }
        
        // Validate config
        if (config.source_type.empty() || config.target_type.empty()) {
            std::cerr << "Error: Source and target must be specified" << std::endl;
            return 1;
        }
        
        if (config.source_connection.empty() || config.target_connection.empty()) {
            std::cerr << "Error: Source and target connections must be specified" << std::endl;
            return 1;
        }
        
        // Generate migration ID
        std::string migration_id = generate_migration_id();
        
        std::cout << "\n=== Stagi Migration ===" << std::endl;
        std::cout << "Migration ID: " << migration_id << std::endl;
        std::cout << "Source: " << config.source_type << "://" << config.source_connection << std::endl;
        std::cout << "Target: " << config.target_type << "://" << config.target_connection << std::endl;
        std::cout << "Chunk size: " << config.chunk_size << " rows" << std::endl;
        std::cout << "Verification: " << verification_level_str(config.verification_level) << std::endl;
        std::cout << "======================\n" << std::endl;
        
        // Run migration
        try {
            std::cout << "Creating migration engine..." << std::endl;
            MigrationEngine engine(config, migration_id);
            std::cout << "Starting migration..." << std::endl;
            bool success = engine.run();
            
            if (success) {
                std::cout << "\n[OK] Migration completed successfully!" << std::endl;
                std::cout << "Logs: migration_" << migration_id << ".log" << std::endl;
                std::cout << "Journal: migration_" << migration_id << "_recovery.jsonl" << std::endl;
            } else {
                std::cout << "\n[FAILED] Migration failed. Check logs for details." << std::endl;
            }
            
            return success ? 0 : 1;
            
        } catch (const std::exception& e) {
            std::cerr << "\n[FAILED] Migration error: " << e.what() << std::endl;
            return 1;
        } catch (...) {
            std::cerr << "\n[FAILED] Unknown error occurred" << std::endl;
            return 1;
        }
    }
    
    int cmd_describe(int argc, char* argv[]) {
        std::string db_uri;
        std::string output_format = "text";
        
        for (int i = 2; i < argc; i++) {
            std::string arg = argv[i];
            if (arg == "--source" && i + 1 < argc) {
                db_uri = argv[++i];
            }
            else if (arg == "--format" && i + 1 < argc) {
                output_format = argv[++i];
            }
        }
        
        if (db_uri.empty()) {
            std::cerr << "Error: --source required" << std::endl;
            std::cerr << "Usage: stagi describe --source <uri> [--format text|json]" << std::endl;
            return 1;
        }
        
        try {
            std::string db_type, db_connection;
            parse_connection_string(db_uri, db_type, db_connection);
            
            std::cout << "Connecting to " << db_type << "..." << std::endl;
            
            auto adapter = AdapterFactory::create(db_type, db_connection);
            adapter->connect();
            
            std::cout << "Introspecting schema..." << std::endl;
            Schema schema = adapter->introspect_schema();
            
            adapter->disconnect();
            
            // Create data/schemas directory
            #ifdef _WIN32
                _mkdir("data");
                _mkdir("data/schemas");
            #else
                mkdir("data", 0755);
                mkdir("data/schemas", 0755);
            #endif
            
            // Generate filename
            std::string safe_name = db_connection;
            std::replace(safe_name.begin(), safe_name.end(), '/', '_');
            std::replace(safe_name.begin(), safe_name.end(), ':', '_');
            std::replace(safe_name.begin(), safe_name.end(), '@', '_');
            
            auto now = std::chrono::system_clock::now();
            auto time = std::chrono::system_clock::to_time_t(now);
            std::stringstream timestamp;
            timestamp << std::put_time(std::localtime(&time), "%Y%m%d_%H%M%S");
            
            std::string filename = "data/schemas/" + db_type + "_" + safe_name + "_" + timestamp.str();
            
            if (output_format == "json") {
                filename += ".json";
                write_schema_json(schema, filename);
            } else {
                filename += ".txt";
                write_schema_text(schema, filename);
            }
            
            std::cout << "\n[OK] Schema exported to: " << filename << std::endl;
            std::cout << "Tables: " << schema.tables.size() << std::endl;
            
            size_t total_columns = 0;
            for (const auto& table : schema.tables) {
                total_columns += table.columns.size();
            }
            std::cout << "Columns: " << total_columns << std::endl;
            
            return 0;
            
        } catch (const std::exception& e) {
            std::cerr << "[FAILED] " << e.what() << std::endl;
            return 1;
        }
    }
    
    void write_schema_text(const Schema& schema, const std::string& filename) {
        std::ofstream file(filename);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open file: " + filename);
        }
        
        file << "Database Schema\n";
        file << "===============\n\n";
        file << "Tables: " << schema.tables.size() << "\n\n";
        
        for (const auto& table : schema.tables) {
            file << "Table: " << table.name << "\n";
            file << std::string(table.name.length() + 7, '-') << "\n";
            
            file << "Columns:\n";
            for (const auto& col : table.columns) {
                file << "  - " << col.name << " (" << col.type << ")";
                if (col.primary_key) file << " PRIMARY KEY";
                if (!col.nullable) file << " NOT NULL";
                if (!col.default_value.empty()) file << " DEFAULT " << col.default_value;
                file << "\n";
            }
            
            if (!table.foreign_keys.empty()) {
                file << "\nForeign Keys:\n";
                for (const auto& fk : table.foreign_keys) {
                    file << "  - " << fk.name << ": " << fk.column 
                         << " -> " << fk.referenced_table << "(" << fk.referenced_column << ")\n";
                }
            }
            
            if (!table.indexes.empty()) {
                file << "\nIndexes:\n";
                for (const auto& idx : table.indexes) {
                    file << "  - " << idx.name;
                    if (idx.unique) file << " (UNIQUE)";
                    file << " on (";
                    for (size_t i = 0; i < idx.columns.size(); ++i) {
                        file << idx.columns[i];
                        if (i < idx.columns.size() - 1) file << ", ";
                    }
                    file << ")\n";
                }
            }
            
            file << "\n";
        }
        
        file.close();
    }
    
    void write_schema_json(const Schema& schema, const std::string& filename) {
        std::ofstream file(filename);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open file: " + filename);
        }
        
        file << "{\n";
        file << "  \"tables\": [\n";
        
        for (size_t t = 0; t < schema.tables.size(); ++t) {
            const auto& table = schema.tables[t];
            file << "    {\n";
            file << "      \"name\": \"" << table.name << "\",\n";
            file << "      \"columns\": [\n";
            
            for (size_t c = 0; c < table.columns.size(); ++c) {
                const auto& col = table.columns[c];
                file << "        {\n";
                file << "          \"name\": \"" << col.name << "\",\n";
                file << "          \"type\": \"" << col.type << "\",\n";
                file << "          \"nullable\": " << (col.nullable ? "true" : "false") << ",\n";
                file << "          \"primary_key\": " << (col.primary_key ? "true" : "false");
                if (!col.default_value.empty()) {
                    file << ",\n          \"default\": \"" << col.default_value << "\"";
                }
                file << "\n        }";
                if (c < table.columns.size() - 1) file << ",";
                file << "\n";
            }
            
            file << "      ]\n";
            file << "    }";
            if (t < schema.tables.size() - 1) file << ",";
            file << "\n";
        }
        
        file << "  ]\n";
        file << "}\n";
        
        file.close();
    }
    
    int cmd_verify(int argc, char* argv[]) {
        std::string source_uri, target_uri;
        
        for (int i = 2; i < argc; i++) {
            std::string arg = argv[i];
            if (arg == "--source" && i + 1 < argc) {
                source_uri = argv[++i];
            }
            else if (arg == "--target" && i + 1 < argc) {
                target_uri = argv[++i];
            }
        }
        
        if (source_uri.empty() || target_uri.empty()) {
            std::cerr << "Error: Both --source and --target required" << std::endl;
            return 1;
        }
        
        std::cout << "Verification feature coming soon" << std::endl;
        return 0;
    }
    
    int cmd_status(int argc, char* argv[]) {
        std::string migration_id;
        
        for (int i = 2; i < argc; i++) {
            std::string arg = argv[i];
            if (arg == "--migration-id" && i + 1 < argc) {
                migration_id = argv[++i];
            }
        }
        
        if (migration_id.empty()) {
            std::cerr << "Error: --migration-id required" << std::endl;
            return 1;
        }
        
        // Read recovery journal
        std::string journal_path = "migration_" + migration_id + "_recovery.jsonl";
        std::ifstream journal(journal_path);
        
        if (!journal.is_open()) {
            std::cerr << "Error: Migration not found: " << migration_id << std::endl;
            return 1;
        }
        
        std::cout << "\n=== Migration Status ===" << std::endl;
        std::cout << "ID: " << migration_id << std::endl;
        std::cout << "\nJournal entries:" << std::endl;
        
        std::string line;
        while (std::getline(journal, line)) {
            std::cout << "  " << line << std::endl;
        }
        
        return 0;
    }
    
    int cmd_resume(int argc, char* argv[]) {
        std::cout << "Resume feature coming soon" << std::endl;
        return 1;
    }
    
    int cmd_list_adapters() {
        std::cout << "\n=== Available Database Adapters ===" << std::endl;
        
        auto types = AdapterFactory::get_supported_types();
        for (const auto& type : types) {
            std::cout << "  - " << type << std::endl;
        }
        
        std::cout << "\nTotal: " << types.size() << " adapters" << std::endl;
        return 0;
    }
    
    void parse_connection_string(const std::string& conn_str, 
                                std::string& type, std::string& connection) {
        // Parse format: type://connection
        size_t pos = conn_str.find("://");
        if (pos != std::string::npos) {
            type = conn_str.substr(0, pos);
            connection = conn_str.substr(pos + 3);
        } else {
            // If no protocol, assume it's just a path
            type = "sqlite";
            connection = conn_str;
        }
    }
    
    std::string generate_migration_id() {
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        std::stringstream ss;
        ss << time;
        return ss.str();
    }
    
    std::string verification_level_str(VerificationLevel level) {
        switch (level) {
            case VerificationLevel::NONE: return "none";
            case VerificationLevel::BASIC: return "basic";
            case VerificationLevel::STANDARD: return "standard";
            case VerificationLevel::FULL: return "full";
        }
        return "unknown";
    }
    
    void print_usage() {
        std::cout << "Stagi - Database Migration Engine v" << STAGI_VERSION << "\n\n";
        std::cout << "Usage:\n";
        std::cout << "  stagi migrate --source <uri> --target <uri> [options]\n";
        std::cout << "  stagi migrate --config <file>\n";
        std::cout << "  stagi describe --source <uri> [--format text|json]\n";
        std::cout << "  stagi verify --source <uri> --target <uri>\n";
        std::cout << "  stagi status --migration-id <id>\n";
        std::cout << "  stagi resume --migration-id <id>\n";
        std::cout << "  stagi --gtd --target <uri> [options]\n";
        std::cout << "  stagi list-adapters\n";
        std::cout << "  stagi version\n";
        std::cout << "  stagi help\n\n";
        
        std::cout << "Core Commands:\n";
        std::cout << "  migrate              Migrate data between databases\n";
        std::cout << "  describe             Introspect and export database schema\n";
        std::cout << "  verify               Verify data consistency between databases\n";
        std::cout << "  status               Check migration status\n";
        std::cout << "  resume               Resume a failed migration\n";
        std::cout << "  list-adapters        List available database adapters\n\n";
        
        std::cout << "Utility Commands:\n";
        std::cout << "  --gtd                Generate Test Data\n";
        std::cout << "                       - Run without --target for interactive wizard\n";
        std::cout << "                       - Run with --target for command-line mode\n\n";
        
        std::cout << "Migration Options:\n";
        std::cout << "  --chunk-size <n>     Number of rows per chunk (default: 10000)\n";
        std::cout << "  --verify <level>     Verification level: none|basic|standard|full\n\n";
        
        std::cout << "Generate Test Data (--gtd):\n";
        std::cout << "  Creates test databases with synthetic data for testing migrations.\n\n";
        std::cout << "  Interactive Mode (Recommended for beginners):\n";
        std::cout << "    stagi --gtd\n";
        std::cout << "    - Step-by-step wizard guides you through the process\n";
        std::cout << "    - Validates all inputs and tests connections\n";
        std::cout << "    - Perfect for first-time users\n\n";
        std::cout << "  Command-Line Mode (For automation):\n";
        std::cout << "    stagi --gtd --target <uri> [options]\n";
        std::cout << "    Required:\n";
        std::cout << "      --target <uri>     Target database URI\n";
        std::cout << "    Options:\n";
        std::cout << "      --table <name>     Table name (default: test_table)\n";
        std::cout << "      --rows <n>         Number of rows (default: 1000)\n";
        std::cout << "      --batch-size <n>   Insert batch size (default: 1000)\n";
        std::cout << "      --schema <def>     Custom schema (see examples)\n\n";
        
        std::cout << "Connection URI Formats:\n";
        std::cout << "  SQLite:     sqlite://path/to/database.db\n";
        std::cout << "  PostgreSQL: postgres://user:password@host:port/database\n";
        std::cout << "  MySQL:      mysql://user:password@host:port/database\n\n";
        
        std::cout << "Examples:\n";
        std::cout << "  # Interactive mode (easiest - just follow the prompts!)\n";
        std::cout << "  stagi --gtd\n\n";
        std::cout << "  # Migrate SQLite to PostgreSQL\n";
        std::cout << "  stagi migrate --source sqlite://app.db --target postgres://user:pass@localhost/app\n\n";
        std::cout << "  # Describe database schema\n";
        std::cout << "  stagi describe --source sqlite://app.db --format json\n\n";
        std::cout << "  # Generate test data (command-line mode)\n";
        std::cout << "  stagi --gtd --target sqlite://test.db --rows 1000\n\n";
        std::cout << "  # Generate 50000 rows in custom table\n";
        std::cout << "  stagi --gtd --target sqlite://large.db --table users --rows 50000\n\n";
        std::cout << "  # Custom schema with product data\n";
        std::cout << "  stagi --gtd --target sqlite://products.db --table products --rows 1000 \\\n";
        std::cout << "    --schema \"id:int:auto,sku:string:pattern:SKU-{i},name:string:pattern:Product {i}\"\n\n";
        
        std::cout << "For detailed help on a specific command, use:\n";
        std::cout << "  stagi <command> --help\n";
    }
};

} // namespace stagi
