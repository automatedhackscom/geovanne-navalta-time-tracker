#pragma once
/*
 * Linux test-harness ABI shim ONLY.
 * Used exclusively when compiling tests/core.cpp on Linux hosts that have
 * libsqlite3.so.0 installed without the sqlite3 development header package.
 * On Windows MSYS2 UCRT64, the real official <sqlite3.h> is used instead.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sqlite3 sqlite3;
typedef struct sqlite3_stmt sqlite3_stmt;
typedef struct sqlite3_backup sqlite3_backup;
typedef int64_t sqlite3_int64;
typedef void (*sqlite3_destructor_type)(void*);

#define SQLITE_OK          0
#define SQLITE_ROW         100
#define SQLITE_DONE        101
#define SQLITE_OPEN_READONLY   0x00000001
#define SQLITE_OPEN_READWRITE  0x00000002
#define SQLITE_OPEN_CREATE     0x00000004
#define SQLITE_TRANSIENT   ((sqlite3_destructor_type)-1)

int sqlite3_open(const char* filename, sqlite3** ppDb);
int sqlite3_open_v2(const char* filename, sqlite3** ppDb, int flags, const char* zVfs);
int sqlite3_close(sqlite3* db);
int sqlite3_busy_timeout(sqlite3* db, int ms);
const char* sqlite3_errmsg(sqlite3* db);
int sqlite3_exec(sqlite3* db, const char* sql, int (*cb)(void*,int,char**,char**), void* arg, char** errmsg);
void sqlite3_free(void* p);
int sqlite3_prepare_v2(sqlite3* db, const char* zSql, int nByte, sqlite3_stmt** ppStmt, const char** pzTail);
int sqlite3_bind_parameter_count(sqlite3_stmt* pStmt);
int sqlite3_bind_text(sqlite3_stmt* pStmt, int idx, const char* val, int n, sqlite3_destructor_type dtor);
int sqlite3_step(sqlite3_stmt* pStmt);
int sqlite3_column_count(sqlite3_stmt* pStmt);
const unsigned char* sqlite3_column_text(sqlite3_stmt* pStmt, int iCol);
int sqlite3_finalize(sqlite3_stmt* pStmt);
sqlite3_int64 sqlite3_last_insert_rowid(sqlite3* db);
int sqlite3_changes(sqlite3* db);

sqlite3_backup* sqlite3_backup_init(sqlite3* pDest, const char* zDestName, sqlite3* pSource, const char* zSourceName);
int sqlite3_backup_step(sqlite3_backup* p, int nPage);
int sqlite3_backup_finish(sqlite3_backup* p);

#ifdef __cplusplus
}
#endif
