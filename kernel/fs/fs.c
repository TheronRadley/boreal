#include "fs.h"

struct node {
    int used, dir, parent;
    char name[FS_NAME_MAX + 1];
    char data[FS_FILE_MAX + 1];
};
static struct node nodes[FS_MAX_NODES];
static int cwd;
static int unsaved;

static int equal(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}
static size_t length(const char *s) { size_t n = 0; while (s[n]) ++n; return n; }
static void copy(char *d, const char *s) { while ((*d++ = *s++)) { } }
static int child(int parent, const char *name)
{
    for (int i = 1; i < FS_MAX_NODES; ++i)
        if (nodes[i].used && nodes[i].parent == parent && equal(nodes[i].name, name)) return i;
    return -1;
}
void fs_init(void)
{
    for (int i = 0; i < FS_MAX_NODES; ++i) nodes[i].used = 0;
    nodes[0].used = 1; nodes[0].dir = 1; nodes[0].parent = 0;
    nodes[0].name[0] = nodes[0].data[0] = '\0'; cwd = 0; unsaved = 0;
}

/* Resolve every component and reject overlong names instead of truncating. */
int fs_resolve(const char *path)
{
    if (!path || !*path) return -1;
    int node = *path == '/' ? 0 : cwd;
    while (*path) {
        while (*path == '/') ++path;
        if (!*path) break;
        if (!nodes[node].dir) return -1;
        char part[FS_NAME_MAX + 1];
        size_t n = 0;
        while (*path && *path != '/') {
            if (n == FS_NAME_MAX) return -1;
            part[n++] = *path++;
        }
        part[n] = '\0';
        if (equal(part, ".")) continue;
        if (equal(part, "..")) node = nodes[node].parent;
        else { node = child(node, part); if (node < 0) return -1; }
        if (*path == '/' && !nodes[node].dir) return -1;
    }
    return node;
}

/* Resolve a destination's parent and final name without changing anything. */
static int destination(const char *path, int *out_parent, const char **out_name)
{
    if (!path || !*path) return -1;
    const char *last = path;
    for (const char *p = path; *p; ++p) if (*p == '/') last = p + 1;
    size_t n = length(last);
    if (!n || n > FS_NAME_MAX || equal(last, ".") || equal(last, "..")) return -1;
    int parent;
    if (last == path) parent = cwd;
    else {
        /* Avoid a fixed-size path copy: traverse the prefix component by component. */
        parent = *path == '/' ? 0 : cwd;
        const char *p = path;
        while (p < last) {
            while (p < last && *p == '/') ++p;
            if (p == last) break;
            char component[FS_NAME_MAX + 1]; size_t k = 0;
            while (p < last && *p != '/') {
                if (k == FS_NAME_MAX) return -1;
                component[k++] = *p++;
            }
            component[k] = '\0';
            if (!nodes[parent].dir) return -1;
            if (equal(component, "..")) parent = nodes[parent].parent;
            else if (!equal(component, ".")) parent = child(parent, component);
            if (parent < 0 || !nodes[parent].dir) return -1;
        }
    }
    if (!nodes[parent].dir) return -1;
    *out_parent = parent; *out_name = last;
    return 0;
}
static int create(const char *path, int dir)
{
    int parent; const char *last;
    if (destination(path, &parent, &last) < 0 || child(parent, last) >= 0) return -1;
    for (int i = 1; i < FS_MAX_NODES; ++i) {
        if (!nodes[i].used) {
            nodes[i].used = 1; nodes[i].dir = dir; nodes[i].parent = parent;
            copy(nodes[i].name, last); nodes[i].data[0] = '\0'; unsaved = 1; return i;
        }
    }
    return -1;
}
int fs_mkdir(const char *path) { return create(path, 1); }
int fs_touch(const char *path)
{
    int node = fs_resolve(path);
    return node >= 0 ? (nodes[node].dir ? -1 : node) : create(path, 0);
}
int fs_write(const char *path, const char *text)
{
    int node = fs_resolve(path);
    if (node < 0 || nodes[node].dir || length(text) > FS_FILE_MAX) return -1;
    if (!equal(nodes[node].data, text)) { copy(nodes[node].data, text); unsaved = 1; }
    return 0;
}
int fs_remove(const char *path)
{
    int node = fs_resolve(path);
    if (node <= 0 || node == cwd) return -1;
    for (int i = 1; i < FS_MAX_NODES; ++i)
        if (nodes[i].used && nodes[i].parent == node) return -1;
    nodes[node].used = 0; unsaved = 1; return 0;
}
/* File-only copy and rename/move are atomic within the single-threaded RAM
   filesystem. Destinations are full names and never overwrite other nodes. */
int fs_copy(const char *source, const char *target)
{
    int node = fs_resolve(source);
    if (node < 0 || nodes[node].dir || fs_resolve(target) >= 0) return -1;
    int created = create(target, 0);
    if (created < 0) return -1;
    copy(nodes[created].data, nodes[node].data);
    return 0;
}
int fs_move(const char *source, const char *target)
{
    int node = fs_resolve(source), parent; const char *name;
    if (node <= 0 || destination(target, &parent, &name) < 0) return -1;
    int existing = child(parent, name);
    if (existing == node) return 0;
    if (existing >= 0) return -1;
    /* Moving a directory into itself or its descendants creates a cycle. */
    for (int p = parent; p; p = nodes[p].parent) if (p == node) return -1;
    nodes[node].parent = parent;
    copy(nodes[node].name, name);
    unsaved = 1;
    return 0;
}
int fs_cd(const char *path)
{
    int node = fs_resolve(path);
    if (node < 0 || !nodes[node].dir) return -1;
    cwd = node; return 0;
}
int fs_is_dir(int node) { return node >= 0 && node < FS_MAX_NODES && nodes[node].used && nodes[node].dir; }
const char *fs_read(int node) { return node >= 0 && node < FS_MAX_NODES && nodes[node].used && !nodes[node].dir ? nodes[node].data : 0; }
const char *fs_name(int node) { return node >= 0 && node < FS_MAX_NODES && nodes[node].used ? nodes[node].name : ""; }
int fs_parent(int node) { return node >= 0 && node < FS_MAX_NODES && nodes[node].used ? nodes[node].parent : 0; }
int fs_cwd(void) { return cwd; }
int fs_get_path(int node, char *out, size_t capacity)
{
    if (!out || node < 0 || node >= FS_MAX_NODES || !nodes[node].used) return -1;
    int parts[FS_MAX_NODES];
    size_t count = 0, needed = 2; /* Leading slash and terminator. */
    while (node) {
        if (node < 0 || node >= FS_MAX_NODES || !nodes[node].used || count >= FS_MAX_NODES - 1) return -1;
        parts[count++] = node;
        needed += length(nodes[node].name);
        node = nodes[node].parent;
    }
    if (count > 1) needed += count - 1;
    if (capacity < needed) return -1;
    size_t pos = 0;
    out[pos++] = '/';
    while (count) {
        const char *name = nodes[parts[--count]].name;
        while (*name) out[pos++] = *name++;
        if (count) out[pos++] = '/';
    }
    out[pos] = '\0';
    return 0;
}
void fs_get_usage(struct fs_usage *usage)
{
    if (!usage) return;
    usage->nodes = usage->files = usage->directories = 0;
    usage->text_bytes = 0;
    for (unsigned int i = 0; i < FS_MAX_NODES; ++i) {
        if (!nodes[i].used) continue;
        ++usage->nodes;
        if (nodes[i].dir) ++usage->directories;
        else { ++usage->files; usage->text_bytes += (uint32_t)length(nodes[i].data); }
    }
}
int fs_has_unsaved_changes(void) { return unsaved; }
void fs_mark_saved(void) { unsaved = 0; }
void fs_mark_unsaved(void) { unsaved = 1; }
void fs_list(int node, void (*callback)(const char *, int))
{
    if (!fs_is_dir(node)) return;
    for (int i = 1; i < FS_MAX_NODES; ++i)
        if (nodes[i].used && nodes[i].parent == node) callback(nodes[i].name, nodes[i].dir);
}

int fs_child_at(int node, unsigned int index)
{
    if (!fs_is_dir(node)) return -1;
    for (int i = 1; i < FS_MAX_NODES; ++i) {
        if (nodes[i].used && nodes[i].parent == node) {
            if (!index) return i;
            --index;
        }
    }
    return -1;
}

/* Stable, little-endian disk representation. Never serialize C struct layout. */
void fs_export(uint8_t *out)
{
    for (unsigned int i = 0; i < FS_MAX_NODES; ++i) {
        uint8_t *r = out + i * FS_SNAPSHOT_RECORD;
        for (unsigned int j = 0; j < FS_SNAPSHOT_RECORD; ++j) r[j] = 0;
        if (!nodes[i].used) continue;
        r[0] = 1; r[1] = (uint8_t)nodes[i].dir;
        r[2] = (uint8_t)nodes[i].parent; r[3] = (uint8_t)(nodes[i].parent >> 8);
        for (unsigned int j = 0; j < FS_NAME_MAX && nodes[i].name[j]; ++j) r[4 + j] = (uint8_t)nodes[i].name[j];
        for (unsigned int j = 0; j < FS_FILE_MAX && nodes[i].data[j]; ++j) r[4 + FS_NAME_MAX + 1 + j] = (uint8_t)nodes[i].data[j];
    }
}
static unsigned int snapshot_parent(const uint8_t *record)
{
    return (unsigned int)record[2] | ((unsigned int)record[3] << 8);
}
static int terminated(const uint8_t *s, unsigned int size)
{
    for (unsigned int i = 0; i < size; ++i) if (!s[i]) return 1;
    return 0;
}
int fs_snapshot_valid(const uint8_t *data)
{
    const uint8_t *root = data;
    if (root[0] != 1 || root[1] != 1 || snapshot_parent(root) || root[4]) return 0;
    for (unsigned int i = 0; i < FS_MAX_NODES; ++i) {
        const uint8_t *r = data + i * FS_SNAPSHOT_RECORD;
        if (r[0] > 1 || r[1] > 1) return 0;
        if (!r[0]) continue;
        const uint8_t *name = r + 4;
        const uint8_t *text = name + FS_NAME_MAX + 1;
        if (!terminated(name, FS_NAME_MAX + 1) || !terminated(text, FS_FILE_MAX + 1)) return 0;
        if (!i) continue;
        if (!name[0] || equal((const char *)name, ".") || equal((const char *)name, "..")) return 0;
        for (const uint8_t *p = name; *p; ++p) if (*p == '/') return 0;
        unsigned int parent = snapshot_parent(r);
        if (parent >= FS_MAX_NODES || !data[parent * FS_SNAPSHOT_RECORD] ||
            data[parent * FS_SNAPSHOT_RECORD + 1] != 1) return 0;
        for (unsigned int j = 1; j < i; ++j) {
            const uint8_t *other = data + j * FS_SNAPSHOT_RECORD;
            if (other[0] && snapshot_parent(other) == parent &&
                equal((const char *)other + 4, (const char *)name)) return 0;
        }
        unsigned int ancestor = parent, steps = 0;
        while (ancestor) {
            if (ancestor >= FS_MAX_NODES || ++steps >= FS_MAX_NODES) return 0;
            const uint8_t *a = data + ancestor * FS_SNAPSHOT_RECORD;
            if (a[0] != 1 || a[1] != 1) return 0;
            ancestor = snapshot_parent(a);
        }
    }
    return 1;
}
/* These accessors operate only on an already-validated snapshot. They never
   change live nodes, cwd or the dirty flag. */
static const uint8_t *snapshot_node(const uint8_t *data, int node)
{
    if (!data || node < 0 || node >= FS_MAX_NODES) return 0;
    const uint8_t *record = data + (unsigned int)node * FS_SNAPSHOT_RECORD;
    return record[0] == 1 ? record : 0;
}
int fs_snapshot_is_dir(const uint8_t *data, int node)
{
    const uint8_t *record = snapshot_node(data, node);
    return record && record[1] == 1;
}
const char *fs_snapshot_name(const uint8_t *data, int node)
{
    const uint8_t *record = snapshot_node(data, node);
    return record ? (const char *)record + 4 : "";
}
const char *fs_snapshot_read(const uint8_t *data, int node)
{
    const uint8_t *record = snapshot_node(data, node);
    return record && !record[1] ? (const char *)record + 4 + FS_NAME_MAX + 1 : 0;
}
int fs_snapshot_parent_node(const uint8_t *data, int node)
{
    const uint8_t *record = snapshot_node(data, node);
    return record ? (int)snapshot_parent(record) : -1;
}
int fs_snapshot_child_at(const uint8_t *data, int node, unsigned int index)
{
    if (!fs_snapshot_is_dir(data, node)) return -1;
    for (int i = 1; i < FS_MAX_NODES; ++i) {
        const uint8_t *record = snapshot_node(data, i);
        if (record && snapshot_parent(record) == (unsigned int)node) {
            if (!index) return i;
            --index;
        }
    }
    return -1;
}
int fs_snapshot_get_path(const uint8_t *data, int node, char *out, size_t capacity)
{
    if (!out || !snapshot_node(data, node)) return -1;
    int parts[FS_MAX_NODES]; size_t count = 0, needed = 2;
    while (node) {
        const uint8_t *record = snapshot_node(data, node);
        if (!record || count >= FS_MAX_NODES - 1) return -1;
        parts[count++] = node;
        needed += length((const char *)record + 4);
        node = (int)snapshot_parent(record);
    }
    if (count > 1) needed += count - 1;
    if (capacity < needed) return -1;
    size_t pos = 0; out[pos++] = '/';
    while (count) {
        const char *name = fs_snapshot_name(data, parts[--count]);
        while (*name) out[pos++] = *name++;
        if (count) out[pos++] = '/';
    }
    out[pos] = '\0'; return 0;
}

int fs_restore_snapshot_file(const uint8_t *data, int node, const char *destination_path)
{
    /* Check everything before allocating a node: validated snapshot text is
       already within FS_FILE_MAX, and create() never overwrites an entry. */
    if (!data || !destination_path || !fs_snapshot_valid(data)) return -1;
    const char *contents = fs_snapshot_read(data, node);
    if (!contents) return -1;
    int created = create(destination_path, 0);
    if (created < 0) return -1;
    copy(nodes[created].data, contents);
    return 0;
}

int fs_snapshot_diff(const uint8_t *data, struct fs_diff *out)
{
    if (!data || !out || !fs_snapshot_valid(data)) return -1;
    struct fs_diff result = {0};
    int matched[FS_MAX_NODES] = {0};
    char saved_path[FS_PATH_MAX];
    result.count = 0;
    for (int i = 1; i < FS_MAX_NODES; ++i) {
        if (!snapshot_node(data, i)) continue;
        if (fs_snapshot_get_path(data, i, saved_path, sizeof(saved_path)) < 0) return -1;
        int live = fs_resolve(saved_path);
        enum fs_diff_kind kind;
        if (live < 0) kind = FS_DIFF_SAVED_ONLY;
        else {
            matched[live] = 1;
            int saved_dir = fs_snapshot_is_dir(data, i);
            if (saved_dir != fs_is_dir(live)) kind = FS_DIFF_TYPE;
            else if (!saved_dir && !equal(fs_snapshot_read(data, i), fs_read(live))) kind = FS_DIFF_CHANGED;
            else continue;
        }
        struct fs_diff_entry *entry = &result.entries[result.count++];
        entry->kind = kind; entry->saved_node = i; entry->live_node = live;
    }
    for (int i = 1; i < FS_MAX_NODES; ++i) {
        if (!nodes[i].used || matched[i]) continue;
        struct fs_diff_entry *entry = &result.entries[result.count++];
        entry->kind = FS_DIFF_RAM_ONLY; entry->saved_node = -1; entry->live_node = i;
    }
    *out = result;
    return 0;
}

int fs_snapshot_matches(const uint8_t *data)
{
    if (!data || !fs_snapshot_valid(data)) return 0;
    unsigned int live_count = 0, saved_count = 0;
    for (unsigned int i = 0; i < FS_MAX_NODES; ++i) {
        if (nodes[i].used) ++live_count;
        if (data[i * FS_SNAPSHOT_RECORD]) ++saved_count;
    }
    if (live_count != saved_count) return 0;
    for (unsigned int i = 1; i < FS_MAX_NODES; ++i) {
        const uint8_t *record = data + i * FS_SNAPSHOT_RECORD;
        if (!record[0]) continue;
        unsigned int chain[FS_MAX_NODES], depth = 0, current = i;
        while (current) {
            chain[depth++] = current;
            current = snapshot_parent(data + current * FS_SNAPSHOT_RECORD);
        }
        int live = 0;
        while (depth) {
            const uint8_t *part = data + chain[--depth] * FS_SNAPSHOT_RECORD;
            live = child(live, (const char *)part + 4);
            if (live < 0 || nodes[live].dir != part[1]) return 0;
        }
        if (!nodes[live].dir && !equal(nodes[live].data,
                (const char *)record + 4 + FS_NAME_MAX + 1)) return 0;
    }
    return 1;
}
int fs_import(const uint8_t *data)
{
    if (!fs_snapshot_valid(data)) return -1;
    for (unsigned int i = 0; i < FS_MAX_NODES; ++i) {
        const uint8_t *r = data + i * FS_SNAPSHOT_RECORD;
        nodes[i].used = r[0]; nodes[i].dir = r[1]; nodes[i].parent = (int)snapshot_parent(r);
        for (unsigned int j = 0; j <= FS_NAME_MAX; ++j) nodes[i].name[j] = (char)r[4 + j];
        for (unsigned int j = 0; j <= FS_FILE_MAX; ++j) nodes[i].data[j] = (char)r[4 + FS_NAME_MAX + 1 + j];
    }
    cwd = 0; unsaved = 1;
    return 0;
}
