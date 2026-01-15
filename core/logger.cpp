// Logging system - operational log and recovery journal

namespace stagi {

enum class LogLevel {
    DEBUG,
    INFO,
    WARN,
    ERROR
};

class Logger {
private:
    std::ofstream log_file;
    LogLevel min_level;
    std::mutex log_mutex;
    
    std::string level_to_string(LogLevel level) {
        switch (level) {
            case LogLevel::DEBUG: return "DEBUG";
            case LogLevel::INFO:  return "INFO";
            case LogLevel::WARN:  return "WARN";
            case LogLevel::ERROR: return "ERROR";
        }
        return "UNKNOWN";
    }
    
    std::string get_timestamp() {
        auto now = std::chrono::system_clock::now();
        auto time = std::chrono::system_clock::to_time_t(now);
        std::stringstream ss;
        ss << std::put_time(std::localtime(&time), "%Y-%m-%d %H:%M:%S");
        return ss.str();
    }
    
public:
    Logger(const std::string& log_path = "", LogLevel level = LogLevel::INFO) 
        : min_level(level) {
        if (!log_path.empty()) {
            log_file.open(log_path, std::ios::app);
        }
    }
    
    void log(LogLevel level, const std::string& message) {
        if (level < min_level) return;
        
        std::lock_guard<std::mutex> lock(log_mutex);
        std::string log_line = get_timestamp() + " [" + level_to_string(level) + "] " + message;
        
        std::cout << log_line << std::endl;
        if (log_file.is_open()) {
            log_file << log_line << std::endl;
            log_file.flush();
        }
    }
    
    void debug(const std::string& msg) { log(LogLevel::DEBUG, msg); }
    void info(const std::string& msg) { log(LogLevel::INFO, msg); }
    void warn(const std::string& msg) { log(LogLevel::WARN, msg); }
    void error(const std::string& msg) { log(LogLevel::ERROR, msg); }
};

} // namespace stagi
