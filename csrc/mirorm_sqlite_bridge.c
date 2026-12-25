// csrc/mirorm_sqlite_bridge.c
// Thin C ABI bridge between Mirelia's MirORM Driver vtable and embedded SQLite 3 (sqlite3.c)

#include "sqlite3.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} JsonBuf;

static int jb_grow(JsonBuf *b, size_t need) {
    if (b->len + need + 1 <= b->cap) return 1;
    size_t ncap = b->cap ? b->cap * 2 : 512;
    while (ncap < b->len + need + 1) ncap *= 2;
    char *nd = (char *)realloc(b->data, ncap);
    if (!nd) return 0;
    b->data = nd;
    b->cap = ncap;
    return 1;
}

static void jb_append(JsonBuf *b, const char *s, size_t n) {
    if (!jb_grow(b, n)) return;
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void jb_append_cstr(JsonBuf *b, const char *s) {
    jb_append(b, s, strlen(s));
}

static void jb_append_json_str(JsonBuf *b, const unsigned char *s, int n) {
    jb_append(b, "\"", 1);
    for (int i = 0; i < n; i++) {
        unsigned char c = s[i];
        if (c == '"')       jb_append(b, "\\\"", 2);
        else if (c == '\\') jb_append(b, "\\\\", 2);
        else if (c == '\n') jb_append(b, "\\n", 2);
        else if (c == '\r') jb_append(b, "\\r", 2);
        else if (c == '\t') jb_append(b, "\\t", 2);
        else {
            char ch = (char)c;
            jb_append(b, &ch, 1);
        }
    }
    jb_append(b, "\"", 1);
}

int64_t mir_sqlite_open(int64_t path_cstr) {
    sqlite3 *db = NULL;
    int rc = sqlite3_open((const char *)(uintptr_t)path_cstr, &db);
    if (rc != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return 0;
    }
    sqlite3_exec(db, "PRAGMA foreign_keys = ON;", NULL, NULL, NULL);
    return (int64_t)(uintptr_t)db;
}

int64_t mir_sqlite_close(int64_t handle) {
    if (handle == 0) return 0;
    sqlite3_close((sqlite3 *)(uintptr_t)handle);
    return 0;
}

int64_t mir_sqlite_exec(int64_t req_ptr) {
    if (req_ptr == 0) return -1;
    int64_t *req = (int64_t *)(uintptr_t)req_ptr;
    int64_t handle = req[0];
    int64_t sql_cstr = req[1];
    if (handle == 0 || sql_cstr == 0) return -1;
    char *errmsg = NULL;
    int rc = sqlite3_exec((sqlite3 *)(uintptr_t)handle, (const char *)(uintptr_t)sql_cstr, NULL, NULL, &errmsg);
    if (errmsg) sqlite3_free(errmsg);
    return (rc == SQLITE_OK) ? 0 : (int64_t)rc;
}

int64_t mir_sqlite_last_id(int64_t handle) {
    if (handle == 0) return 0;
    return (int64_t)sqlite3_last_insert_rowid((sqlite3 *)(uintptr_t)handle);
}

int64_t mir_sqlite_free(int64_t ptr) {
    if (ptr != 0) free((void *)(uintptr_t)ptr);
    return 0;
}

int64_t mir_sqlite_query_json(int64_t req_ptr) {
    if (req_ptr == 0) return 0;
    int64_t *req = (int64_t *)(uintptr_t)req_ptr;
    int64_t handle = req[0];
    int64_t sql_cstr = req[1];
    int64_t sql_len = req[2];
    if (handle == 0 || sql_cstr == 0) return 0;
    sqlite3 *db = (sqlite3 *)(uintptr_t)handle;
    sqlite3_stmt *stmt = NULL;
    int rc = sqlite3_prepare_v2(db, (const char *)(uintptr_t)sql_cstr, (int)sql_len, &stmt, NULL);
    if (rc != SQLITE_OK || !stmt) {
        return 0;
    }

    JsonBuf jb = { NULL, 0, 0 };
    jb_append(&jb, "[", 1);

    int col_count = sqlite3_column_count(stmt);
    int row_idx = 0;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        if (row_idx > 0) jb_append(&jb, ",", 1);
        jb_append(&jb, "{", 1);
        for (int c = 0; c < col_count; c++) {
            if (c > 0) jb_append(&jb, ",", 1);
            const char *cname = sqlite3_column_name(stmt, c);
            if (!cname) cname = "";
            jb_append_json_str(&jb, (const unsigned char *)cname, (int)strlen(cname));
            jb_append(&jb, ":", 1);

            int t = sqlite3_column_type(stmt, c);
            if (t == SQLITE_NULL) {
                jb_append(&jb, "null", 4);
            } else if (t == SQLITE_INTEGER) {
                char num[32];
                int n = snprintf(num, sizeof(num), "%lld", (long long)sqlite3_column_int64(stmt, c));
                jb_append(&jb, num, (size_t)n);
            } else if (t == SQLITE_FLOAT) {
                char num[64];
                int n = snprintf(num, sizeof(num), "%lld", (long long)sqlite3_column_int64(stmt, c));
                jb_append(&jb, num, (size_t)n);
            } else {
                const unsigned char *txt = sqlite3_column_text(stmt, c);
                int bytes = sqlite3_column_bytes(stmt, c);
                if (!txt) { txt = (const unsigned char *)""; bytes = 0; }
                jb_append_json_str(&jb, txt, bytes);
            }
        }
        jb_append(&jb, "}", 1);
        row_idx++;
    }

    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        free(jb.data);
        return 0;
    }

    jb_append(&jb, "]", 1);
    req[3] = (int64_t)jb.len;
    return (int64_t)(uintptr_t)jb.data;
}
