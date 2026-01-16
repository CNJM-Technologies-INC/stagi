# Stagi - Database Migration Engine

Zero-downtime database migration tool supporting PostgreSQL, MySQL, and SQLite.

## Features

- Chunked data migration with progress tracking
- Transaction-based safety with rollback support
- Schema introspection and automatic type mapping
- Verification levels (none, basic, standard, full)
- Recovery journal for resumable migrations
- Configurable chunk sizes and retry logic
- Interactive test data generation wizard
- SQL injection prevention and NULL handling
- Foreign key ordering with topological sort

## Installation

### Windows (MSYS2/MinGW)

Install dependencies using pacman:
```bash
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-sqlite3 mingw-w64-x86_64-postgresql mingw-w64-x86_64-libmariadbclient
```

Build:
```bash
g++ -std=c++17 -O2 -Wall -o stagi.exe stagi.cpp -lsqlite3 -lpq -lmariadb
```

### WSL/Linux (Ubuntu/Debian)

Install dependencies:
```bash
sudo apt update
sudo apt install build-essential libsqlite3-dev libpq-dev libmysqlclient-dev
```

Build:
```bash
g++ -std=c++17 -O2 -Wall -I/usr/include/postgresql -o stagi stagi.cpp -lsqlite3 -lpq -lmysqlclient -lpthread
```

### Using Makefile

```bash
make
```

Install to system:
```bash
sudo make install
```

## Usage

### Migrate Database
```bash
stagi migrate --source <source-uri> --target <target-uri> [options]
```

Options:
- `--chunk-size <n>` - Rows per chunk (default: 10000)
- `--verify <level>` - Verification: none|basic|standard|full
- `--config <file>` - Load from YAML config file

### Generate Test Data

Interactive wizard (recommended):
```bash
stagi --gtd
```

Command-line mode:
```bash
stagi --gtd --target <uri> --table <name> --rows <n> [options]
```

Options:
- `--table <name>` - Table name (default: test_table)
- `--rows <n>` - Number of rows (default: 1000)
- `--batch-size <n>` - Insert batch size (default: 1000)
- `--schema <def>` - Custom schema definition

### Describe Schema
```bash
stagi describe --source <uri> [--format text|json]
```

### Check Migration Status
```bash
stagi status --migration-id <id>
```

### List Adapters
```bash
stagi list-adapters
```

## Connection URIs

```
sqlite://path/to/database.db
postgres://user:password@host:port/database
mysql://user:password@host:port/database
```

## Examples

### Database Migration

PostgreSQL to SQLite:
```bash
stagi migrate --source postgres://postgres:pass@localhost:5432/mydb --target sqlite://./mydb.db
```

MySQL to PostgreSQL with custom chunk size:
```bash
stagi migrate --source mysql://root:pass@localhost:3306/mydb --target postgres://user:pass@localhost:5432/mydb --chunk-size 5000
```

Using config file:
```bash
stagi migrate --config migration.yaml
```

### Schema Inspection

Describe PostgreSQL schema:
```bash
stagi describe --source postgres://postgres:pass@localhost:5432/mydb --format json
```

Export schema to file:
```bash
stagi describe --source sqlite://./app.db --format text
```

### Test Data Generation

Interactive wizard:
```bash
stagi --gtd
```

Generate 100,000 rows:
```bash
stagi --gtd --target sqlite://test.db --table users --rows 100000
```

Custom schema with patterns:
```bash
stagi --gtd --target sqlite://products.db --table products --rows 5000 \
  --schema "id:int:auto,sku:string:pattern:SKU-{i},name:string:pattern:Product {i},price:int:pattern:{i}"
```

## Config File Format

```yaml
source:
  type: postgres
  connection: postgres:password@localhost:5432/source_db

target:
  type: sqlite
  connection: ./target.db

chunk_size: 10000
verification_level: standard
max_retries: 3
retry_delay_ms: 1000
```

## Migration Stages

1. **Preflight** - Validate connections and permissions
2. **Snapshot** - Create consistent read snapshot with isolation level
3. **Prepare** - Initialize target transaction
4. **Schema** - Migrate tables, indexes, and foreign keys in correct order
5. **Data** - Chunked data transfer with progress tracking
6. **Verify** - Data validation (row counts, checksums, deep validation)
7. **Commit** - Atomic cutover
8. **Cleanup** - Close connections and finalize logs

## Output Files

- `migration_<id>.log` - Human-readable operational log
- `migration_<id>_recovery.jsonl` - Machine-readable recovery journal
- `data/schemas/*.txt` - Schema exports (text format)
- `data/schemas/*.json` - Schema exports (JSON format)

## Security Features

- SQL injection prevention with identifier quoting
- NULL vs empty string preservation
- Foreign key ordering with topological sort
- Transaction isolation (SERIALIZABLE/REPEATABLE READ)
- Memory monitoring with adaptive chunk sizing
- Connection reliability with timeouts and retries

## Requirements

### Build Dependencies
- C++17 compiler (GCC 7+, Clang 5+, MSVC 2017+)
- libpq (PostgreSQL client library)
- libsqlite3 (SQLite library)
- libmysqlclient or libmariadb (MySQL client library)

### Runtime
- Source database (read-only access)
- Target database (write access)
- Sufficient disk space for logs and recovery journals

## Troubleshooting

### Windows Build Issues

Missing libraries:
```bash
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-sqlite3 mingw-w64-x86_64-postgresql mingw-w64-x86_64-libmariadbclient
```

### Linux Build Issues

Missing headers:
```bash
sudo apt install build-essential libsqlite3-dev libpq-dev libmysqlclient-dev
```

### Connection Issues

PostgreSQL connection timeout:
```bash
# Check PostgreSQL is running
sudo systemctl status postgresql

# Test connection
psql -U postgres -h localhost
```

MySQL connection refused:
```bash
# Check MySQL is running
sudo systemctl status mysql

# Test connection
mysql -u root -p
```

## License

MIT
