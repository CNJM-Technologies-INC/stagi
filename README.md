# Stagi - Database Migration Engine

Zero-downtime database migration tool supporting PostgreSQL, MySQL, and SQLite.

## Features

- Chunked data migration with progress tracking
- Transaction-based safety with rollback support
- Schema introspection and automatic type mapping
- Verification levels (none, basic, standard, full)
- Recovery journal for resumable migrations
- Configurable chunk sizes and retry logic

## Build

### Linux/WSL
```bash
g++ -std=c++17 -O2 -Wall -I/usr/include/postgresql -o stagi stagi.cpp -lsqlite3 -lpq -lmysqlclient -lpthread
```

### Windows (MinGW)
```bash
g++ -std=c++17 -O2 -Wall -o stagi stagi.cpp -lsqlite3 -lpq -lmariadb
```

Or use the Makefile:
```bash
make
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

```bash
# PostgreSQL to SQLite
stagi migrate --source postgres://postgres:pass@localhost:5432/mydb --target sqlite://./mydb.db

# MySQL to PostgreSQL with custom chunk size
stagi migrate --source mysql://root:pass@localhost:3306/mydb --target postgres://user:pass@localhost:5432/mydb --chunk-size 5000

# Describe PostgreSQL schema
stagi describe --source postgres://postgres:pass@localhost:5432/mydb --format json

# Use config file
stagi migrate --config migration.yaml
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

1. **Preflight** - Validate connections
2. **Snapshot** - Create source snapshot
3. **Prepare** - Initialize target
4. **Schema** - Migrate tables and indexes
5. **Data** - Chunked data transfer
6. **Verify** - Data validation
7. **Commit** - Finalize migration
8. **Cleanup** - Close connections

## Output Files

- `migration_<id>.log` - Human-readable log
- `migration_<id>_recovery.jsonl` - Machine-readable journal
- `data/schemas/*.txt` - Schema exports

## Requirements

- C++17 compiler
- libpq (PostgreSQL)
- libsqlite3 (SQLite)
- libmysqlclient or libmariadb (MySQL)

## License

MIT
