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
        
        // Begin read transaction on source
        source_adapter->begin_transaction();
        logger.info("Source snapshot created");
        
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
        for (const auto& table : schema.tables) {
            logger.info("Creating table '" + table.name + "'");
            target_adapter->create_table(table);
            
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
