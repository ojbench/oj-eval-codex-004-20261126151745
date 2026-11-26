# Implementation notes

The C++17 executable implements account management, nested login sessions,
book inventory, financial queries, and human-readable reports.

Account, book, and cumulative finance records are stored in three binary files.
A fourth file holds the audit trail, with passwords redacted. Updates are
flushed immediately. Startup reconstructs search indexes by scanning records;
the records themselves are not retained in memory. Book selections use stable
record offsets, so an ISBN change also applies to selections in older sessions.

Indexes map user IDs and ISBNs to record offsets. Secondary indexes map names,
authors, and individual keywords to sets of record offsets. Commands validate
all arguments and preconditions before changing records. Finance queries read
at most two cumulative records. Queries return books in ISBN order.

The database uses native binary layouts and is intended for repeated runs of
the same executable on the same platform. It does not provide multi-process
concurrency or recovery from interruption during a multi-file update.

Build and test:

```sh
cmake -S . -B build
cmake --build build
python3 tests/test_store.py build/code /workspace/data/004/1075
```

The deterministic tests check expected output and persistence. Public inputs
are smoke tests only, because reference outputs are not supplied.
