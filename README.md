# mirorm-sqlite

Official **CGO-powered embedded SQLite 3** driver for [MirORM](https://github.com/FireGuo1145/mirorm).

Compiles the official SQLite 3 amalgamation (`csrc/sqlite3.c`) and C bridge (`csrc/mirorm_sqlite_bridge.c`) automatically during `ccb build` / `ccb run` / `ccb test` and links them directly into your Mirelia executable — zero subprocesses, real in-process `sqlite3*` ACID transactions, and `:memory:` support.

## Usage

```mirs
import { Orm } from "github.com/FireGuo1145/mirorm/mirorm";
import { Sqlite } from "github.com/FireGuo1145/mirorm-sqlite/sqlite";

fn main() -> i64 {
    let (drv, err) = Sqlite.open("/tmp/app.db"); // or Sqlite.memory()
    if err.is_err() { return 1; }
    var orm = Orm.open(drv);
    // Use orm.migrate(...), orm.repo(...), orm.table(...), orm.begin()!
    return 0;
}
```

## Build & Test via CCB

```bash
ccb build
ccb run
ccb test
```
