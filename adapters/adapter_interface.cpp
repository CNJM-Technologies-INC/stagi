// Database adapter interface - all databases must implement this

namespace stagi {

class DatabaseAdapter {
public:
    virtual ~DatabaseAdapter() = default;
    
    // Connection management
    virtual void connect() = 0;
    virtual void disconnect() = 0;
    virtual bool is_connected() = 0;
    
    // Schema operations
    virtual Schema introspect_schema() = 0;
    virtual void create_table(const Table& table) = 0;
    virtual void create_index(const std::string& table_name, const Index& index) = 0;
    
    // Data operations
    virtual size_t get_row_count(const std::string& table_name) = 0;
    virtual DataChunk read_chunk(const std::string& table_name, size_t offset, size_t limit) = 0;
    virtual void write_chunk(const DataChunk& chunk) = 0;
    
    // Transaction control
    virtual void begin_transaction() = 0;
    virtual void commit() = 0;
    virtual void rollback() = 0;
    virtual void create_savepoint(const std::string& name) = 0;
    virtual void rollback_to_savepoint(const std::string& name) = 0;
    
    // SQL execution (for setting isolation levels, etc.)
    virtual void execute(const std::string& sql) = 0;
    
    // Verification
    virtual std::string compute_checksum(const std::string& table_name) = 0;
    
    // Capabilities
    virtual Capabilities get_capabilities() = 0;
    
    // Type mapping
    virtual std::string map_type(const std::string& source_type) = 0;
    
    // Identifier quoting (for SQL injection prevention)
    virtual std::string quote_identifier(const std::string& name) = 0;
};

// Adapter factory
class AdapterFactory {
private:
    static std::map<std::string, std::function<std::unique_ptr<DatabaseAdapter>(const std::string&)>>& get_registry() {
        static std::map<std::string, std::function<std::unique_ptr<DatabaseAdapter>(const std::string&)>> registry;
        return registry;
    }
    
public:
    static void register_adapter(const std::string& type, 
                                 std::function<std::unique_ptr<DatabaseAdapter>(const std::string&)> factory) {
        get_registry()[type] = factory;
    }
    
    static std::unique_ptr<DatabaseAdapter> create(const std::string& type, const std::string& connection_string) {
        auto& registry = get_registry();
        auto it = registry.find(type);
        if (it == registry.end()) {
            throw std::runtime_error("Unknown database type: " + type);
        }
        return it->second(connection_string);
    }
    
    static std::vector<std::string> get_supported_types() {
        std::vector<std::string> types;
        for (const auto& [type, _] : get_registry()) {
            types.push_back(type);
        }
        return types;
    }
};

} // namespace stagi
