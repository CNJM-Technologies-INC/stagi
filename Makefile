CXX = g++
CXXFLAGS = -std=c++17 -O2 -Wall
INCLUDES = -I/usr/include/postgresql -I/usr/include/mysql
TARGET = stagi
SOURCE = stagi.cpp

# Default: dynamic linking with all databases
all: dynamic

# Dynamic linking (requires libraries at runtime)
dynamic: $(SOURCE)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -o $(TARGET) $(SOURCE) -lsqlite3 -lpq -lmysqlclient

# Static SQLite only (portable, no dependencies)
static-sqlite: $(SOURCE)
	$(CXX) $(CXXFLAGS) -static -o $(TARGET) $(SOURCE) -DSQLITE_ONLY -lsqlite3 -lpthread -ldl -lm

# Install to /usr/local/bin
install: $(TARGET)
	install -m 755 $(TARGET) /usr/local/bin/

clean:
	rm -f $(TARGET) *.db migration_* *.log *.jsonl
	rm -rf data/

test: $(TARGET)
	@echo "Running basic test..."
	@./$(TARGET) version
	@./$(TARGET) list-adapters

.PHONY: all dynamic static-sqlite install clean test
