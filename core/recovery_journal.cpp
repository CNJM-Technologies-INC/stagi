// Recovery journal - machine-readable append-only log

namespace stagi {

class RecoveryJournal {
private:
    std::ofstream journal_file;
    std::mutex journal_mutex;
    std::string journal_path;
    
public:
    RecoveryJournal(const std::string& path) : journal_path(path) {
        journal_file.open(path, std::ios::app);
        if (!journal_file.is_open()) {
            throw std::runtime_error("Failed to open recovery journal: " + path);
        }
    }
    
    void write_stage_start(MigrationStage stage) {
        std::lock_guard<std::mutex> lock(journal_mutex);
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        
        journal_file << "{\"timestamp\":\"" << std::put_time(std::gmtime(&time), "%Y-%m-%dT%H:%M:%SZ")
                    << "\",\"stage\":\"" << stage_to_string(stage)
                    << "\",\"status\":\"in_progress\"}" << std::endl;
        journal_file.flush();
    }
    
    void write_stage_complete(MigrationStage stage, const std::map<std::string, std::string>& metadata = {}) {
        std::lock_guard<std::mutex> lock(journal_mutex);
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        
        std::stringstream ss;
        ss << "{\"timestamp\":\"" << std::put_time(std::gmtime(&time), "%Y-%m-%dT%H:%M:%SZ")
           << "\",\"stage\":\"" << stage_to_string(stage)
           << "\",\"status\":\"complete\"";
        
        for (const auto& [key, value] : metadata) {
            ss << ",\"" << key << "\":\"" << value << "\"";
        }
        ss << "}" << std::endl;
        
        journal_file << ss.str();
        journal_file.flush();
    }
    
    void write_chunk_complete(const std::string& table, size_t chunk_id, size_t rows) {
        std::lock_guard<std::mutex> lock(journal_mutex);
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        
        journal_file << "{\"timestamp\":\"" << std::put_time(std::gmtime(&time), "%Y-%m-%dT%H:%M:%SZ")
                    << "\",\"stage\":\"data\",\"table\":\"" << table
                    << "\",\"chunk\":" << chunk_id
                    << ",\"rows\":" << rows
                    << ",\"status\":\"complete\"}" << std::endl;
        journal_file.flush();
    }
    
    std::vector<std::string> read_all() {
        std::vector<std::string> entries;
        std::ifstream read_file(journal_path);
        std::string line;
        while (std::getline(read_file, line)) {
            entries.push_back(line);
        }
        return entries;
    }
    
private:
    std::string stage_to_string(MigrationStage stage) {
        switch (stage) {
            case MigrationStage::PREFLIGHT: return "preflight";
            case MigrationStage::SNAPSHOT: return "snapshot";
            case MigrationStage::PREPARE: return "prepare";
            case MigrationStage::SCHEMA: return "schema";
            case MigrationStage::DATA: return "data";
            case MigrationStage::VERIFY: return "verify";
            case MigrationStage::COMMIT: return "commit";
            case MigrationStage::CLEANUP: return "cleanup";
            case MigrationStage::COMPLETE: return "complete";
            case MigrationStage::FAILED: return "failed";
        }
        return "unknown";
    }
};

} // namespace stagi
