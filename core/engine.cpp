// Core migration engine

namespace stagi {

class MigrationEngine {
private:
    MigrationConfig config;
    Logger logger;
    RecoveryJournal journal;
    StateMachine state_machine;
    MigrationExecutor executor;
    
    std::unique_ptr<DatabaseAdapter> source_adapter;
    std::unique_ptr<DatabaseAdapter> target_adapter;
    
public:
    MigrationEngine(const MigrationConfig& cfg, const std::string& migration_id)
        : config(cfg),
          logger("migration_" + migration_id + ".log"),
          journal("migration_" + migration_id + "_recovery.jsonl"),
          executor(logger, journal) {}
    
    bool run() {
        try {
            logger.info("Starting migration: " + config.source_type + " -> " + config.target_type);
            
            // Stage 1: Pre-flight validation
            if (!preflight()) return false;
            
            // Stage 2: Snapshot source
            if (!snapshot_source()) return false;
            
            // Stage 3: Prepare target
            if (!prepare_target()) return false;
            
            // Stage 4: Schema migration
            Schema schema;
            if (!migrate_schema(schema)) return false;
            
            // Stage 5: Data migration
            if (!migrate_data(schema)) return false;
            
            // Stage 6: Verification
            if (!verify(schema)) return false;
            
            // Stage 7: Atomic cutover
            if (!commit()) return false;
            
            // Stage 8: Cleanup
            if (!cleanup()) return false;
            
            state_machine.transition_to(MigrationStage::COMPLETE);
            journal.write_stage_complete(MigrationStage::COMPLETE);
            logger.info("Migration completed successfully");
            
            return true;
            
        } catch (const std::exception& e) {
            logger.error("Migration failed: " + std::string(e.what()));
            state_machine.set_failed();
            journal.write_stage_complete(MigrationStage::FAILED);
            rollback();
            return false;
        }
    }
    
private:
    bool preflight() {
        logger.info("Stage 1: Pre-flight validation");
        journal.write_stage_start(MigrationStage::PREFLIGHT);
        
        // Create adapters
        try {
            source_adapter = AdapterFactory::create(config.source_type, config.source_connection);
            target_adapter = AdapterFactory::create(config.target_type, config.target_connection);
        } catch (const std::exception& e) {
            logger.error("Failed to create adapters: " + std::string(e.what()));
            return false;
        }
        
        // Test connections
        try {
            source_adapter->connect();
            if (!source_adapter->is_connected()) {
                logger.error("Failed to connect to source database");
                return false;
            }
            logger.info("Source database connected");
            
            target_adapter->connect();
            if (!target_adapter->is_connected()) {
                logger.error("Failed to connect to target database");
                return false;
            }
            logger.info("Target database connected");
            
        } catch (const std::exception& e) {
            logger.error("Connection failed: " + std::string(e.what()));
            return false;
        }
        
        state_machine.transition_to(MigrationStage::SNAPSHOT);
        journal.write_stage_complete(MigrationStage::PREFLIGHT);
        return true;
    }
    
    bool snapshot_source() {
        logger.info("Stage 2: Snapshot source");
        journal.write_stage_start(MigrationStage::SNAPSHOT);
        
        // Set transaction isolation level for consistent snapshot
        try {
            if (config.isolation_level == "SERIALIZABLE") {
                source_adapter->execute("SET TRANSACTION ISOLATION LEVEL SERIALIZABLE");
                logger.info("Set source isolation level to SERIALIZABLE");
            } else if (config.isolation_level == "REPEATABLE READ") {
                source_adapter->execute("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ");
                logger.info("Set source isolation level to REPEATABLE READ");
            }
        } catch (const std::exception& e) {
            logger.warn("Could not set isolation level: " + std::string(e.what()));
        }
        
        // Begin read transaction on source
        source_adapter->begin_transaction();
        logger.info("Source snapshot created with " + config.isolation_level + " isolation");
        
        state_machine.transition_to(MigrationStage::PREPARE);
        journal.write_stage_complete(MigrationStage::SNAPSHOT);
        return true;
    }
    
    bool prepare_target() {
        logger.info("Stage 3: Prepare target");
        journal.write_stage_start(MigrationStage::PREPARE);
        
        // Begin transaction on target
        target_adapter->begin_transaction();
        logger.info("Target prepared (shadow schema)");
        
        state_machine.transition_to(MigrationStage::SCHEMA);
        journal.write_stage_complete(MigrationStage::PREPARE);
        return true;
    }
    
    bool migrate_schema(Schema& schema) {
        logger.info("Stage 4: Schema migration");
        journal.write_stage_start(MigrationStage::SCHEMA);
        
        // Introspect source schema
        schema = source_adapter->introspect_schema();
        logger.info("Introspected " + std::to_string(schema.tables.size()) + " tables");
        
        // Create tables in target
        for (auto& table : schema.tables) {
            logger.info("Creating table '" + table.name + "'");
            
            // Map column types from source to target using semantic types
            Table mapped_table = table;
            for (auto& col : mapped_table.columns) {
                std::string original_type = col.type;
                
                // Use semantic type for intelligent mapping if available
                if (!col.semantic_type.empty() && col.semantic_type != "unknown") {
                    col.type = map_semantic_type_to_target(col.semantic_type);
                } else {
                    col.type = target_adapter->map_type(original_type);
                }
                
                // Handle default values based on semantic type
                if (!col.default_value.empty()) {
                    col.default_value = map_default_value(col.default_value, col.semantic_type, col.type);
                }
            }
            
            target_adapter->create_table(mapped_table);
            
            // Create indexes (optionally defer)
            for (const auto& index : table.indexes) {
                target_adapter->create_index(table.name, index);
            }
        }
        
        state_machine.transition_to(MigrationStage::DATA);
        journal.write_stage_complete(MigrationStage::SCHEMA, {
            {"tables", std::to_string(schema.tables.size())}
        });
        return true;
    }
    
    std::string map_semantic_type_to_target(const std::string& semantic_type) {
        // Map semantic types to target database types
        std::string target_type = config.target_type;
        
        if (target_type == "postgres") {
            if (semantic_type == "boolean") return "BOOLEAN";
            if (semantic_type == "integer") return "BIGINT";
            if (semantic_type == "serial") return "BIGSERIAL";
            if (semantic_type == "decimal") return "NUMERIC";
            if (semantic_type == "float") return "DOUBLE PRECISION";
            if (semantic_type == "string") return "TEXT";
            if (semantic_type == "timestamp") return "TIMESTAMP";
            if (semantic_type == "date") return "DATE";
            if (semantic_type == "time") return "TIME";
            if (semantic_type == "uuid") return "UUID";
            if (semantic_type == "json") return "JSONB";
            if (semantic_type == "binary") return "BYTEA";
        } else if (target_type == "sqlite") {
            if (semantic_type == "boolean") return "INTEGER";
            if (semantic_type == "integer" || semantic_type == "serial") return "INTEGER";
            if (semantic_type == "decimal" || semantic_type == "float") return "REAL";
            if (semantic_type == "string" || semantic_type == "timestamp" || 
                semantic_type == "date" || semantic_type == "time" || 
                semantic_type == "uuid" || semantic_type == "json") return "TEXT";
            if (semantic_type == "binary") return "BLOB";
        }
        
        // Fallback to adapter's map_type
        return target_adapter->map_type(semantic_type);
    }
    
    std::string map_default_value(const std::string& default_val, 
                                   const std::string& semantic_type,
                                   const std::string& target_type) {
        if (default_val.empty()) return "";
        
        std::string def = default_val;
        std::string upper_def = def;
        std::transform(upper_def.begin(), upper_def.end(), upper_def.begin(), ::toupper);
        
        // Remove database-specific functions
        if (def.find("nextval") != std::string::npos ||
            def.find("CURRENT_") != std::string::npos ||
            def.find("now()") != std::string::npos ||
            def.find("::") != std::string::npos) {
            return "";
        }
        
        // Handle boolean conversions
        if (semantic_type == "boolean") {
            if (config.target_type == "postgres") {
                // Convert numeric to boolean
                if (def == "0" || def == "'0'") return "false";
                if (def == "1" || def == "'1'") return "true";
                if (upper_def == "FALSE" || upper_def == "'F'") return "false";
                if (upper_def == "TRUE" || upper_def == "'T'") return "true";
            } else if (config.target_type == "sqlite") {
                // Convert boolean to numeric
                if (upper_def == "FALSE" || upper_def == "'F'" || def == "false") return "0";
                if (upper_def == "TRUE" || upper_def == "'T'" || def == "true") return "1";
            }
        }
        
        // Handle timestamp/date defaults
        if (semantic_type == "timestamp" || semantic_type == "date") {
            if (upper_def.find("CURRENT") != std::string::npos || 
                upper_def.find("NOW") != std::string::npos) {
                return "";  // Remove time functions - they're database-specific
            }
        }
        
        return def;
    }
    
    bool migrate_data(const Schema& schema) {
        logger.info("Stage 5: Data migration");
        journal.write_stage_start(MigrationStage::DATA);
        
        bool success = executor.execute_data_migration(
            *source_adapter, *target_adapter, schema, config
        );
        
        if (!success) {
            return false;
        }
        
        state_machine.transition_to(MigrationStage::VERIFY);
        journal.write_stage_complete(MigrationStage::DATA);
        return true;
    }
    
    bool verify(const Schema& schema) {
        logger.info("Stage 6: Verification");
        journal.write_stage_start(MigrationStage::VERIFY);
        
        bool success = executor.verify(
            *source_adapter, *target_adapter, schema, config.verification_level
        );
        
        if (!success) {
            logger.error("Verification failed - rolling back");
            return false;
        }
        
        state_machine.transition_to(MigrationStage::COMMIT);
        journal.write_stage_complete(MigrationStage::VERIFY);
        return true;
    }
    
    bool commit() {
        logger.info("Stage 7: Atomic cutover");
        journal.write_stage_start(MigrationStage::COMMIT);
        
        // Commit target transaction
        target_adapter->commit();
        logger.info("Target committed");
        
        // Close source snapshot
        source_adapter->commit();
        
        state_machine.transition_to(MigrationStage::CLEANUP);
        journal.write_stage_complete(MigrationStage::COMMIT);
        return true;
    }
    
    bool cleanup() {
        logger.info("Stage 8: Cleanup");
        journal.write_stage_start(MigrationStage::CLEANUP);
        
        // Disconnect adapters
        source_adapter->disconnect();
        target_adapter->disconnect();
        
        logger.info("Cleanup completed");
        journal.write_stage_complete(MigrationStage::CLEANUP);
        return true;
    }
    
    void rollback() {
        logger.warn("Rolling back migration");
        try {
            if (target_adapter && target_adapter->is_connected()) {
                target_adapter->rollback();
            }
            if (source_adapter && source_adapter->is_connected()) {
                source_adapter->rollback();
            }
        } catch (...) {
            logger.error("Rollback failed");
        }
    }
};

} // namespace stagi
