// STAGI - Database Migration Engine
// Unity Build - All components included here

// Fix for GCC 15+ compatibility issues on Windows - MUST be before any includes
#if defined(__MINGW32__) || defined(__MINGW64__)
    #include <stdlib.h>
    
    // Prevent C++ stdlib from trying to use missing MinGW functions
    #define _GLIBCXX_HAVE_AT_QUICK_EXIT 0
    #define _GLIBCXX_HAVE_QUICK_EXIT 0
    #define _GLIBCXX_HAVE_TIMESPEC_GET 0
    
    // Provide stub implementations
    extern "C" {
        inline int at_quick_exit(void (*)(void)) { return 0; }
        inline void quick_exit(int status) { exit(status); }
        
        struct timespec;
        inline int timespec_get(struct timespec*, int) { return 0; }
    }
#endif

#define STAGI_VERSION "1.0.0"

#include <iostream>
#include <string>
#include <vector>
#include <memory>
#include <map>
#include <fstream>
#include <sstream>
#include <chrono>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <functional>
#include <optional>
#include <variant>
#include <algorithm>
#include <iomanip>
#include <ctime>
#include <random>

#ifdef _WIN32
    #include <direct.h>
    #define mkdir(path, mode) _mkdir(path)
#else
    #include <sys/stat.h>
    #include <sys/types.h>
#endif

// Include all component implementations
#include "core/types.cpp"
#include "core/logger.cpp"
#include "core/recovery_journal.cpp"
#include "core/state_machine.cpp"
#include "adapters/adapter_interface.cpp"
#include "adapters/sqlite_adapter.cpp"
#include "adapters/postgres_adapter.cpp"
#include "adapters/mysql_adapter.cpp"
#include "executor/chunk_processor.cpp"
#include "executor/verification.cpp"
#include "executor/migration_executor.cpp"
#include "core/engine.cpp"
#include "cli/config_parser.cpp"
#include "cli/utility_commands.cpp"
#include "cli/interactive_gtd.cpp"
#include "cli/cli.cpp"

int main(int argc, char* argv[]) {
    try {
        stagi::CLI cli;
        return cli.run(argc, argv);
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
}
