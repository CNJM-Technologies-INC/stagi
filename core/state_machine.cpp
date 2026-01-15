// State machine for migration stages

namespace stagi {

class StateMachine {
private:
    MigrationStage current_stage;
    std::mutex state_mutex;
    
public:
    StateMachine() : current_stage(MigrationStage::PREFLIGHT) {}
    
    MigrationStage get_current_stage() {
        std::lock_guard<std::mutex> lock(state_mutex);
        return current_stage;
    }
    
    bool transition_to(MigrationStage next_stage) {
        std::lock_guard<std::mutex> lock(state_mutex);
        
        if (!is_valid_transition(current_stage, next_stage)) {
            return false;
        }
        
        current_stage = next_stage;
        return true;
    }
    
    void set_failed() {
        std::lock_guard<std::mutex> lock(state_mutex);
        current_stage = MigrationStage::FAILED;
    }
    
private:
    bool is_valid_transition(MigrationStage from, MigrationStage to) {
        // Define valid state transitions
        static const std::map<MigrationStage, std::vector<MigrationStage>> valid_transitions = {
            {MigrationStage::PREFLIGHT, {MigrationStage::SNAPSHOT, MigrationStage::FAILED}},
            {MigrationStage::SNAPSHOT, {MigrationStage::PREPARE, MigrationStage::FAILED}},
            {MigrationStage::PREPARE, {MigrationStage::SCHEMA, MigrationStage::FAILED}},
            {MigrationStage::SCHEMA, {MigrationStage::DATA, MigrationStage::FAILED}},
            {MigrationStage::DATA, {MigrationStage::VERIFY, MigrationStage::FAILED}},
            {MigrationStage::VERIFY, {MigrationStage::COMMIT, MigrationStage::FAILED}},
            {MigrationStage::COMMIT, {MigrationStage::CLEANUP, MigrationStage::FAILED}},
            {MigrationStage::CLEANUP, {MigrationStage::COMPLETE}},
            {MigrationStage::COMPLETE, {}},
            {MigrationStage::FAILED, {}}
        };
        
        auto it = valid_transitions.find(from);
        if (it == valid_transitions.end()) return false;
        
        return std::find(it->second.begin(), it->second.end(), to) != it->second.end();
    }
};

} // namespace stagi
