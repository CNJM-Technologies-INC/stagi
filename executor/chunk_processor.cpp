// Chunk processor - handles chunked data migration

namespace stagi {

class ChunkProcessor {
private:
    Logger& logger;
    RecoveryJournal& journal;
    
public:
    ChunkProcessor(Logger& log, RecoveryJournal& jrnl) 
        : logger(log), journal(jrnl) {}
    
    bool process_table(DatabaseAdapter& source, DatabaseAdapter& target, 
                      const std::string& table_name, size_t chunk_size, 
                      size_t max_retries, size_t retry_delay_ms) {
        
        size_t total_rows = source.get_row_count(table_name);
        logger.info("Processing table '" + table_name + "': " + std::to_string(total_rows) + " rows");
        
        size_t offset = 0;
        size_t chunk_id = 0;
        size_t rows_migrated = 0;
        
        while (offset < total_rows) {
            bool success = false;
            size_t attempt = 0;
            
            while (!success && attempt < max_retries) {
                try {
                    // Read chunk from source
                    DataChunk chunk = source.read_chunk(table_name, offset, chunk_size);
                    
                    if (chunk.rows.empty()) {
                        break; // No more data
                    }
                    
                    // Write chunk to target
                    target.write_chunk(chunk);
                    
                    // Log progress
                    rows_migrated += chunk.rows.size();
                    journal.write_chunk_complete(table_name, chunk_id, chunk.rows.size());
                    
                    size_t percent = (rows_migrated * 100) / total_rows;
                    logger.info("Table '" + table_name + "': " + 
                               std::to_string(rows_migrated) + "/" + 
                               std::to_string(total_rows) + " rows (" + 
                               std::to_string(percent) + "%)");
                    
                    success = true;
                    
                } catch (const std::exception& e) {
                    attempt++;
                    logger.warn("Chunk " + std::to_string(chunk_id) + " failed (attempt " + 
                               std::to_string(attempt) + "/" + std::to_string(max_retries) + "): " + e.what());
                    
                    if (attempt < max_retries) {
                        std::this_thread::sleep_for(std::chrono::milliseconds(retry_delay_ms * attempt));
                    }
                }
            }
            
            if (!success) {
                logger.error("Failed to migrate chunk " + std::to_string(chunk_id) + " after " + 
                           std::to_string(max_retries) + " attempts");
                return false;
            }
            
            offset += chunk_size;
            chunk_id++;
        }
        
        logger.info("Table '" + table_name + "' completed: " + std::to_string(rows_migrated) + " rows");
        return true;
    }
};

} // namespace stagi
