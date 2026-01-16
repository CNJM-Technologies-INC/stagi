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
        // Build dependency graph for topological sort
        std::map<std::string, std::vector<std::string>> graph;  // table -> dependent tables
        std::map<std::string, int> in_degree;  // table -> number of dependencies
        
        // Initialize all tables
        for (const auto& table : schema.tables) {
            in_degree[table.name] = 0;
            graph[table.name] = std::vector<std::string>();
        }
        
        // Build graph from foreign keys
        for (const auto& table : schema.tables) {
            for (const auto& fk : table.foreign_keys) {
                // Skip self-referential FKs (handle separately)
                if (fk.referenced_table != table.name) {
                    graph[fk.referenced_table].push_back(table.name);
                    in_degree[table.name]++;
                }
            }
        }
        
        // Kahn's algorithm for topological sort
        std::queue<std::string> queue;
        for (const auto& [table, degree] : in_degree) {
            if (degree == 0) {
                queue.push(table);
            }
        }
        
        std::vector<std::string> result;
        while (!queue.empty()) {
            std::string table = queue.front();
            queue.pop();
            result.push_back(table);
            
            // Reduce in-degree for dependent tables
            for (const auto& dependent : graph[table]) {
                in_degree[dependent]--;
                if (in_degree[dependent] == 0) {
                    queue.push(dependent);
                }
            }
        }
        
        // Check for circular dependencies
        if (result.size() != schema.tables.size()) {
            logger.warn("Circular foreign key dependencies detected. Some tables may fail to migrate.");
            // Add remaining tables (with circular deps) at the end
            for (const auto& table : schema.tables) {
                if (std::find(result.begin(), result.end(), table.name) == result.end()) {
                    result.push_back(table.name);
                }
            }
        }
        
        return result;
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
