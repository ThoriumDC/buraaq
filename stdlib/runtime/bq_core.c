/* Portable Buraaq runtime core: text, lists, maps, panic, tasks, mutexes,
 * channels. Host builds use malloc and the platform thread API. Chip builds
 * define BQ_MCU and supply bq_sys_write, bq_sys_alloc and bq_sys_halt. */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef BQ_MCU
void bq_sys_write(const char *s, uint32_t n);
void *bq_sys_alloc(uint32_t n);
void bq_sys_halt(int32_t code);
#elif defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <pthread.h>
#endif

typedef struct {
    void *data;
    int32_t len;
    int32_t cap;
    int32_t elem;
    int32_t kind; /* 0 plain, 1 text, 2 list, 3 map */
} BqList;

/* Shared heap objects. A pointer that was never registered is left alone, so
 * string literals and foreign buffers stay valid. refs hits zero, the object
 * is released. */
enum { BQ_TEXT = 1, BQ_LIST = 2, BQ_MAP = 3 };

typedef struct {
    void *p;
    uint32_t refs;
    int32_t kind;
} BqShare;

static BqShare *bq_tab;
static uint32_t bq_tab_cap;
static uint32_t bq_tab_len;

#if !defined(BQ_MCU) && defined(_WIN32)
static CRITICAL_SECTION bq_share_mu;
static INIT_ONCE bq_share_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK bq_share_init(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once; (void)param; (void)ctx;
    InitializeCriticalSection(&bq_share_mu);
    return TRUE;
}
static void bq_share_lock(void) {
    InitOnceExecuteOnce(&bq_share_once, bq_share_init, NULL, NULL);
    EnterCriticalSection(&bq_share_mu);
}
static void bq_share_unlock(void) { LeaveCriticalSection(&bq_share_mu); }
#elif !defined(BQ_MCU)
static pthread_mutex_t bq_share_mu = PTHREAD_MUTEX_INITIALIZER;
static void bq_share_lock(void) { pthread_mutex_lock(&bq_share_mu); }
static void bq_share_unlock(void) { pthread_mutex_unlock(&bq_share_mu); }
#else
static void bq_share_lock(void) {}
static void bq_share_unlock(void) {}
#endif

static void *bq_alloc(uint32_t n) {
#ifdef BQ_MCU
    void *p = bq_sys_alloc(n);
#else
    void *p = calloc(1, n ? n : 1);
#endif
    if (!p) {
        const char *msg = "out of memory\n";
#ifdef BQ_MCU
        bq_sys_write(msg, 14);
        bq_sys_halt(101);
#else
        fputs(msg, stderr);
        exit(101);
#endif
    }
    return p;
}

static uint32_t bq_len(const char *s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (s[n]) n++;
    return n;
}

void *bq_sys_alloc_result(int32_t n) { return bq_alloc((uint32_t)n); }
/* Host name used by older generated IR. */

static uint32_t bq_ptr_hash(void *p) {
    uintptr_t x = (uintptr_t)p;
    x ^= x >> 16;
    return (uint32_t)x;
}

static void bq_tab_grow(void) {
    uint32_t cap = bq_tab_cap ? bq_tab_cap * 2 : 64;
    BqShare *next = (BqShare *)calloc(cap, sizeof(BqShare));
    if (!next) {
        const char *msg = "out of memory\n";
#ifdef BQ_MCU
        bq_sys_write(msg, 14);
        bq_sys_halt(101);
#else
        fputs(msg, stderr);
        exit(101);
#endif
    }
    for (uint32_t i = 0; i < bq_tab_cap; i++) {
        if (!bq_tab[i].p || bq_tab[i].p == (void *)(uintptr_t)1) continue;
        uint32_t h = bq_ptr_hash(bq_tab[i].p) & (cap - 1);
        while (next[h].p) h = (h + 1) & (cap - 1);
        next[h] = bq_tab[i];
    }
    free(bq_tab);
    bq_tab = next;
    bq_tab_cap = cap;
}

static void *const bq_tomb = (void *)(uintptr_t)1;

static BqShare *bq_slot(void *p, int create) {
    if (!p || p == bq_tomb) return NULL;
    if (bq_tab_cap == 0 || (create && (bq_tab_len + 1) * 2 >= bq_tab_cap)) bq_tab_grow();
    if (bq_tab_cap == 0) return NULL;
    uint32_t mask = bq_tab_cap - 1;
    uint32_t h = bq_ptr_hash(p) & mask;
    BqShare *dead = NULL;
    for (;;) {
        if (bq_tab[h].p == p) return &bq_tab[h];
        if (bq_tab[h].p == bq_tomb && !dead) dead = &bq_tab[h];
        if (!bq_tab[h].p) {
            if (!create) return NULL;
            BqShare *slot = dead ? dead : &bq_tab[h];
            slot->p = p;
            slot->refs = 0;
            slot->kind = 0;
            bq_tab_len++;
            return slot;
        }
        h = (h + 1) & mask;
    }
}

void bq_share(void *p, int32_t kind) {
    if (!p) return;
    bq_share_lock();
    BqShare *s = bq_slot(p, 1);
    if (s && s->refs == 0) {
        s->refs = 1;
        s->kind = kind;
    }
    bq_share_unlock();
}

void bq_retain(void *p) {
    if (!p) return;
    bq_share_lock();
    BqShare *s = bq_slot(p, 0);
    if (s) s->refs++;
    bq_share_unlock();
}

static void bq_release_locked(void *p);

void bq_release(void *p) {
    if (!p) return;
    bq_share_lock();
    bq_release_locked(p);
    bq_share_unlock();
}

void bq_list_kind(void *list, int32_t kind) {
    BqList *l = (BqList *)list;
    if (l) l->kind = kind;
}

void bq_map_kind(void *map, int32_t kind);

void bq_panic(const char *msg, const char *file, int32_t line) {
    char buf[512];
    int n = snprintf(buf, sizeof buf, "panic: %s\n  at %s:%d\n", msg ? msg : "", file ? file : "", (int)line);
    if (n < 0) n = 0;
#ifdef BQ_MCU
    bq_sys_write(buf, (uint32_t)n);
    bq_sys_halt(101);
#else
    fputs(buf, stderr);
    exit(101);
#endif
}

void bq_write(const char *s, int32_t err) {
    if (!s) s = "";
#ifdef BQ_MCU
    (void)err;
    bq_sys_write(s, bq_len(s));
#else
    fputs(s, err ? stderr : stdout);
#endif
}

char *bq_list_join(void *list, const char *sep) {
    BqList *l = (BqList *)list;
    if (!sep) sep = "";
    if (!l || l->len <= 0 || !l->data) {
        char *empty = (char *)bq_alloc(1);
        empty[0] = 0;
        return empty;
    }
    uint32_t sl = bq_len(sep);
    uint64_t total = 0;
    char **items = (char **)l->data;
    for (int32_t i = 0; i < l->len; i++) {
        total += bq_len(items[i]);
        if (i + 1 < l->len) total += sl;
    }
    if (total > 0x7ffffffeull) bq_panic("joined text is too large", "bq_core", 0);
    char *out = (char *)bq_alloc((uint32_t)total + 1);
    uint32_t off = 0;
    for (int32_t i = 0; i < l->len; i++) {
        if (i > 0 && sl > 0) {
            memcpy(out + off, sep, sl);
            off += sl;
        }
        uint32_t n = bq_len(items[i]);
        if (n > 0) memcpy(out + off, items[i], n);
        off += n;
    }
    out[off] = 0;
    bq_share(out, BQ_TEXT);
    return out;
}

char *bq_concat(const char *a, const char *b) {
    uint32_t la = bq_len(a), lb = bq_len(b);
    char *out = (char *)bq_alloc(la + lb + 1);
    if (a) memcpy(out, a, la);
    if (b) memcpy(out + la, b, lb);
    out[la + lb] = 0;
    bq_share(out, BQ_TEXT);
    return out;
}

int32_t bq_text_len(const char *s) { return (int32_t)bq_len(s); }

int32_t bq_text_eq(const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    return strcmp(a, b) == 0;
}

int32_t bq_text_cmp(const char *a, const char *b) {
    if (!a) a = "";
    if (!b) b = "";
    return strcmp(a, b);
}

int32_t bq_text_byte(const char *s, int32_t i) {
    uint32_t n = bq_len(s);
    if (!s || i < 0 || (uint32_t)i >= n) return -1;
    return (unsigned char)s[i];
}

char *bq_text_slice(const char *s, int32_t start, int32_t end) {
    int32_t n = (int32_t)bq_len(s);
    if (start < 0) start = 0;
    if (end > n) end = n;
    if (end < start) end = start;
    int32_t len = end - start;
    char *out = (char *)bq_alloc((uint32_t)len + 1);
    if (s) memcpy(out, s + start, (size_t)len);
    out[len] = 0;
    bq_share(out, BQ_TEXT);
    return out;
}

char *bq_from_i64(int64_t v) {
    char buf[32];
    snprintf(buf, sizeof buf, "%lld", (long long)v);
    return bq_concat(buf, "");
}

char *bq_from_u64(uint64_t v) {
    char buf[32];
    snprintf(buf, sizeof buf, "%llu", (unsigned long long)v);
    return bq_concat(buf, "");
}

char *bq_from_f64(double v) {
    char buf[64];
    snprintf(buf, sizeof buf, "%g", v);
    return bq_concat(buf, "");
}

char *bq_from_bool(int32_t v) { return bq_concat(v ? "true" : "false", ""); }

char *bq_char_text(int32_t cp) {
    char buf[5];
    int n = 0;
    if (cp < 0) cp = 0;
    if (cp < 0x80) {
        buf[n++] = (char)cp;
    } else if (cp < 0x800) {
        buf[n++] = (char)(0xC0 | (cp >> 6));
        buf[n++] = (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        buf[n++] = (char)(0xE0 | (cp >> 12));
        buf[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buf[n++] = (char)(0x80 | (cp & 0x3F));
    } else {
        buf[n++] = (char)(0xF0 | (cp >> 18));
        buf[n++] = (char)(0x80 | ((cp >> 12) & 0x3F));
        buf[n++] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buf[n++] = (char)(0x80 | (cp & 0x3F));
    }
    buf[n] = 0;
    return bq_concat(buf, "");
}

/* List[byte] is a pointer to BqList. */
char *bq_text_from(void *list, int32_t lo, int32_t hi) {
    BqList *l = (BqList *)list;
    if (!l) return bq_concat("", "");
    if (lo < 0) lo = 0;
    if (hi > l->len) hi = l->len;
    if (hi < lo) hi = lo;
    int32_t n = hi - lo;
    char *out = (char *)bq_alloc((uint32_t)n + 1);
    const uint8_t *src = (const uint8_t *)l->data;
    for (int32_t i = 0; i < n; i++) out[i] = (char)src[lo + i];
    out[n] = 0;
    bq_share(out, BQ_TEXT);
    return out;
}

void *bq_list_new(int32_t elem) {
    BqList *l = (BqList *)bq_alloc(sizeof(BqList));
    l->elem = elem > 0 ? elem : 1;
    bq_share(l, BQ_LIST);
    return l;
}

void bq_list_push(void *list, const void *elem) {
    BqList *l = (BqList *)list;
    if (l->len == l->cap) {
        int32_t cap = l->cap ? l->cap * 2 : 4;
        void *data = bq_alloc((uint32_t)cap * (uint32_t)l->elem);
        if (l->data) memcpy(data, l->data, (size_t)l->len * (size_t)l->elem);
        /* Keep the old buffer. Element pointers from bq_list_at may still be live. */
        l->data = data;
        l->cap = cap;
    }
    memcpy((char *)l->data + (size_t)l->len * (size_t)l->elem, elem, (size_t)l->elem);
    if (l->kind == BQ_TEXT || l->kind == BQ_LIST || l->kind == BQ_MAP) {
        void *held = NULL;
        memcpy(&held, elem, sizeof held);
        bq_retain(held);
    }
    l->len++;
}

void *bq_list_at(void *list, int32_t i, const char *file, int32_t line) {
    BqList *l = (BqList *)list;
    if (!l || i < 0 || i >= l->len) bq_panic("index out of range", file, line);
    return (char *)l->data + (size_t)i * (size_t)l->elem;
}

int32_t bq_list_len(void *list) {
    BqList *l = (BqList *)list;
    return l ? l->len : 0;
}

static void bq_drop_slot(int32_t kind, void *slot) {
    if (kind != BQ_TEXT && kind != BQ_LIST && kind != BQ_MAP) return;
    void *held = NULL;
    memcpy(&held, slot, sizeof held);
    bq_release(held);
}

void bq_list_clear(void *list) {
    BqList *l = (BqList *)list;
    if (!l) return;
    if (l->kind == BQ_TEXT || l->kind == BQ_LIST || l->kind == BQ_MAP) {
        for (int32_t i = 0; i < l->len; i++) {
            bq_drop_slot(l->kind, (char *)l->data + (size_t)i * (size_t)l->elem);
        }
    }
    l->len = 0;
}

void bq_list_trunc(void *list, int32_t n) {
    BqList *l = (BqList *)list;
    if (!l) return;
    if (n < 0) n = 0;
    if (n < l->len && (l->kind == BQ_TEXT || l->kind == BQ_LIST || l->kind == BQ_MAP)) {
        for (int32_t i = n; i < l->len; i++) {
            bq_drop_slot(l->kind, (char *)l->data + (size_t)i * (size_t)l->elem);
        }
    }
    if (n < l->len) l->len = n;
}

void bq_list_set(void *list, int32_t i, const void *elem, const char *file, int32_t line) {
    void *slot = bq_list_at(list, i, file, line);
    BqList *l = (BqList *)list;
    if (l->kind == BQ_TEXT || l->kind == BQ_LIST || l->kind == BQ_MAP) {
        void *next = NULL;
        memcpy(&next, elem, sizeof next);
        bq_retain(next);
        bq_drop_slot(l->kind, slot);
    }
    memcpy(slot, elem, (size_t)l->elem);
}

/* Maps: open addressing. key_kind 0 = text, 1 = integer. */
typedef struct {
    int32_t key_kind;
    int32_t val_size;
    int32_t len;
    int32_t cap;
    int32_t val_kind; /* 0 plain, 1 text, 2 list, 3 map */
    uint8_t *state; /* 0 empty, 1 used */
    void *keys;
    void *vals;
} BqMap;

void bq_map_kind(void *map, int32_t kind) {
    BqMap *m = (BqMap *)map;
    if (m) m->val_kind = kind;
}

void *bq_map_new(int32_t key_kind, int32_t val_size) {
    BqMap *m = (BqMap *)bq_alloc(sizeof(BqMap));
    m->key_kind = key_kind;
    m->val_size = val_size > 0 ? val_size : 1;
    bq_share(m, BQ_MAP);
    return m;
}

static uint32_t hash_text(const char *s) {
    uint32_t h = 2166136261u;
    if (!s) return h;
    while (*s) {
        h ^= (unsigned char)*s++;
        h *= 16777619u;
    }
    return h;
}

static uint32_t hash_int(int64_t k) {
    uint64_t x = (uint64_t)k;
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    return (uint32_t)x;
}

static void map_grow(BqMap *m) {
    int32_t cap = m->cap ? m->cap * 2 : 8;
    int32_t ksz = m->key_kind == 0 ? (int32_t)sizeof(char *) : 8;
    uint8_t *state = (uint8_t *)bq_alloc((uint32_t)cap);
    void *keys = bq_alloc((uint32_t)cap * (uint32_t)ksz);
    void *vals = bq_alloc((uint32_t)cap * (uint32_t)m->val_size);
    uint8_t *os = m->state;
    void *ok = m->keys;
    void *ov = m->vals;
    int32_t oc = m->cap;
    m->state = state;
    m->keys = keys;
    m->vals = vals;
    m->cap = cap;
    m->len = 0;
    for (int32_t i = 0; i < oc; i++) {
        if (!os[i]) continue;
        if (m->key_kind == 0) {
            const char *key = ((char **)ok)[i];
            /* reinsert below via set helpers would recurse; inline */
            uint32_t h = hash_text(key) & (uint32_t)(cap - 1);
            while (state[h]) h = (h + 1) & (uint32_t)(cap - 1);
            state[h] = 1;
            ((char **)keys)[h] = (char *)key;
            memcpy((char *)vals + (size_t)h * (size_t)m->val_size, (char *)ov + (size_t)i * (size_t)m->val_size, (size_t)m->val_size);
        } else {
            int64_t key = ((int64_t *)ok)[i];
            uint32_t h = hash_int(key) & (uint32_t)(cap - 1);
            while (state[h]) h = (h + 1) & (uint32_t)(cap - 1);
            state[h] = 1;
            ((int64_t *)keys)[h] = key;
            memcpy((char *)vals + (size_t)h * (size_t)m->val_size, (char *)ov + (size_t)i * (size_t)m->val_size, (size_t)m->val_size);
        }
        m->len++;
    }
    /* Keep the old tables. A map place can still point into the previous values. */
}

static int32_t map_slot_text(BqMap *m, const char *key, int create) {
    if (!key) key = "";
    if (m->cap == 0 || m->len * 2 >= m->cap) {
        if (!create && m->cap == 0) return -1;
        map_grow(m);
    }
    uint32_t mask = (uint32_t)m->cap - 1;
    uint32_t h = hash_text(key) & mask;
    for (;;) {
        if (!m->state[h]) {
            if (!create) return -1;
            m->state[h] = 1;
            ((char **)m->keys)[h] = bq_concat(key, "");
            m->len++;
            return (int32_t)h;
        }
        if (strcmp(((char **)m->keys)[h], key) == 0) return (int32_t)h;
        h = (h + 1) & mask;
    }
}

static int32_t map_slot_int(BqMap *m, int64_t key, int create) {
    if (m->cap == 0 || m->len * 2 >= m->cap) {
        if (!create && m->cap == 0) return -1;
        map_grow(m);
    }
    uint32_t mask = (uint32_t)m->cap - 1;
    uint32_t h = hash_int(key) & mask;
    for (;;) {
        if (!m->state[h]) {
            if (!create) return -1;
            m->state[h] = 1;
            ((int64_t *)m->keys)[h] = key;
            m->len++;
            return (int32_t)h;
        }
        if (((int64_t *)m->keys)[h] == key) return (int32_t)h;
        h = (h + 1) & mask;
    }
}

static void map_store(BqMap *m, int32_t s, const void *val) {
    void *slot = (char *)m->vals + (size_t)s * (size_t)m->val_size;
    if (m->val_kind == BQ_TEXT || m->val_kind == BQ_LIST || m->val_kind == BQ_MAP) {
        void *next = NULL;
        memcpy(&next, val, sizeof next);
        bq_retain(next);
        if (m->state[s]) bq_drop_slot(m->val_kind, slot);
    }
    memcpy(slot, val, (size_t)m->val_size);
}

void bq_map_set_text(void *map, const char *key, const void *val) {
    BqMap *m = (BqMap *)map;
    int32_t s = map_slot_text(m, key, 1);
    map_store(m, s, val);
}

void bq_map_set_int(void *map, int64_t key, const void *val) {
    BqMap *m = (BqMap *)map;
    int32_t s = map_slot_int(m, key, 1);
    map_store(m, s, val);
}

int32_t bq_map_get_text(void *map, const char *key, void *out) {
    BqMap *m = (BqMap *)map;
    int32_t s = map_slot_text(m, key, 0);
    if (s < 0) {
        memset(out, 0, (size_t)m->val_size);
        return 0;
    }
    memcpy(out, (char *)m->vals + (size_t)s * (size_t)m->val_size, (size_t)m->val_size);
    return 1;
}

int32_t bq_map_get_int(void *map, int64_t key, void *out) {
    BqMap *m = (BqMap *)map;
    int32_t s = map_slot_int(m, key, 0);
    if (s < 0) {
        memset(out, 0, (size_t)m->val_size);
        return 0;
    }
    memcpy(out, (char *)m->vals + (size_t)s * (size_t)m->val_size, (size_t)m->val_size);
    return 1;
}

int32_t bq_map_has_text(void *map, const char *key) {
    return map_slot_text((BqMap *)map, key, 0) >= 0;
}

int32_t bq_map_has_int(void *map, int64_t key) {
    return map_slot_int((BqMap *)map, key, 0) >= 0;
}

int32_t bq_map_len(void *map) {
    BqMap *m = (BqMap *)map;
    return m ? m->len : 0;
}

static void map_release_contents(BqMap *m) {
    if (!m || !m->state) return;
    for (int32_t i = 0; i < m->cap; i++) {
        if (!m->state[i]) continue;
        if (m->key_kind == 0) bq_release(((char **)m->keys)[i]);
        if (m->val_kind == BQ_TEXT || m->val_kind == BQ_LIST || m->val_kind == BQ_MAP) {
            bq_drop_slot(m->val_kind, (char *)m->vals + (size_t)i * (size_t)m->val_size);
        }
    }
#ifndef BQ_MCU
    free(m->state);
    free(m->keys);
    free(m->vals);
#endif
    m->state = NULL;
    m->keys = NULL;
    m->vals = NULL;
    m->len = 0;
    m->cap = 0;
}

void bq_map_clear(void *map) {
    map_release_contents((BqMap *)map);
}

static void bq_release_locked(void *p) {
    BqShare *s = bq_slot(p, 0);
    if (!s || s->refs == 0) return;
    s->refs--;
    if (s->refs > 0) return;
    int32_t kind = s->kind;
    s->p = bq_tomb;
    s->refs = 0;
    s->kind = 0;
    if (bq_tab_len > 0) bq_tab_len--;
    /* Drop the lock while nested releases run, then reacquire. Callers hold it. */
    bq_share_unlock();
    if (kind == BQ_LIST) {
        bq_list_clear(p);
        BqList *l = (BqList *)p;
#ifndef BQ_MCU
        free(l->data);
        free(l);
#endif
    } else if (kind == BQ_MAP) {
        map_release_contents((BqMap *)p);
#ifndef BQ_MCU
        free(p);
#endif
    } else {
#ifndef BQ_MCU
        free(p);
#endif
    }
    bq_share_lock();
}

/* Snapshot of keys, in table order. Caller owns the returned list. */
void *bq_map_keys(void *map) {
    BqMap *m = (BqMap *)map;
    int32_t ksz = m->key_kind == 0 ? (int32_t)sizeof(char *) : 8;
    void *list = bq_list_new(ksz);
    if (m->key_kind == 0) bq_list_kind(list, BQ_TEXT);
    for (int32_t i = 0; i < m->cap; i++) {
        if (!m->state[i]) continue;
        if (m->key_kind == 0) bq_list_push(list, &((char **)m->keys)[i]);
        else bq_list_push(list, &((int64_t *)m->keys)[i]);
    }
    return list;
}

/* ---- tasks, mutexes, channels ------------------------------------------ */

typedef struct {
    void *(*fn)(void *);
    void *arg;
    void *result;
    int32_t done;
#if !defined(BQ_MCU) && defined(_WIN32)
    HANDLE th;
    CRITICAL_SECTION mu;
    CONDITION_VARIABLE cv;
#elif !defined(BQ_MCU)
    pthread_t th;
    pthread_mutex_t mu;
    pthread_cond_t cv;
#endif
} BqTask;

#if !defined(BQ_MCU) && defined(_WIN32)
static CRITICAL_SECTION g_tasks_mu;
static INIT_ONCE g_tasks_once = INIT_ONCE_STATIC_INIT;
static BqTask **g_tasks = NULL;
static int32_t g_ntasks = 0;
static int32_t g_task_cap = 0;

static BOOL CALLBACK bq_tasks_mu_init(PINIT_ONCE once, PVOID param, PVOID *ctx) {
    (void)once;
    (void)param;
    (void)ctx;
    InitializeCriticalSection(&g_tasks_mu);
    return TRUE;
}

static void bq_tasks_lock(void) {
    InitOnceExecuteOnce(&g_tasks_once, bq_tasks_mu_init, NULL, NULL);
    EnterCriticalSection(&g_tasks_mu);
}

static void bq_tasks_unlock(void) { LeaveCriticalSection(&g_tasks_mu); }

static DWORD WINAPI task_tramp(LPVOID p) {
    BqTask *t = (BqTask *)p;
    t->result = t->fn(t->arg);
    EnterCriticalSection(&t->mu);
    t->done = 1;
    WakeAllConditionVariable(&t->cv);
    LeaveCriticalSection(&t->mu);
    return 0;
}
#elif !defined(BQ_MCU)
static pthread_mutex_t g_tasks_mu = PTHREAD_MUTEX_INITIALIZER;
static BqTask **g_tasks = NULL;
static int32_t g_ntasks = 0;
static int32_t g_task_cap = 0;

static void bq_tasks_lock(void) { pthread_mutex_lock(&g_tasks_mu); }
static void bq_tasks_unlock(void) { pthread_mutex_unlock(&g_tasks_mu); }

static void *task_tramp(void *p) {
    BqTask *t = (BqTask *)p;
    t->result = t->fn(t->arg);
    pthread_mutex_lock(&t->mu);
    t->done = 1;
    pthread_cond_broadcast(&t->cv);
    pthread_mutex_unlock(&t->mu);
    return NULL;
}
#endif

void *bq_spawn(void *fn, void *arg) {
    BqTask *t = (BqTask *)bq_alloc(sizeof(BqTask));
    t->fn = (void *(*)(void *))fn;
    t->arg = arg;
#ifdef BQ_MCU
    t->result = t->fn(t->arg);
    t->done = 1;
#elif defined(_WIN32)
    InitializeCriticalSection(&t->mu);
    InitializeConditionVariable(&t->cv);
    t->th = CreateThread(NULL, 0, task_tramp, t, 0, NULL);
    if (!t->th) {
        t->done = 1;
    }
    bq_tasks_lock();
    if (g_ntasks == g_task_cap) {
        g_task_cap = g_task_cap ? g_task_cap * 2 : 4;
        g_tasks = (BqTask **)realloc(g_tasks, (size_t)g_task_cap * sizeof(BqTask *));
    }
    g_tasks[g_ntasks++] = t;
    bq_tasks_unlock();
#else
    pthread_mutex_init(&t->mu, NULL);
    pthread_cond_init(&t->cv, NULL);
    pthread_create(&t->th, NULL, task_tramp, t);
    bq_tasks_lock();
    if (g_ntasks == g_task_cap) {
        g_task_cap = g_task_cap ? g_task_cap * 2 : 4;
        g_tasks = (BqTask **)realloc(g_tasks, (size_t)g_task_cap * sizeof(BqTask *));
    }
    g_tasks[g_ntasks++] = t;
    bq_tasks_unlock();
#endif
    return t;
}

void *bq_join(void *task) {
    BqTask *t = (BqTask *)task;
    if (!t) return NULL;
#if !defined(BQ_MCU) && defined(_WIN32)
    EnterCriticalSection(&t->mu);
    while (!t->done) SleepConditionVariableCS(&t->cv, &t->mu, INFINITE);
    LeaveCriticalSection(&t->mu);
    if (t->th) {
        WaitForSingleObject(t->th, INFINITE);
        CloseHandle(t->th);
        t->th = NULL;
    }
#elif !defined(BQ_MCU)
    pthread_mutex_lock(&t->mu);
    while (!t->done) pthread_cond_wait(&t->cv, &t->mu);
    pthread_mutex_unlock(&t->mu);
    pthread_join(t->th, NULL);
    t->th = 0;
#endif
    return t->result;
}

void bq_tasks_wait(void) {
#ifndef BQ_MCU
    for (;;) {
        bq_tasks_lock();
        if (g_ntasks == 0) {
            bq_tasks_unlock();
            return;
        }
        BqTask *t = g_tasks[--g_ntasks];
        bq_tasks_unlock();
        if (t->th) bq_join(t);
    }
#endif
}

typedef struct {
#if !defined(BQ_MCU) && defined(_WIN32)
    CRITICAL_SECTION mu;
#elif !defined(BQ_MCU)
    pthread_mutex_t mu;
#endif
    void *val;
    int32_t size;
} BqMutex;

void *bq_mutex_new(const void *val, int32_t size) {
    BqMutex *m = (BqMutex *)bq_alloc(sizeof(BqMutex));
    m->size = size;
    m->val = bq_alloc((uint32_t)size);
    if (val) memcpy(m->val, val, (size_t)size);
#if !defined(BQ_MCU) && defined(_WIN32)
    InitializeCriticalSection(&m->mu);
#elif !defined(BQ_MCU)
    pthread_mutex_init(&m->mu, NULL);
#endif
    return m;
}

void *bq_mutex_lock(void *mutex) {
    BqMutex *m = (BqMutex *)mutex;
#if !defined(BQ_MCU) && defined(_WIN32)
    EnterCriticalSection(&m->mu);
#elif !defined(BQ_MCU)
    pthread_mutex_lock(&m->mu);
#endif
    return m;
}

void *bq_mutex_value(void *mutex) {
    BqMutex *m = (BqMutex *)mutex;
    if (!m) return NULL;
    return m->val;
}

void bq_mutex_unlock(void *mutex) {
    BqMutex *m = (BqMutex *)mutex;
#ifdef BQ_MCU
    (void)m;
#endif
#if !defined(BQ_MCU) && defined(_WIN32)
    LeaveCriticalSection(&m->mu);
#elif !defined(BQ_MCU)
    pthread_mutex_unlock(&m->mu);
#endif
}

typedef struct {
    int32_t cap;
    int32_t len;
    int32_t head;
    int32_t elem;
    uint8_t *data;
    int32_t closed;
#if !defined(BQ_MCU) && defined(_WIN32)
    CRITICAL_SECTION mu;
    CONDITION_VARIABLE cv;
#elif !defined(BQ_MCU)
    pthread_mutex_t mu;
    pthread_cond_t cv;
#endif
} BqChan;

/* BqChan fields above are shared; the lock fields are host-only. */

void *bq_chan_new(int32_t cap, int32_t elem) {
    BqChan *c = (BqChan *)bq_alloc(sizeof(BqChan));
    c->cap = cap > 0 ? cap : 1;
    c->elem = elem > 0 ? elem : 1;
    c->data = (uint8_t *)bq_alloc((uint32_t)c->cap * (uint32_t)c->elem);
#if !defined(BQ_MCU) && defined(_WIN32)
    InitializeCriticalSection(&c->mu);
    InitializeConditionVariable(&c->cv);
#elif !defined(BQ_MCU)
    pthread_mutex_init(&c->mu, NULL);
    pthread_cond_init(&c->cv, NULL);
#endif
    return c;
}

int32_t bq_chan_send(void *chan, const void *val) {
    BqChan *c = (BqChan *)chan;
#if !defined(BQ_MCU) && defined(_WIN32)
    EnterCriticalSection(&c->mu);
    while (c->len == c->cap && !c->closed) SleepConditionVariableCS(&c->cv, &c->mu, INFINITE);
#elif !defined(BQ_MCU)
    pthread_mutex_lock(&c->mu);
    while (c->len == c->cap && !c->closed) pthread_cond_wait(&c->cv, &c->mu);
#endif
    if (c->closed) {
#if !defined(BQ_MCU) && defined(_WIN32)
        LeaveCriticalSection(&c->mu);
#elif !defined(BQ_MCU)
        pthread_mutex_unlock(&c->mu);
#endif
        return 0;
    }
    int32_t tail = (c->head + c->len) % c->cap;
    memcpy(c->data + (size_t)tail * (size_t)c->elem, val, (size_t)c->elem);
    c->len++;
#if !defined(BQ_MCU) && defined(_WIN32)
    WakeAllConditionVariable(&c->cv);
    LeaveCriticalSection(&c->mu);
#elif !defined(BQ_MCU)
    pthread_cond_broadcast(&c->cv);
    pthread_mutex_unlock(&c->mu);
#endif
    return 1;
}

/* Returns 1 and writes the value, or 0 when the channel is closed and empty. */
int32_t bq_chan_recv(void *chan, void *out) {
    BqChan *c = (BqChan *)chan;
#if !defined(BQ_MCU) && defined(_WIN32)
    EnterCriticalSection(&c->mu);
    while (c->len == 0 && !c->closed) SleepConditionVariableCS(&c->cv, &c->mu, INFINITE);
#elif !defined(BQ_MCU)
    pthread_mutex_lock(&c->mu);
    while (c->len == 0 && !c->closed) pthread_cond_wait(&c->cv, &c->mu);
#endif
    if (c->len == 0) {
#if !defined(BQ_MCU) && defined(_WIN32)
        LeaveCriticalSection(&c->mu);
#elif !defined(BQ_MCU)
        pthread_mutex_unlock(&c->mu);
#endif
        return 0;
    }
    memcpy(out, c->data + (size_t)c->head * (size_t)c->elem, (size_t)c->elem);
    c->head = (c->head + 1) % c->cap;
    c->len--;
#if !defined(BQ_MCU) && defined(_WIN32)
    WakeAllConditionVariable(&c->cv);
    LeaveCriticalSection(&c->mu);
#elif !defined(BQ_MCU)
    pthread_cond_broadcast(&c->cv);
    pthread_mutex_unlock(&c->mu);
#endif
    return 1;
}

void bq_chan_close(void *chan) {
    BqChan *c = (BqChan *)chan;
    if (!c) return;
#if !defined(BQ_MCU) && defined(_WIN32)
    EnterCriticalSection(&c->mu);
    c->closed = 1;
    WakeAllConditionVariable(&c->cv);
    LeaveCriticalSection(&c->mu);
#elif !defined(BQ_MCU)
    pthread_mutex_lock(&c->mu);
    c->closed = 1;
    pthread_cond_broadcast(&c->cv);
    pthread_mutex_unlock(&c->mu);
#else
    c->closed = 1;
#endif
}

#ifndef BQ_MCU
char *bq_read_stdin_line(void) {
    size_t cap = 128;
    size_t n = 0;
    char *line = (char *)malloc(cap);
    if (!line) return bq_concat(":quit", "");
    for (;;) {
        int c = fgetc(stdin);
        if (c == EOF) {
            if (n == 0) {
                free(line);
                return bq_concat(":quit", "");
            }
            break;
        }
        if (c == '\n') break;
        if (n + 1 >= cap) {
            size_t ncap = cap * 2;
            char *grown = (char *)realloc(line, ncap);
            if (!grown) {
                free(line);
                return bq_concat(":quit", "");
            }
            line = grown;
            cap = ncap;
        }
        line[n++] = (char)c;
    }
    if (n > 0 && line[n - 1] == '\r') n--;
    line[n] = 0;
    char *out = bq_concat(line, "");
    free(line);
    return out;
}
#endif
