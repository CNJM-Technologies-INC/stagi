// Migration executor - orchestrates the data migration

namespace stagi {

class MigrationExecutor {
private:
    Logger& logger;
    RecoveryJournal& journal;
    ChunkProcessor chunk_processor;
    Verifier verifier;
    
public:
    MigrationExecutor(Logger& log, RecoveryJournal& jrnl)
        : logger(log), journal(jrnl), 
          chunk_processor(log, jrnl), verifier(log) {}
    
    bool execute_data_migration(DatabaseAdapter& source, DatabaseAdapter& target,
                               const Schema& schema, const MigrationConfig& config) {
        
        logger.info("Starting data migration");
        
        // Determine table order (respect foreign keys)
        std::vector<std::string> table_order = determine_table_order(schema);
        
        // Migrate each table
        for (const auto& table_name : table_order) {
            if (!should_migrate_table(table_name, config)) {
                logger.info("Skipping table '" + table_name + "'");
                continue;
            }
            
            bool success = chunk_processor.process_table(
                source, target, table_name, 
                config.chunk_size, config.max_retries, config.retry_delay_ms
            );
            
            if (!success) {
                logger.error("Failed to migrate table '" + table_name + "'");
                return false;
            }
        }
        
        logger.info("Data migration completed");
        return true;
    }
    
    bool verify(DatabaseAdapter& source, DatabaseAdapter& target,
               const Schema& schema, VerificationLevel level) {
        return verifier.verify_migration(source, target, schema, level);
    }
    
private:
    std::vector<std::string> determine_table_order(const Schema& schema) {
        // TODO: Implement topological sort based on foreign keys
        // For now, just return tables in order
        std::vector<std::string> order;
        for (const auto& table : schema.tables) {
            order.push_back(table.name);
        }
        return order;
    }
    
    bool should_migrate_table(const std::string& table_name, const MigrationConfig& config) {
        // Check exclude patterns
        for (const auto& pattern : config.exclude_tables) {
            if (matches_pattern(table_name, pattern)) {
                return false;
            }
        }
        
        // Check include patterns (if specified)
        if (!config.include_tables.empty()) {
            bool included = false;
            for (const auto& pattern : config.include_tables) {
                if (matches_pattern(table_name, pattern)) {
                    included = true;
                    break;
                }
            }
            return included;
        }
        
        return true;
    }
    
    bool matches_pattern(const std::string& str, const std::string& pattern) {
        // Simple wildcard matching (* at end)
        if (pattern.back() == '*') {
            std::string prefix = pattern.substr(0, pattern.size() - 1);
            return str.substr(0, prefix.size()) == prefix;
        }
        return str == pattern;
    }
};

} // namespace stagi
