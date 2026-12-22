/* Host entry point: maps the user's Joey_Pc.exe into guest memory and runs the recompiled code. */
#include "host.h"
#include "imports.h"
#include <sys/mman.h>
#define DEFAULT_GAME_DIR "game"
#define GUEST_SIZE 0x20000000u          /* 512 MB reserved (lazily committed) */
#include <dirent.h>
#include <strings.h>
#include <unistd.h>
#include <ctype.h>

void lifted_register_all(void);
void hle_crt_register(void);
void hle_game_register(void);

int host_verbose;
char game_dir[1024] = DEFAULT_GAME_DIR;
uint32_t guest_space = GUEST_SIZE;
uint32_t last_error;
CPU main_cpu;

void hlog(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

/* ------------------------------------------------------------------ handles */
#define MAXH 4096
static struct { int type; void *obj; } htab[MAXH];

uint32_t handle_new(int type, void *obj) {
    for (int i = 1; i < MAXH; i++)
        if (htab[i].type == H_FREE) { htab[i].type = type; htab[i].obj = obj; return 0x1000u + 4u * i; }
    hlog("handle table full\n"); exit(1);
}
void *handle_get(uint32_t h, int type) {
    uint32_t i = (h - 0x1000u) / 4;
    if (h < 0x1000u || i >= MAXH || (h & 3) || htab[i].type == H_FREE) return NULL;
    if (type && htab[i].type != type) return NULL;
    return htab[i].obj;
}
int handle_type(uint32_t h) {
    uint32_t i = (h - 0x1000u) / 4;
    return (h < 0x1000u || i >= MAXH) ? H_FREE : htab[i].type;
}
void handle_close(uint32_t h) {
    uint32_t i = (h - 0x1000u) / 4;
    if (h >= 0x1000u && i < MAXH) { htab[i].type = H_FREE; htab[i].obj = NULL; }
}

/* ------------------------------------------------------------------ paths */
/* The game believes it is installed in C:\JOEY. Any absolute path is reduced to its part below the
 * install dir (or taken as-is relative to it), then each component is matched case-insensitively. */
int host_path(const char *gpath, char *out, size_t outsz) {
    char tmp[1024]; size_t n = 0;
    const char *p = gpath;
    if (isalpha((unsigned char)p[0]) && p[1] == ':') p += 2;
    while (*p == '\\' || *p == '/') p++;
    if (strncasecmp(p, "JOEY", 4) == 0 && (p[4] == '\\' || p[4] == '/' || !p[4])) { p += 4; while (*p == '\\' || *p == '/') p++; }
    for (; *p && n < sizeof tmp - 1; p++) tmp[n++] = (*p == '\\') ? '/' : *p;
    tmp[n] = 0;
    snprintf(out, outsz, "%s", game_dir);
    char *save, *comp = strtok_r(tmp, "/", &save);
    while (comp) {
        if (strcmp(comp, ".") != 0) {
            char found[256] = "";
            DIR *d = opendir(out);
            if (d) {
                struct dirent *e;
                while ((e = readdir(d))) if (strcasecmp(e->d_name, comp) == 0) { snprintf(found, sizeof found, "%s", e->d_name); break; }
                closedir(d);
            }
            size_t l = strlen(out);
            snprintf(out + l, outsz - l, "/%s", found[0] ? found : comp);
        }
        comp = strtok_r(NULL, "/", &save);
    }
    return 1;
}

/* ------------------------------------------------------------------ host -> guest calls */
#define GUEST_RET_MAGIC 0x7FFFFFF0u
uint32_t guest_call(CPU *ctx, uint32_t fn, int nargs, ...) {
    CPU save = *ctx;
    uint32_t args[16]; va_list ap; va_start(ap, nargs);
    for (int i = 0; i < nargs; i++) args[i] = va_arg(ap, uint32_t);
    va_end(ap);
    ctx->esp -= 64;                                  /* red zone between host-visible frame and callback */
    for (int i = nargs - 1; i >= 0; i--) { ctx->esp -= 4; WR32(ctx->esp, args[i]); }
    ctx->esp -= 4; WR32(ctx->esp, GUEST_RET_MAGIC);
    x86_call(ctx, fn);
    uint32_t r = ctx->eax;
    uint32_t keep_fcw = ctx->fcw;
    *ctx = save;
    ctx->fcw = keep_fcw;
    return r;
}

/* ------------------------------------------------------------------ imports / thunks */
static const struct { const char *dll; const HostExport *tab; } DLLS[] = {
    {"KERNEL32.dll", kernel32_exports}, {"KERNEL32.dll", threads_exports}, {"USER32.dll", user32_exports}, {"USER32.dll", user32_gdi_exports},
    {"GDI32.dll", gdi32_exports},
    {"ADVAPI32.dll", advapi32_exports}, {"ole32.dll", ole32_exports}, {"OLEAUT32.dll", oleaut32_exports},
    {"WINMM.dll", winmm_exports}, {"MSACM32.dll", msacm32_exports}, {"dinput.dll", dinput_exports},
};
#define NDLLS (int)(sizeof DLLS / sizeof DLLS[0])

#define MAXTHUNK 1024
static struct { uint32_t addr; char name[64]; } thunks[MAXTHUNK];
static int nthunks;

const char *host_thunk_name(uint32_t a) {
    for (int i = 0; i < nthunks; i++) if (thunks[i].addr == a) return thunks[i].name;
    return "?";
}

static void unimplemented(CPU *ctx) {
    hlog("\n*** unimplemented %s(0x%x, 0x%x, 0x%x, 0x%x, 0x%x, 0x%x) from ret 0x%08x\n",
         host_thunk_name(x86_current_target), A(0), A(1), A(2), A(3), A(4), A(5), RD32(ctx->esp));
    exit(3);
}

static x86_fn find_export(const char *dll, const char *name) {
    for (int d = 0; d < NDLLS; d++) {
        size_t l = strcspn(DLLS[d].dll, ".");
        if (strncasecmp(dll, DLLS[d].dll, l) != 0 || (dll[l] && dll[l] != '.')) continue;
        for (const HostExport *e = DLLS[d].tab; e->name; e++)
            if (strcmp(e->name, name) == 0) return e->fn;
    }
    return NULL;
}

/* Register a host function under a fresh fake guest address; `full` is used in logs. */
uint32_t host_add_thunk(const char *full, x86_fn fn) {
    if (nthunks == MAXTHUNK) { hlog("too many thunks\n"); exit(1); }
    uint32_t a = THUNK_BASE + 16u * nthunks;
    snprintf(thunks[nthunks].name, sizeof thunks[0].name, "%s", full);
    thunks[nthunks++].addr = a;
    x86_register(a, fn ? fn : unimplemented);
    return a;
}
static uint32_t add_thunk(const char *dll, const char *name, x86_fn fn) {
    char full[64]; snprintf(full, sizeof full, "%s!%s", dll, name);
    return host_add_thunk(full, fn);
}

uint32_t thunk_for(const char *dll, const char *name) {
    x86_fn fn = find_export(dll, name);
    if (!fn) return 0;
    char full[64]; snprintf(full, sizeof full, "%s!%s", dll, name);
    for (int i = 0; i < nthunks; i++) if (strcasecmp(thunks[i].name, full) == 0) return thunks[i].addr;
    return add_thunk(dll, name, fn);
}

static void patch_imports(void) {
    int missing = 0;
    for (int i = 0; i < NUM_IMPORTS; i++) {
        x86_fn fn = find_export(IMPORTS[i].dll, IMPORTS[i].name);
        missing += !fn;
        WR32(IMPORTS[i].iat, add_thunk(IMPORTS[i].dll, IMPORTS[i].name, fn));
    }
    hlog("imports: %d total, %d not implemented yet\n", NUM_IMPORTS, missing);
}

uint32_t guest_strdup(const char *s) {
    uint32_t p = galloc((uint32_t)strlen(s) + 1, 0);
    strcpy(GPTR(p), s);
    return p;
}

/* ------------------------------------------------------------------ PE loading */
static uint32_t load_exe(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { hlog("cannot open %s\n", path); exit(1); }
    fseek(f, 0, SEEK_END); long len = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(len); fread(b, 1, len, f); fclose(f);
    uint32_t pe; memcpy(&pe, b + 0x3c, 4);
    uint16_t nsec, optsz; memcpy(&nsec, b + pe + 6, 2); memcpy(&optsz, b + pe + 20, 2);
    uint32_t opt = pe + 24, base, entry, hdrsz;
    memcpy(&entry, b + opt + 16, 4); memcpy(&base, b + opt + 28, 4); memcpy(&hdrsz, b + opt + 60, 4);
    if (base != IMAGE_LO) { hlog("unexpected image base 0x%x\n", base); exit(1); }
    memcpy(GPTR(base), b, hdrsz);
    for (int i = 0; i < nsec; i++) {
        uint8_t *s = b + opt + optsz + 40 * i;
        uint32_t vsz, va, rawsz, raw;
        memcpy(&vsz, s + 8, 4); memcpy(&va, s + 12, 4); memcpy(&rawsz, s + 16, 4); memcpy(&raw, s + 20, 4);
        memcpy(GPTR(base + va), b + raw, rawsz < vsz ? rawsz : vsz);
    }
    free(b);
    return base + entry;
}

/* ------------------------------------------------------------------ main */
int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v")) host_verbose = 1;
        else snprintf(game_dir, sizeof game_dir, "%s", argv[i]);
    }
    void host_threads_init(void);
    host_threads_init();
    MEM = mmap(NULL, guest_space, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (MEM == MAP_FAILED) { perror("mmap"); return 1; }
    hlog("guest memory: %u MB at %p, game dir %s\n", guest_space >> 20, (void *)MEM, game_dir);

    char exe[1100]; snprintf(exe, sizeof exe, "%s/Joey_Pc.exe", game_dir);
    uint32_t entry = load_exe(exe);
    galloc_init(HEAP_LO, HEAP_HI);
    lifted_register_all();
    void host_prof_start(void); host_prof_start();
    hle_crt_register();
    hle_game_register();
    patch_imports();

    /* PEB / TEB of the main thread */
    WR32(PEB_ADDR + 0x08, IMAGE_LO);
    WR32(TEB_ADDR + 0x00, 0xFFFFFFFFu);      /* SEH chain end */
    WR32(TEB_ADDR + 0x04, STACK_HI);
    WR32(TEB_ADDR + 0x08, STACK_LO);
    WR32(TEB_ADDR + 0x18, TEB_ADDR);
    WR32(TEB_ADDR + 0x20, 1);                /* process id */
    WR32(TEB_ADDR + 0x24, 1);                /* thread id */
    WR32(TEB_ADDR + 0x30, PEB_ADDR);

    main_cpu.esp = STACK_HI - 16;
    main_cpu.fs_base = TEB_ADDR;
    main_cpu.fcw = 0x27F;
    main_cpu.esp -= 4; WR32(main_cpu.esp, GUEST_RET_MAGIC);
    hlog("starting at entry 0x%08x\n", entry);
    x86_call(&main_cpu, entry);
    hlog("entry returned eax=0x%x\n", main_cpu.eax);
    return (int)main_cpu.eax;
}
