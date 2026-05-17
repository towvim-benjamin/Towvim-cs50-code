// Storage management tool: disk usage summary, large file finder, directory breakdown
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

#define MAX_ENTRIES 1024
#define MAX_PATH    4096

typedef struct
{
    char path[MAX_PATH];
    long long size;
} Entry;

// ── helpers ──────────────────────────────────────────────────────────────────

static void format_size(long long bytes, char *buf, int bufsz)
{
    const char *units[] = {"B", "KB", "MB", "GB", "TB"};
    double val = (double) bytes;
    int u = 0;
    while (val >= 1024.0 && u < 4)
    {
        val /= 1024.0;
        u++;
    }
    snprintf(buf, bufsz, "%.2f %s", val, units[u]);
}

static int cmp_size_desc(const void *a, const void *b)
{
    const Entry *ea = (const Entry *) a;
    const Entry *eb = (const Entry *) b;
    if (eb->size > ea->size) return 1;
    if (eb->size < ea->size) return -1;
    return 0;
}

// ── disk usage summary ────────────────────────────────────────────────────────

static void show_disk_usage(const char *path)
{
    struct statvfs st;
    if (statvfs(path, &st) != 0)
    {
        fprintf(stderr, "Error: cannot stat filesystem at '%s'\n", path);
        return;
    }

    long long total = (long long) st.f_blocks * st.f_frsize;
    long long free  = (long long) st.f_bfree  * st.f_frsize;
    long long avail = (long long) st.f_bavail * st.f_frsize;
    long long used  = total - free;
    double pct      = total > 0 ? (double) used / total * 100.0 : 0.0;

    char tbuf[32], ubuf[32], abuf[32];
    format_size(total, tbuf, sizeof tbuf);
    format_size(used,  ubuf, sizeof ubuf);
    format_size(avail, abuf, sizeof abuf);

    printf("\n=== Disk Usage: %s ===\n", path);
    printf("  Total     : %s\n", tbuf);
    printf("  Used      : %s  (%.1f%%)\n", ubuf, pct);
    printf("  Available : %s\n\n", abuf);

    // simple bar
    int filled = (int)(pct / 5);
    printf("  [");
    for (int i = 0; i < 20; i++) printf(i < filled ? "#" : "-");
    printf("] %.1f%%\n\n", pct);
}

// ── recursive helpers ─────────────────────────────────────────────────────────

// Returns total size (bytes) of all files under path.
// Populates file_list / file_count with individual file entries.
static long long walk(const char *path, Entry *file_list, int *file_count, int depth)
{
    DIR *dir = opendir(path);
    if (!dir) return 0;

    long long total = 0;
    struct dirent *ent;

    while ((ent = readdir(dir)) != NULL)
    {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        char full[MAX_PATH];
        snprintf(full, sizeof full, "%s/%s", path, ent->d_name);

        struct stat st;
        if (lstat(full, &st) != 0) continue;

        if (S_ISDIR(st.st_mode))
        {
            total += walk(full, file_list, file_count, depth + 1);
        }
        else if (S_ISREG(st.st_mode))
        {
            total += st.st_size;
            if (file_list && *file_count < MAX_ENTRIES)
            {
                strncpy(file_list[*file_count].path, full, MAX_PATH - 1);
                file_list[*file_count].size = st.st_size;
                (*file_count)++;
            }
        }
    }

    closedir(dir);
    return total;
}

// ── large file finder ─────────────────────────────────────────────────────────

static void show_large_files(const char *path, int top_n)
{
    Entry *files = malloc(MAX_ENTRIES * sizeof(Entry));
    if (!files)
    {
        fprintf(stderr, "Error: out of memory\n");
        return;
    }

    int count = 0;
    walk(path, files, &count, 0);
    qsort(files, count, sizeof(Entry), cmp_size_desc);

    printf("=== Top %d Largest Files in: %s ===\n", top_n, path);
    int show = count < top_n ? count : top_n;
    for (int i = 0; i < show; i++)
    {
        char sbuf[32];
        format_size(files[i].size, sbuf, sizeof sbuf);
        printf("  %-12s  %s\n", sbuf, files[i].path);
    }
    if (count == 0) printf("  (no files found)\n");
    printf("\n");

    free(files);
}

// ── directory breakdown ───────────────────────────────────────────────────────

static void show_dir_breakdown(const char *path)
{
    DIR *dir = opendir(path);
    if (!dir)
    {
        fprintf(stderr, "Error: cannot open '%s'\n", path);
        return;
    }

    Entry entries[MAX_ENTRIES];
    int count = 0;

    struct dirent *ent;
    while ((ent = readdir(dir)) != NULL && count < MAX_ENTRIES)
    {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
            continue;

        char full[MAX_PATH];
        snprintf(full, sizeof full, "%s/%s", path, ent->d_name);

        struct stat st;
        if (lstat(full, &st) != 0) continue;

        strncpy(entries[count].path, ent->d_name, MAX_PATH - 1);

        if (S_ISDIR(st.st_mode))
        {
            int dummy = 0;
            entries[count].size = walk(full, NULL, &dummy, 0);
        }
        else
        {
            entries[count].size = st.st_size;
        }
        count++;
    }
    closedir(dir);

    qsort(entries, count, sizeof(Entry), cmp_size_desc);

    // find max size for bar scaling
    long long max_size = count > 0 ? entries[0].size : 1;

    printf("=== Directory Breakdown: %s ===\n", path);
    for (int i = 0; i < count; i++)
    {
        char sbuf[32];
        format_size(entries[i].size, sbuf, sizeof sbuf);
        int bar = max_size > 0 ? (int)((double) entries[i].size / max_size * 20) : 0;
        printf("  %-12s  [", sbuf);
        for (int b = 0; b < 20; b++) printf(b < bar ? "#" : " ");
        printf("]  %s\n", entries[i].path);
    }
    if (count == 0) printf("  (empty directory)\n");
    printf("\n");
}

// ── main ──────────────────────────────────────────────────────────────────────

static void usage(const char *prog)
{
    printf("Usage:\n");
    printf("  %s disk  [path]          Disk usage summary (default: /)\n", prog);
    printf("  %s large [path] [top-n]  List largest files (default: . and top 10)\n", prog);
    printf("  %s dirs  [path]          Directory size breakdown (default: .)\n", prog);
    printf("  %s all   [path]          Run all three reports\n\n", prog);
}

int main(int argc, char *argv[])
{
    if (argc < 2)
    {
        usage(argv[0]);
        return 1;
    }

    const char *cmd  = argv[1];
    const char *path = argc >= 3 ? argv[2] : NULL;

    if (strcmp(cmd, "disk") == 0)
    {
        show_disk_usage(path ? path : "/");
    }
    else if (strcmp(cmd, "large") == 0)
    {
        int top_n = (argc >= 4) ? atoi(argv[3]) : 10;
        if (top_n <= 0) top_n = 10;
        show_large_files(path ? path : ".", top_n);
    }
    else if (strcmp(cmd, "dirs") == 0)
    {
        show_dir_breakdown(path ? path : ".");
    }
    else if (strcmp(cmd, "all") == 0)
    {
        const char *scan = path ? path : ".";
        show_disk_usage("/");
        show_large_files(scan, 10);
        show_dir_breakdown(scan);
    }
    else
    {
        fprintf(stderr, "Unknown command: %s\n\n", cmd);
        usage(argv[0]);
        return 1;
    }

    return 0;
}
