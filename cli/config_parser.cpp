// Configuration file parser (simple YAML-like parser)

namespace stagi {

class ConfigParser {
public:
    static MigrationConfig parse_file(const std::string& path) {
        std::ifstream file(path);
        if (!file.is_open()) {
            throw std::runtime_error("Failed to open config file: " + path);
        }
        
        MigrationConfig config;
        std::string line;
        std::string current_section;
        
        while (std::getline(file, line)) {
            // Skip empty lines and comments
            if (line.empty() || line[0] == '#') continue;
            
            // Trim whitespace
            line = trim(line);
            if (line.empty()) continue;
            
            // Section headers
            if (line.back() == ':' && line.find(' ') == std::string::npos) {
                current_section = line.substr(0, line.size() - 1);
                continue;
            }
            
            // Key-value pairs
            size_t colon_pos = line.find(':');
            if (colon_pos != std::string::npos) {
                std::string key = trim(line.substr(0, colon_pos));
                std::string value = trim(line.substr(colon_pos + 1));
                
                parse_key_value(config, current_section, key, value);
            }
        }
        
        return config;
    }
    
private:
    static std::string trim(const std::string& str) {
        size_t start = str.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) return "";
        size_t end = str.find_last_not_of(" \t\r\n");
        return str.substr(start, end - start + 1);
    }
    
    static void parse_key_value(MigrationConfig& config, const std::string& section,
                               const std::string& key, const std::string& value) {
        if (section == "source") {
            if (key == "type") config.source_type = value;
            else if (key == "path" || key == "connection") config.source_connection = value;
        }
        else if (section == "target") {
            if (key == "type") config.target_type = value;
            else if (key == "connection") config.target_connection = value;
        }
        else if (section == "migration") {
            if (key == "chunk_size") config.chunk_size = std::stoul(value);
            else if (key == "parallel_tables") config.parallel_tables = std::stoul(value);
            else if (key == "batch_size") config.batch_size = std::stoul(value);
            else if (key == "max_retries") config.max_retries = std::stoul(value);
            else if (key == "retry_delay_ms") config.retry_delay_ms = std::stoul(value);
            else if (key == "verification_level") {
                if (value == "none") config.verification_level = VerificationLevel::NONE;
                else if (value == "basic") config.verification_level = VerificationLevel::BASIC;
                else if (value == "standard") config.verification_level = VerificationLevel::STANDARD;
                else if (value == "full") config.verification_level = VerificationLevel::FULL;
            }
            else if (key == "backup_before_migration") {
                config.backup_before_migration = (value == "true");
            }
        }
    }
};

} // namespace stagi
