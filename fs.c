#include "fs.h"

struct node {
    int used, dir, parent;
    char name[FS_NAME_MAX + 1];
    char data[FS_FILE_MAX + 1];
};
static struct node nodes[FS_MAX_NODES];
static int cwd;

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
    nodes[0].used = 1; nodes[0].dir = 1; nodes[0].parent = 0;
    nodes[0].name[0] = '\0'; cwd = 0;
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

static int create(const char *path, int dir)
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
    if (!nodes[parent].dir || child(parent, last) >= 0) return -1;
    for (int i = 1; i < FS_MAX_NODES; ++i) {
        if (!nodes[i].used) {
            nodes[i].used = 1; nodes[i].dir = dir; nodes[i].parent = parent;
            copy(nodes[i].name, last); nodes[i].data[0] = '\0'; return i;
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
    copy(nodes[node].data, text); return 0;
}
int fs_remove(const char *path)
{
    int node = fs_resolve(path);
    if (node <= 0 || node == cwd) return -1;
    for (int i = 1; i < FS_MAX_NODES; ++i)
        if (nodes[i].used && nodes[i].parent == node) return -1;
    nodes[node].used = 0; return 0;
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
void fs_list(int node, void (*callback)(const char *, int))
{
    if (!fs_is_dir(node)) return;
    for (int i = 1; i < FS_MAX_NODES; ++i)
        if (nodes[i].used && nodes[i].parent == node) callback(nodes[i].name, nodes[i].dir);
}
