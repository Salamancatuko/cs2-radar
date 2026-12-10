/*
 * cs2dma_c — C rewrite of the CS2 DMA Radar v1.6.75 backend.
 *
 * Replaces the Java/Spring Boot server (CS2DMA-1.6.75.jar) while keeping the
 * Vue 3 + Leaflet frontend unchanged. Serves the static web UI over HTTP and
 * broadcasts radar frames over a raw WebSocket at /radar using a minimal
 * STOMP subset (CONNECT -> CONNECTED, MESSAGE -> /topic/radar).
 *
 * Memory access goes through MemProcFS (vmm.dll) loaded at runtime:
 *   VMMDLL_Initialize / VMMDLL_PidGetFromName / VMMDLL_Map_GetModuleFromNameU
 *   VMMDLL_MemReadEx / VMMDLL_MemFree / VMMDLL_ConfigSet
 *   VMMDLL_Scatter_* (batched 5-round read pipeline, with a synchronous
 *   fallback when the loaded vmm.dll lacks the scatter API)
 *
 * The game-loop logic follows the Java bytecode semantics, corrected per
 * 開發.md (entity-list level separation, u32 handles, exact map matching):
 *   - entity root   = *(u64*)(client.dll + dwEntityList)
 *   - chunk 0       = *(u64*)(entity root + 16)
 *   - controller    = *(u64*)(chunk0 + (i+1)*112)
 *   - pawn handle   = *(u32*)(controller + m_hPlayerPawn)   (invalid: 0/0xFFFFFFFF)
 *   - mid           = *(u64*)(entity root + 16 + ((h & 0x7FFF) >> 9) * 8)
 *   - pawn          = *(u64*)(mid + (h & 511) * 112)
 *   - alive         = (lifeState == 256)
 *   - local player  = (LocalPlayerController == pawn)
 *   - enemy         = (localTeam != team)
 *   - sameLevel     = |pawnZ - localZ| < 115.0f
 *   - coords        = x = origin.y (m_vOldOrigin+4), y = origin.x (m_vOldOrigin+0)
 *                     (Leaflet L.latLng(x/10, y/10) expects lat=Y, lng=X;
 *                      unknown-map branch rotates (x, y) by localYaw - 90)
 *   - angles        = 90.0f - pawnYaw (unknown-map branch adds localYaw - 90)
 *   - map name      = *(u64*)(mapNameAddress + 392) matched token-exact
 *                     against the 25 official/extended maps, polled ~1x/second
 *   - tick          = milliseconds elapsed by the current update cycle
 *
 * Build (MinGW-w64):
 *   gcc -O2 -o cs2dma_c.exe src/main.c -lws2_32 -lwinmm
 */
#define _WIN32_WINNT 0x0600
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <math.h>
/* Use the official MemProcFS header (per 開發.md P1): provides VMM_HANDLE,
 * VMMDLL_OPT_REFRESH_FREQ_*, VMMDLL_FLAG_* and the scatter API declarations.
 * Requires the leechcore.h stub in the project root. */
#include "../vmmdll.h"

typedef unsigned char  u8;
typedef unsigned short u16;
typedef unsigned int   u32;
typedef unsigned long long u64;

/* Read flags: hot data (player state / entity pointers) bypasses the
 * MemProcFS data cache and never blocks on paged-out I/O; cold data
 * (module list, map name) keeps the default cached behaviour. */
#define VMMDLL_HOT_FLAGS (VMMDLL_FLAG_NOCACHE | VMMDLL_FLAG_NOPAGING_IO)

/* Offset of the map-name char* inside the dwGlobalVars structure. */
#define GLOBALVARS_MAPNAME_OFFSET 392

/* ------------------------------------------------------------------ config */
static int         g_port      = 8080;
static const char *g_host      = "0.0.0.0";
static const char *g_device    = "FPGA";   /* MemProcFS -device value          */
static int         g_hz        = 60;       /* target radar frame rate (--hz)  */
static int         g_target_ms = 16;       /* derived frame period in ms      */
static char        g_webdir[MAX_PATH]  = "";
static char        g_webdir_canon[MAX_PATH] = "";
static char        g_offsets_path[MAX_PATH] = "";
static char        g_exe_dir[MAX_PATH] = "";

/* --------------------------------------------------------------- vmm API */
/* VMM_HANDLE / QWORD / ULONG64 come from vmmdll.h; only the runtime-loaded
 * function pointer types are declared here. */
typedef VMM_HANDLE (*fn_Initialize)(int, const char *const *);
typedef void       (*fn_Close)(VMM_HANDLE);
typedef void       (*fn_MemFree)(void *);
typedef int        (*fn_ConfigSet)(VMM_HANDLE, ULONG64, ULONG64);
typedef int        (*fn_PidGetFromName)(VMM_HANDLE, const char *, u32 *);
typedef int        (*fn_Map_GetModuleFromNameU)(VMM_HANDLE, u32, const char *, void **, u32);
typedef int        (*fn_MemReadEx)(VMM_HANDLE, u32, ULONG64, u8 *, u32, u32 *, ULONG64);

static HMODULE  g_vmm_lib = NULL;
static fn_Initialize           p_Initialize;
static fn_Close                p_Close = NULL;
static fn_MemFree              p_MemFree;
static fn_ConfigSet            p_ConfigSet;
static fn_PidGetFromName       p_PidGetFromName;
static fn_Map_GetModuleFromNameU p_MapModule;
static fn_MemReadEx            p_MemReadEx;

static VMM_HANDLE g_vmm = NULL;

/* -------------------------------------------------------------- offsets */
typedef struct {
    u64 dwLocalPlayerPawn, dwEntityList, dwGameTypes, dwGlobalVars;
    u64 dwPlantedC4, dwWeaponC4, dwGameRules;
    u64 m_iHealth, m_iPawnArmor, m_lifeState, m_angEyeAngles;
    u64 m_iTeamNum, m_hPlayerPawn, m_vOldOrigin, m_iCompTeammateColor;
    u64 m_bPawnHasDefuser, m_pGameSceneNode, m_hOwnerEntity, m_vecAbsOrigin;
    u64 m_bBombPlanted, m_bBombTicking, m_bBombDefused, m_bBeingDefused;
} Offsets;
static Offsets g_off;

/* ------------------------------------------------------------ game state */
static u32  g_pid = 0;
static u64  g_client_base = 0;
/* EntityList root = *(u64*)(client.dll + dwEntityList); chunk 0 is the first
 * ListEntry block read from it. Kept separate so pawn-handle lookups index
 * the root while controller slots index chunk 0 (開發.md P0 #2). */
static u64  g_entity_list_root = 0;
static u64  g_entity_chunk0    = 0;
static u64  g_local_player = 0;
static u64  g_map_name_addr = 0;
static char g_map_name[128] = "";

static const char *const KNOWN_MAPS[] = {
    "ar_baggage", "ar_shoots_night", "ar_shoots",
    "cs_italy", "cs_office", "cs_shelter",
    "de_ancient_night", "de_ancient", "de_anubis",
    "de_boulder", "de_cache", "de_cbble", "de_debris",
    "de_dust2", "de_dust", "de_eldorado", "de_fachwerk",
    "de_inferno", "de_mirage", "de_nuke", "de_overpass",
    "de_poseidon", "de_train", "de_vertigo", "rush_001"
};
#define KNOWN_MAP_COUNT ((int)(sizeof KNOWN_MAPS / sizeof KNOWN_MAPS[0]))

#define ENTITY_SLOTS 64
#define ENTITY_STRIDE 112
#define LEVEL_HEIGHT  115.0f

/* Runtime-loaded scatter API (optional; falls back to sync reads if the
 * loaded vmm.dll predates them). */
typedef VMMDLL_SCATTER_HANDLE (*fn_Scatter_Initialize)(VMM_HANDLE, u32, u32);
typedef int (*fn_Scatter_PrepareEx)(VMMDLL_SCATTER_HANDLE, u64, u32, u8 *, u32 *);
typedef int (*fn_Scatter_ExecuteRead)(VMMDLL_SCATTER_HANDLE);
typedef int (*fn_Scatter_Clear)(VMMDLL_SCATTER_HANDLE, u32, u32); /* dwPID: 0 = keep */
typedef void (*fn_Scatter_CloseHandle)(VMMDLL_SCATTER_HANDLE);
static fn_Scatter_Initialize  p_Scatter_Init  = NULL;
static fn_Scatter_PrepareEx   p_Scatter_PrepareEx = NULL;
static fn_Scatter_ExecuteRead p_Scatter_Exec  = NULL;
static fn_Scatter_Clear       p_Scatter_Clear = NULL;
static fn_Scatter_CloseHandle p_Scatter_Close = NULL;
static VMMDLL_SCATTER_HANDLE  g_scatter = NULL;   /* lazily created, reused   */
static u32                    g_scatter_pid = 0;  /* pid g_scatter was made for */

/* ------------------------------------------------------------- web sockets */
#define MAX_CLIENTS       32
#define MAX_ACTIVE_CONNS  128
#define MAX_HTTP_FILE_SZ  (16 * 1024 * 1024)

typedef struct {
    SOCKET           sock;
    int              alive;
    int              subscribed;   /* subscribed to /topic/radar */
    char             sub_id[64];   /* STOMP subscription id chosen by the client */
    CRITICAL_SECTION send_cs;      /* serializes socket writes for this client */
} Client;
static Client g_clients[MAX_CLIENTS];
static CRITICAL_SECTION g_cs;          /* guards clients + g_latest */
static CRITICAL_SECTION g_log_cs;      /* guards stdout logging     */
static char g_latest[64 * 1024];       /* newest radar JSON payload */
static int  g_latest_len = 0;

static volatile LONG g_running = 1;
static volatile LONG g_active_conns = 0;
static SOCKET        g_listener = INVALID_SOCKET;

/* ---------------------------------------------------------------- helpers */
static void log_msg(const char *fmt, ...)
{
    SYSTEMTIME st; GetLocalTime(&st);
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    EnterCriticalSection(&g_log_cs);
    printf("[%02d:%02d:%02d.%03d] %s\n", st.wHour, st.wMinute, st.wSecond,
           st.wMilliseconds, buf);
    fflush(stdout);
    LeaveCriticalSection(&g_log_cs);
}

static char *exe_dir_of(char *out, size_t n)
{
    char path[MAX_PATH];
    GetModuleFileNameA(NULL, path, MAX_PATH);
    char *slash = strrchr(path, '\\');
    if (!slash) slash = strrchr(path, '/');
    if (slash) { size_t len = (size_t)(slash - path); if (len >= n) len = n - 1;
                 memcpy(out, path, len); out[len] = 0; }
    else out[0] = 0;
    return out;
}

static int read_text_file(const char *path, char *buf, size_t cap)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    size_t n = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[n] = 0;
    return (int)n;
}

/* ------------------------------------------------------- offsets.json load */
static u64 parse_hex_value(const char *json, const char *key)
{
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return 0;
    p += strlen(pat);
    while (*p && *p != ':') p++;
    if (!*p) return 0;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '"') p++;
    if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    return (u64)strtoull(p, NULL, 16);
}

static int load_offsets(void)
{
    char buf[4096];
    int n = read_text_file(g_offsets_path, buf, sizeof buf);
    if (n < 0) { log_msg("[!] cannot read %s", g_offsets_path); return -1; }
    g_off.dwLocalPlayerPawn    = parse_hex_value(buf, "dwLocalPlayerPawn");
    g_off.dwEntityList         = parse_hex_value(buf, "dwEntityList");
    g_off.dwGameTypes          = parse_hex_value(buf, "dwGameTypes");
    g_off.dwGlobalVars         = parse_hex_value(buf, "dwGlobalVars");
    g_off.dwPlantedC4          = parse_hex_value(buf, "dwPlantedC4");
    g_off.dwWeaponC4           = parse_hex_value(buf, "dwWeaponC4");
    g_off.dwGameRules          = parse_hex_value(buf, "dwGameRules");
    g_off.m_iHealth            = parse_hex_value(buf, "m_iHealth");
    g_off.m_iPawnArmor         = parse_hex_value(buf, "m_iPawnArmor");
    g_off.m_lifeState          = parse_hex_value(buf, "m_lifeState");
    g_off.m_angEyeAngles       = parse_hex_value(buf, "m_angEyeAngles");
    g_off.m_iTeamNum           = parse_hex_value(buf, "m_iTeamNum");
    g_off.m_hPlayerPawn        = parse_hex_value(buf, "m_hPlayerPawn");
    g_off.m_vOldOrigin         = parse_hex_value(buf, "m_vOldOrigin");
    g_off.m_iCompTeammateColor = parse_hex_value(buf, "m_iCompTeammateColor");
    g_off.m_bPawnHasDefuser    = parse_hex_value(buf, "m_bPawnHasDefuser");
    g_off.m_pGameSceneNode     = parse_hex_value(buf, "m_pGameSceneNode");
    g_off.m_hOwnerEntity       = parse_hex_value(buf, "m_hOwnerEntity");
    g_off.m_vecAbsOrigin       = parse_hex_value(buf, "m_vecAbsOrigin");
    g_off.m_bBombPlanted       = parse_hex_value(buf, "m_bBombPlanted");
    g_off.m_bBombTicking       = parse_hex_value(buf, "m_bBombTicking");
    g_off.m_bBombDefused       = parse_hex_value(buf, "m_bBombDefused");
    g_off.m_bBeingDefused      = parse_hex_value(buf, "m_bBeingDefused");
    log_msg("[+] Read offsets.json file from %s", g_offsets_path);
    return 0;
}

/* ------------------------------------------------------------- vmm loading */
static int vmm_load_library(void)
{
    char path[MAX_PATH + 32];
    snprintf(path, sizeof path, "%s\\vmm.dll", g_exe_dir);
    g_vmm_lib = LoadLibraryA(path);
    if (!g_vmm_lib) g_vmm_lib = LoadLibraryA("vmm.dll");
    if (!g_vmm_lib) { log_msg("[!] vmm.dll not found (looked in %s)", g_exe_dir); return -1; }
    p_Initialize   = (fn_Initialize)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_Initialize");
    p_Close        = (fn_Close)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_Close");
    p_MemFree      = (fn_MemFree)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_MemFree");
    p_ConfigSet    = (fn_ConfigSet)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_ConfigSet");
    p_PidGetFromName = (fn_PidGetFromName)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_PidGetFromName");
    p_MapModule    = (fn_Map_GetModuleFromNameU)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_Map_GetModuleFromNameU");
    p_MemReadEx    = (fn_MemReadEx)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_MemReadEx");
    if (!p_Initialize || !p_MemFree || !p_ConfigSet || !p_PidGetFromName ||
        !p_MapModule || !p_MemReadEx) {
        log_msg("[!] vmm.dll missing required exports"); return -1;
    }
    /* Scatter API is optional: older vmm.dll builds may lack it, in which
     * case the game loop falls back to synchronous per-field reads. */
    p_Scatter_Init       = (fn_Scatter_Initialize)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_Scatter_Initialize");
    p_Scatter_PrepareEx  = (fn_Scatter_PrepareEx)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_Scatter_PrepareEx");
    p_Scatter_Exec       = (fn_Scatter_ExecuteRead)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_Scatter_ExecuteRead");
    p_Scatter_Clear      = (fn_Scatter_Clear)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_Scatter_Clear");
    p_Scatter_Close      = (fn_Scatter_CloseHandle)(void *)GetProcAddress(g_vmm_lib, "VMMDLL_Scatter_CloseHandle");
    if (!p_Scatter_Init || !p_Scatter_PrepareEx || !p_Scatter_Exec ||
        !p_Scatter_Clear || !p_Scatter_Close) {
        log_msg("[!] vmm.dll lacks scatter API - using synchronous reads");
        p_Scatter_Init = NULL;
        p_Scatter_PrepareEx = NULL;
        p_Scatter_Exec = NULL;
        p_Scatter_Clear = NULL;
        p_Scatter_Close = NULL;
    }
    return 0;
}

static int file_exists(const char *path)
{
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static int vmm_ensure(void)
{
    if (g_vmm) return 1;
    if (!g_vmm_lib && vmm_load_library() < 0) return -1;
    /* Only pass -memmap when the file actually exists (working directory or
     * exe directory); otherwise let MemProcFS auto-detect the mapping so a
     * missing memmap.txt cannot break initialization. */
    char memmap_path[MAX_PATH + 32];
    const char *memmap = NULL;
    if (file_exists("memmap.txt")) {
        memmap = "memmap.txt";
    } else {
        snprintf(memmap_path, sizeof memmap_path, "%s\\memmap.txt", g_exe_dir);
        if (file_exists(memmap_path)) memmap = memmap_path;
    }
    const char *argv[6];
    int argc = 0;
    argv[argc++] = "";
    argv[argc++] = "-device";
    argv[argc++] = g_device;
    if (memmap) { argv[argc++] = "-memmap"; argv[argc++] = memmap; }
    g_vmm = p_Initialize(argc, argv);
    if (!g_vmm) {
        static int init_warned = 0;
        if (!init_warned) {
            log_msg("[!] VMMDLL_Initialize failed (device=%s) - DMA card not detected, retrying", g_device);
            init_warned = 1;
        }
        g_vmm = NULL; return -1;
    }
    p_ConfigSet(g_vmm, VMMDLL_OPT_REFRESH_FREQ_FAST, 1);
    log_msg("[+] MemProcFS initialized (device=%s%s%s)", g_device,
            memmap ? " memmap=" : "", memmap ? memmap : "");
    return 1;
}

/* ------------------------------------------------------------- mem reads */
/* flags: VMMDLL_HOT_FLAGS for hot data, 0 for cold (cached) data. */
static int mem_read_f(u64 addr, void *buf, u32 size, u32 flags)
{
    u32 got = 0;
    if (!g_pid || !g_vmm) return 0;
    if (!p_MemReadEx(g_vmm, g_pid, addr, (u8 *)buf, size, &got, flags)) return 0;
    return got == (u32)size;
}
static int mem_read(u64 addr, void *buf, u32 size)
{
    return mem_read_f(addr, buf, size, VMMDLL_HOT_FLAGS);
}
/* Merged read of a contiguous float[3] (x, y, z); returns 0 on success. */
static int read_vec3(u64 addr, float out[3])
{
    return mem_read_f(addr, out, 12, VMMDLL_HOT_FLAGS);
}
static u64 rd64(u64 addr)
{
    u64 v = 0;
    if (!mem_read(addr, &v, 8)) return 0;
    return v;
}
static u8 rd8(u64 addr)
{
    u8 v = 0;
    if (!mem_read(addr, &v, 1)) return 0;
    return v;
}
static int rd32(u64 addr)
{
    int v = 0;
    if (!mem_read(addr, &v, 4)) return 0;
    return v;
}
static float rdf32(u64 addr)
{
    float v = 0;
    if (!mem_read(addr, &v, 4)) return 0.0f;
    return v;
}
/* Hot read (no-cache): map-name strings can be overwritten at the same VA. */
static int rd_string_hot(u64 addr, char *out, size_t cap)
{
    char tmp[128];
    u32 got = 0;
    if (!out || cap == 0) return -1;
    if (cap > sizeof tmp) cap = sizeof tmp;
    if (!g_pid || !g_vmm) { out[0] = 0; return -1; }
    if (!p_MemReadEx(g_vmm, g_pid, addr, (u8 *)tmp, (u32)cap - 1, &got, VMMDLL_HOT_FLAGS)) { out[0] = 0; return -1; }
    if (got >= sizeof tmp) got = sizeof tmp - 1;
    tmp[got] = 0;
    strncpy(out, tmp, cap); out[cap - 1] = 0;
    return 0;
}

/* --------------------------------------------------------- map name logic */
static int is_map_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

/* Find a KNOWN_MAPS entry inside s as a whole token: the character before
 * and after the match must not be alphanumeric/underscore, so "de_" or a
 * truncated prefix can never match. Handles strings that carry a path or
 * extension (e.g. "maps/de_mirage.vpk"). Returns the canonical name. */
static const char *match_known_map(const char *s)
{
    if (!s || !*s) return NULL;
    size_t slen = strlen(s);
    for (int i = 0; i < KNOWN_MAP_COUNT; i++) {
        const char *m = KNOWN_MAPS[i];
        size_t mlen = strlen(m);
        const char *p = s;
        while ((p = strstr(p, m)) != NULL) {
            size_t off = (size_t)(p - s);
            int left_ok  = (off == 0) || !is_map_char(p[-1]);
            int right_ok = (off + mlen >= slen) || !is_map_char(p[mlen]);
            if (left_ok && right_ok) return m;
            p += mlen;
        }
    }
    return NULL;
}

/* ------------------------------------------------------- game state update */
#define REVALIDATE_THRESHOLD 10
static int g_empty_frames = 0;
static int g_revalidate = 0;   /* set after REVALIDATE_THRESHOLD empty frames */

/* Resolve cs2.exe pid + client.dll base once and cache them. Re-resolving
 * walks the whole module table, so it only happens on (re)connect or after
 * repeated empty/failed frames. Dynamic pointers (dwLocalPlayerPawn,
 * dwEntityList, dwGlobalVars) are refreshed per-frame or 1Hz rather than
 * cached across respawns/map changes. Returns 0 on success. */
static int resolve_module(void)
{
    if (!g_vmm) return -1;
    if (!g_pid) {
        u32 pid = 0;
        if (!p_PidGetFromName(g_vmm, "cs2.exe", &pid) || !pid) return -1;
        g_pid = pid;
        log_msg("[+] cs2.exe found (pid=%u)", (unsigned)pid);
    }
    PVMMDLL_MAP_MODULEENTRY entry = NULL;
    if (!p_MapModule(g_vmm, g_pid, "client.dll", (void **)&entry, 0) || !entry) {
        g_pid = 0; g_client_base = 0;
        g_entity_list_root = 0; g_entity_chunk0 = 0;
        g_local_player = 0; g_map_name_addr = 0;
        return -1;
    }
    u64 base = entry->vaBase;
    p_MemFree(entry);
    g_client_base = base;
    if (!base) {
        g_pid = 0;
        g_entity_list_root = 0; g_entity_chunk0 = 0;
        g_local_player = 0; g_map_name_addr = 0;
        return -1;
    }

    /* Best-effort initial population; dynamic pointers are refreshed live. */
    u64 root = rd64(g_client_base + g_off.dwEntityList);
    g_entity_list_root = root;
    g_entity_chunk0 = root ? rd64(root + 16) : 0;
    g_local_player = rd64(g_client_base + g_off.dwLocalPlayerPawn);
    g_map_name_addr = rd64(g_client_base + g_off.dwGlobalVars);
    return 0;
}

static int game_refresh(void)
{
    if (!g_vmm) return -1;
    if (g_pid && g_client_base)
        return 0; /* cached: skip the module-table walk */
    return resolve_module();
}

/* Read the map-name string from GlobalVars; called at most ~1x/second by
 * the game loop (map switches are a low-frequency event). Re-reads
 * dwGlobalVars so a map reload never uses a stale pointer. */
static void read_map_name(void)
{
    char raw[128];
    g_map_name_addr = g_client_base ? rd64(g_client_base + g_off.dwGlobalVars) : 0;
    u64 p = g_map_name_addr ? rd64(g_map_name_addr + GLOBALVARS_MAPNAME_OFFSET) : 0;
    raw[0] = 0;
    if (p) rd_string_hot(p, raw, sizeof raw);
    /* trim */
    char *a = raw, *b = raw + strlen(raw);
    while (a < b && (*a == ' ' || *a == '\t' || *a == '\r' || *a == '\n')) a++;
    while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r' || b[-1] == '\n')) b--;
    *b = 0;
    memmove(raw, a, (size_t)(b - a) + 1);
    const char *canon = match_known_map(raw);
    if (canon) strcpy(g_map_name, canon);
    else strcpy(g_map_name, "undefined");
}

/* ---------------------------------------------------------- JSON building */
typedef struct { char *buf; size_t cap; size_t len; } StrBuf;

static void sb_init(StrBuf *s, size_t cap)
{
    s->cap = cap; s->len = 0; s->buf = (char *)malloc(cap);
    if (s->buf) s->buf[0] = 0;
}
static void sb_append(StrBuf *s, const char *fmt, ...)
{
    if (!s->buf || s->len + 1 >= s->cap) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(s->buf + s->len, s->cap - s->len, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if ((size_t)n >= s->cap - s->len) s->len = s->cap - 1;
    else s->len += (size_t)n;
}

static double finite_d(float v)
{
    return isfinite(v) ? (double)v : 0.0;
}

static void json_escape(StrBuf *s, const char *str)
{
    sb_append(s, "\"");
    for (const char *p = str; *p; p++) {
        if (*p == '"' || *p == '\\') sb_append(s, "\\%c", *p);
        else if ((u8)*p < 0x20) sb_append(s, "\\u%04x", (u8)*p);
        else sb_append(s, "%c", *p);
    }
    sb_append(s, "\"");
}

static int know_map_flag(void)
{
    if (!g_map_name[0]) return 0;
    for (int i = 0; i < KNOWN_MAP_COUNT; i++)
        if (strcmp(g_map_name, KNOWN_MAPS[i]) == 0) return 1;
    return 0;
}

/* ------------------------------------------------------ scatter pipeline */
/* Reusable per-frame scratch (開發.md P0 #3). Buffers handed to
 * VMMDLL_Scatter_PrepareEx must stay valid until Scatter_Clear/CloseHandle,
 * so every read buffer lives inside this static struct; each round calls
 * Scatter_Clear(g_scatter, g_pid, VMMDLL_HOT_FLAGS) and resets the arena. */
#define SCATTER_ARENA_SZ (32 * 1024)
#define MAX_ROUND_READS  512
#define SCATTER_BAD_OFF  0xFFFFFFFFu

typedef struct {
    u64   ent[ENTITY_SLOTS];          /* controller pointers (round 1)      */
    u32   handle[ENTITY_SLOTS];       /* m_hPlayerPawn as u32 (round 2)     */
    int   valid[ENTITY_SLOTS];        /* handle present and non-invalid     */
    u32   mid_chunk[ENTITY_SLOTS];    /* chunk index per entity             */
    int   have_pawn[ENTITY_SLOTS];    /* pawn pointer resolved              */
    u64   mid[ENTITY_SLOTS];
    u64   pawn[ENTITY_SLOTS];
    int   team[ENTITY_SLOTS];
    int   color[ENTITY_SLOTS];
    int   has_defuser[ENTITY_SLOTS];
    float origin[ENTITY_SLOTS][3];
    int   health[ENTITY_SLOTS];
    int   armor[ENTITY_SLOTS];
    int   life[ENTITY_SLOTS];
    float eye_yaw[ENTITY_SLOTS];
    /* local player state, hoisted out of the slot loop (read once/frame) */
    float local_origin[3];
    float local_eye_yaw;
    int   local_team;
    /* per-round arena + pcbRead tracking */
    u32   arena_used;
    u32   read_count;
    u32   cb_read[MAX_ROUND_READS];
    u32   off_team[ENTITY_SLOTS], idx_team[ENTITY_SLOTS];
    u32   off_color[ENTITY_SLOTS], idx_color[ENTITY_SLOTS];
    u32   off_handle[ENTITY_SLOTS], idx_handle[ENTITY_SLOTS];
    u32   off_defuser[ENTITY_SLOTS], idx_defuser[ENTITY_SLOTS];
    u32   off_mid_chunk[64], idx_mid_chunk[64];
    u32   off_pawn[ENTITY_SLOTS], idx_pawn[ENTITY_SLOTS];
    u32   off_org[ENTITY_SLOTS], idx_org[ENTITY_SLOTS];
    u32   off_yaw[ENTITY_SLOTS], idx_yaw[ENTITY_SLOTS];
    u32   off_hp[ENTITY_SLOTS], idx_hp[ENTITY_SLOTS];
    u32   off_arm[ENTITY_SLOTS], idx_arm[ENTITY_SLOTS];
    u32   off_life[ENTITY_SLOTS], idx_life[ENTITY_SLOTS];
    u8    arena[SCATTER_ARENA_SZ];    /* reusable scatter output buffers */
} FrameScratch;
static FrameScratch g_scr;

static int scatter_api_ok(void)
{
    return p_Scatter_Init && p_Scatter_PrepareEx && p_Scatter_Exec &&
           p_Scatter_Clear && p_Scatter_Close;
}

/* Create (or re-create for a new pid) the reusable scatter handle. */
static int scatter_ready(void)
{
    if (g_scatter && g_scatter_pid == g_pid) return 1;
    if (g_scatter) { p_Scatter_Close(g_scatter); g_scatter = NULL; }
    g_scatter = p_Scatter_Init(g_vmm, g_pid, VMMDLL_HOT_FLAGS);
    g_scatter_pid = g_scatter ? g_pid : 0;
    return g_scatter != NULL;
}

static u32 arena_alloc(u32 n)
{
    u32 off = (g_scr.arena_used + 3u) & ~3u;
    if (off + n > SCATTER_ARENA_SZ) return SCATTER_BAD_OFF;
    g_scr.arena_used = off + n;
    return off;
}

static int sc_begin_round(void)
{
    if (!p_Scatter_Clear(g_scatter, g_pid, VMMDLL_HOT_FLAGS)) return 0;
    g_scr.arena_used = 0;
    g_scr.read_count = 0;
    return 1;
}

static int sc_prep(u64 va, u32 cb, u32 *out_off, u32 *out_idx)
{
    if (g_scr.read_count >= MAX_ROUND_READS) return 0;
    u32 off = arena_alloc(cb);
    if (off == SCATTER_BAD_OFF) return 0;
    memset(g_scr.arena + off, 0, cb);
    u32 idx = g_scr.read_count++;
    g_scr.cb_read[idx] = 0;
    if (!p_Scatter_PrepareEx(g_scatter, va, cb, g_scr.arena + off, &g_scr.cb_read[idx]))
        return 0;
    *out_off = off;
    *out_idx = idx;
    return 1;
}

static void record_empty_frame(void)
{
    if (++g_empty_frames >= REVALIDATE_THRESHOLD) g_revalidate = 1;
}

/* Gather one frame through the 5-round scatter pipeline (Clear between rounds):
 *   R1: dynamic dwEntityList + dwLocalPlayerPawn + chunk0 slots[1..64] + local state
 *   R2: per-controller individual 4-byte reads (team, color, u32 handle)
 *   R3: deduped mid pointers for chunk indices 0..63
 *   R4: pawn pointers
 *   R5: pawn origin (12-byte merged) + eye yaw + health + armor + lifeState
 * Returns 1 on success (results in g_scr), 0 on API failure (caller falls back
 * to synchronous reads). */
static int gather_frame_scatter(void)
{
    if (!scatter_ready()) return 0;

    for (int i = 0; i < ENTITY_SLOTS; i++) {
        g_scr.ent[i] = 0;
        g_scr.valid[i] = 0;
        g_scr.have_pawn[i] = 0;
        g_scr.pawn[i] = 0;
    }

    /* ---- Round 1 ---- */
    if (!sc_begin_round()) return 0;
    u64 prev_root   = g_entity_list_root;
    u64 prev_chunk0 = g_entity_chunk0;
    u64 prev_lp     = g_local_player;

    u32 off_root = SCATTER_BAD_OFF, idx_root = SCATTER_BAD_OFF;
    u32 off_lp   = SCATTER_BAD_OFF, idx_lp   = SCATTER_BAD_OFF;
    u32 off_ctrl = SCATTER_BAD_OFF, idx_ctrl = SCATTER_BAD_OFF;
    u32 off_lo   = SCATTER_BAD_OFF, idx_lo   = SCATTER_BAD_OFF;
    u32 off_ly   = SCATTER_BAD_OFF, idx_ly   = SCATTER_BAD_OFF;
    u32 off_lt   = SCATTER_BAD_OFF, idx_lt   = SCATTER_BAD_OFF;

    if (!sc_prep(g_client_base + g_off.dwEntityList, 8, &off_root, &idx_root)) return 0;
    if (!sc_prep(g_client_base + g_off.dwLocalPlayerPawn, 8, &off_lp, &idx_lp)) return 0;
    if (prev_chunk0) {
        /* Read slots 1..64 starting at +ENTITY_STRIDE so i=0..63 never reads OOB. */
        if (!sc_prep(prev_chunk0 + ENTITY_STRIDE, ENTITY_SLOTS * ENTITY_STRIDE, &off_ctrl, &idx_ctrl))
            return 0;
    }
    if (prev_lp) {
        if (!sc_prep(prev_lp + g_off.m_vOldOrigin, 12, &off_lo, &idx_lo)) return 0;
        if (!sc_prep(prev_lp + g_off.m_angEyeAngles + 4, 4, &off_ly, &idx_ly)) return 0;
        if (!sc_prep(prev_lp + g_off.m_iTeamNum, 4, &off_lt, &idx_lt)) return 0;
    }
    if (!p_Scatter_Exec(g_scatter)) return 0;

    u64 new_root = 0;
    if (g_scr.cb_read[idx_root] == 8)
        memcpy(&new_root, g_scr.arena + off_root, 8);
    if (!new_root) {
        g_entity_list_root = 0;
        g_entity_chunk0 = 0;
        record_empty_frame();
        return 1;
    }

    u64 new_lp = 0;
    if (g_scr.cb_read[idx_lp] == 8)
        memcpy(&new_lp, g_scr.arena + off_lp, 8);

    /* Extract Round 1 local-player fields BEFORE arena could be reused below. */
    int have_r1_local = 0;
    if (new_lp && new_lp == prev_lp && prev_lp) {
        if (idx_lo != SCATTER_BAD_OFF && g_scr.cb_read[idx_lo] == 12)
            memcpy(g_scr.local_origin, g_scr.arena + off_lo, 12);
        else
            memset(g_scr.local_origin, 0, sizeof g_scr.local_origin);
        float fy = 0;
        if (idx_ly != SCATTER_BAD_OFF && g_scr.cb_read[idx_ly] == 4)
            memcpy(&fy, g_scr.arena + off_ly, 4);
        g_scr.local_eye_yaw = fy;
        int it = 0;
        if (idx_lt != SCATTER_BAD_OFF && g_scr.cb_read[idx_lt] == 4)
            memcpy(&it, g_scr.arena + off_lt, 4);
        g_scr.local_team = it;
        have_r1_local = 1;
    }

    if (new_root != prev_root || !prev_chunk0 ||
        idx_ctrl == SCATTER_BAD_OFF || g_scr.cb_read[idx_ctrl] != ENTITY_SLOTS * ENTITY_STRIDE) {
        g_entity_list_root = new_root;
        g_entity_chunk0 = rd64(new_root + 16);
        if (!g_entity_chunk0) {
            record_empty_frame();
            return 1;
        }
        if (!mem_read(g_entity_chunk0 + ENTITY_STRIDE, g_scr.arena, ENTITY_SLOTS * ENTITY_STRIDE)) {
            record_empty_frame();
            return 1;
        }
        off_ctrl = 0;
    }

    int any_ent = 0;
    for (int i = 0; i < ENTITY_SLOTS; i++) {
        u64 v = 0;
        memcpy(&v, g_scr.arena + off_ctrl + (u64)i * ENTITY_STRIDE, 8);
        g_scr.ent[i] = v;
        if (v) any_ent = 1;
    }
    if (!any_ent) {
        record_empty_frame();
        return 1;
    }
    g_empty_frames = 0;

    g_local_player = new_lp;
    if (!new_lp) {
        memset(g_scr.local_origin, 0, sizeof g_scr.local_origin);
        g_scr.local_eye_yaw = 0.0f;
        g_scr.local_team = 0;
    } else if (!have_r1_local) {
        /* LocalPlayerPawn changed (spawn/round transition): read once synchronously. */
        if (!read_vec3(new_lp + g_off.m_vOldOrigin, g_scr.local_origin))
            memset(g_scr.local_origin, 0, sizeof g_scr.local_origin);
        g_scr.local_eye_yaw = rdf32(new_lp + g_off.m_angEyeAngles + 4);
        g_scr.local_team    = rd32(new_lp + g_off.m_iTeamNum);
    }

    /* ---- Round 2: individual controller fields (no wide span merge) ---- */
    if (!sc_begin_round()) return 0;
    for (int i = 0; i < ENTITY_SLOTS; i++) {
        g_scr.off_team[i]    = SCATTER_BAD_OFF; g_scr.idx_team[i]    = SCATTER_BAD_OFF;
        g_scr.off_color[i]   = SCATTER_BAD_OFF; g_scr.idx_color[i]   = SCATTER_BAD_OFF;
        g_scr.off_handle[i]  = SCATTER_BAD_OFF; g_scr.idx_handle[i]  = SCATTER_BAD_OFF;
        g_scr.off_defuser[i] = SCATTER_BAD_OFF; g_scr.idx_defuser[i] = SCATTER_BAD_OFF;
        g_scr.has_defuser[i] = 0;
        if (!g_scr.ent[i]) continue;
        if (!sc_prep(g_scr.ent[i] + g_off.m_iTeamNum, 4, &g_scr.off_team[i], &g_scr.idx_team[i])) return 0;
        if (!sc_prep(g_scr.ent[i] + g_off.m_iCompTeammateColor, 4, &g_scr.off_color[i], &g_scr.idx_color[i])) return 0;
        if (!sc_prep(g_scr.ent[i] + g_off.m_hPlayerPawn, 4, &g_scr.off_handle[i], &g_scr.idx_handle[i])) return 0;
        if (g_off.m_bPawnHasDefuser) {
            if (!sc_prep(g_scr.ent[i] + g_off.m_bPawnHasDefuser, 1, &g_scr.off_defuser[i], &g_scr.idx_defuser[i])) return 0;
        }
    }
    if (g_scr.read_count == 0) return 1;
    if (!p_Scatter_Exec(g_scatter)) return 0;

    u8  chunk_seen[64];
    memset(chunk_seen, 0, sizeof chunk_seen);
    u32 chunk_list[64];
    int n_chunks = 0;
    for (int i = 0; i < ENTITY_SLOTS; i++) {
        if (!g_scr.ent[i]) continue;
        int team = 0, color = 0; u32 h = 0;
        if (g_scr.cb_read[g_scr.idx_team[i]] == 4)
            memcpy(&team, g_scr.arena + g_scr.off_team[i], 4);
        if (g_scr.cb_read[g_scr.idx_color[i]] == 4)
            memcpy(&color, g_scr.arena + g_scr.off_color[i], 4);
        if (g_scr.cb_read[g_scr.idx_handle[i]] == 4)
            memcpy(&h, g_scr.arena + g_scr.off_handle[i], 4);
        if (g_scr.idx_defuser[i] != SCATTER_BAD_OFF && g_scr.cb_read[g_scr.idx_defuser[i]] == 1)
            g_scr.has_defuser[i] = (g_scr.arena[g_scr.off_defuser[i]] != 0);
        g_scr.team[i] = team;
        g_scr.color[i] = color;
        g_scr.handle[i] = h;
        if (h && h != 0xFFFFFFFFu) {
            u32 ci = (h & 0x7FFFu) >> 9; /* 0..63 */
            g_scr.valid[i] = 1;
            g_scr.mid_chunk[i] = ci;
            if (!chunk_seen[ci]) { chunk_seen[ci] = 1; chunk_list[n_chunks++] = ci; }
        }
    }
    if (n_chunks == 0) return 1;

    /* ---- Round 3: deduped mid chunk pointers ---- */
    if (!sc_begin_round()) return 0;
    for (int c = 0; c < 64; c++) {
        g_scr.off_mid_chunk[c] = SCATTER_BAD_OFF;
        g_scr.idx_mid_chunk[c] = SCATTER_BAD_OFF;
    }
    for (int c = 0; c < n_chunks; c++) {
        u32 ci = chunk_list[c];
        if (!sc_prep(g_entity_list_root + 16 + (u64)ci * 8, 8,
                     &g_scr.off_mid_chunk[ci], &g_scr.idx_mid_chunk[ci]))
            return 0;
    }
    if (!p_Scatter_Exec(g_scatter)) return 0;
    for (int i = 0; i < ENTITY_SLOTS; i++) {
        g_scr.mid[i] = 0;
        if (!g_scr.valid[i]) continue;
        u32 ci = g_scr.mid_chunk[i];
        u64 m = 0;
        if (g_scr.off_mid_chunk[ci] != SCATTER_BAD_OFF &&
            g_scr.cb_read[g_scr.idx_mid_chunk[ci]] == 8) {
            memcpy(&m, g_scr.arena + g_scr.off_mid_chunk[ci], 8);
        }
        g_scr.mid[i] = m;
    }

    /* ---- Round 4: pawn pointers ---- */
    if (!sc_begin_round()) return 0;
    for (int i = 0; i < ENTITY_SLOTS; i++) {
        g_scr.pawn[i] = 0;
        g_scr.off_pawn[i] = SCATTER_BAD_OFF;
        g_scr.idx_pawn[i] = SCATTER_BAD_OFF;
        if (!g_scr.valid[i] || !g_scr.mid[i]) continue;
        if (!sc_prep(g_scr.mid[i] + (u64)(g_scr.handle[i] & 511) * ENTITY_STRIDE, 8,
                     &g_scr.off_pawn[i], &g_scr.idx_pawn[i]))
            return 0;
    }
    if (g_scr.read_count == 0) return 1;
    if (!p_Scatter_Exec(g_scatter)) return 0;
    int any_pawn = 0;
    for (int i = 0; i < ENTITY_SLOTS; i++) {
        if (!g_scr.valid[i] || g_scr.off_pawn[i] == SCATTER_BAD_OFF) continue;
        u64 p = 0;
        if (g_scr.cb_read[g_scr.idx_pawn[i]] == 8)
            memcpy(&p, g_scr.arena + g_scr.off_pawn[i], 8);
        g_scr.pawn[i] = p;
        g_scr.have_pawn[i] = (p != 0);
        if (p) any_pawn = 1;
    }
    if (!any_pawn) return 1;

    /* ---- Round 5: pawn attributes (individual fields + 12B Vec3 origin) ---- */
    if (!sc_begin_round()) return 0;
    for (int i = 0; i < ENTITY_SLOTS; i++) {
        g_scr.off_org[i]  = SCATTER_BAD_OFF; g_scr.idx_org[i]  = SCATTER_BAD_OFF;
        g_scr.off_yaw[i]  = SCATTER_BAD_OFF; g_scr.idx_yaw[i]  = SCATTER_BAD_OFF;
        g_scr.off_hp[i]   = SCATTER_BAD_OFF; g_scr.idx_hp[i]   = SCATTER_BAD_OFF;
        g_scr.off_arm[i]  = SCATTER_BAD_OFF; g_scr.idx_arm[i]  = SCATTER_BAD_OFF;
        g_scr.off_life[i] = SCATTER_BAD_OFF; g_scr.idx_life[i] = SCATTER_BAD_OFF;
        if (!g_scr.have_pawn[i]) continue;
        if (!sc_prep(g_scr.pawn[i] + g_off.m_vOldOrigin, 12, &g_scr.off_org[i], &g_scr.idx_org[i])) return 0;
        if (!sc_prep(g_scr.pawn[i] + g_off.m_angEyeAngles + 4, 4, &g_scr.off_yaw[i], &g_scr.idx_yaw[i])) return 0;
        if (!sc_prep(g_scr.pawn[i] + g_off.m_iHealth, 4, &g_scr.off_hp[i], &g_scr.idx_hp[i])) return 0;
        if (!sc_prep(g_scr.pawn[i] + g_off.m_iPawnArmor, 4, &g_scr.off_arm[i], &g_scr.idx_arm[i])) return 0;
        if (!sc_prep(g_scr.pawn[i] + g_off.m_lifeState, 4, &g_scr.off_life[i], &g_scr.idx_life[i])) return 0;
    }
    if (g_scr.read_count == 0) return 1;
    if (!p_Scatter_Exec(g_scatter)) return 0;
    for (int i = 0; i < ENTITY_SLOTS; i++) {
        if (!g_scr.have_pawn[i]) continue;
        if (g_scr.cb_read[g_scr.idx_org[i]] == 12)
            memcpy(g_scr.origin[i], g_scr.arena + g_scr.off_org[i], 12);
        else
            memset(g_scr.origin[i], 0, sizeof g_scr.origin[i]);
        float fy = 0;
        if (g_scr.cb_read[g_scr.idx_yaw[i]] == 4)
            memcpy(&fy, g_scr.arena + g_scr.off_yaw[i], 4);
        g_scr.eye_yaw[i] = fy;
        int v = 0;
        if (g_scr.cb_read[g_scr.idx_hp[i]] == 4)
            memcpy(&v, g_scr.arena + g_scr.off_hp[i], 4);
        g_scr.health[i] = v;
        v = 0;
        if (g_scr.cb_read[g_scr.idx_arm[i]] == 4)
            memcpy(&v, g_scr.arena + g_scr.off_arm[i], 4);
        g_scr.armor[i] = v;
        v = 0;
        if (g_scr.cb_read[g_scr.idx_life[i]] == 4)
            memcpy(&v, g_scr.arena + g_scr.off_life[i], 4);
        g_scr.life[i] = v;
    }
    return 1;
}

enum { C4_NONE = 0, C4_CARRIED = 1, C4_DROPPED = 2, C4_PLANTED = 3 };
typedef struct {
    int   state;
    u64   carrier_pawn;
    float origin[3];
    int   ticking;
    int   being_defused;
} C4State;
static C4State g_c4;

/* Resolve C4 state (planted -> carried -> dropped). */
static void read_c4_state(void)
{
    memset(&g_c4, 0, sizeof g_c4);
    if (!g_client_base || !g_entity_list_root) return;

    u64 rules = g_off.dwGameRules ? rd64(g_client_base + g_off.dwGameRules) : 0;
    int planted_flag = (rules && g_off.m_bBombPlanted) ? (rd8(rules + g_off.m_bBombPlanted) != 0) : 0;
    if (planted_flag && g_off.dwPlantedC4 && g_off.m_pGameSceneNode && g_off.m_vecAbsOrigin) {
        u64 p1 = rd64(g_client_base + g_off.dwPlantedC4);
        u64 pc4 = p1 ? rd64(p1) : 0;
        if (pc4) {
            int defused = g_off.m_bBombDefused ? (rd8(pc4 + g_off.m_bBombDefused) != 0) : 0;
            u64 node = rd64(pc4 + g_off.m_pGameSceneNode);
            if (!defused && node && read_vec3(node + g_off.m_vecAbsOrigin, g_c4.origin) &&
                (g_c4.origin[0] != 0.0f || g_c4.origin[1] != 0.0f || g_c4.origin[2] != 0.0f)) {
                g_c4.state = C4_PLANTED;
                g_c4.ticking = g_off.m_bBombTicking ? (rd8(pc4 + g_off.m_bBombTicking) != 0) : 1;
                g_c4.being_defused = g_off.m_bBeingDefused ? (rd8(pc4 + g_off.m_bBeingDefused) != 0) : 0;
                return;
            }
        }
    }

    if (g_off.dwWeaponC4 && g_off.m_hOwnerEntity) {
        u64 w1 = rd64(g_client_base + g_off.dwWeaponC4);
        u64 wc4 = w1 ? rd64(w1) : 0;
        if (wc4) {
            u32 owner_h = (u32)rd32(wc4 + g_off.m_hOwnerEntity);
            if (owner_h && owner_h != 0xFFFFFFFFu) {
                u64 mid = rd64(g_entity_list_root + 16 + ((u64)((owner_h & 0x7FFFu) >> 9)) * 8);
                u64 cp = mid ? rd64(mid + (u64)(owner_h & 511) * ENTITY_STRIDE) : 0;
                if (cp) {
                    g_c4.state = C4_CARRIED;
                    g_c4.carrier_pawn = cp;
                    return;
                }
            } else if (g_off.m_pGameSceneNode && g_off.m_vecAbsOrigin) {
                u64 node = rd64(wc4 + g_off.m_pGameSceneNode);
                if (node && read_vec3(node + g_off.m_vecAbsOrigin, g_c4.origin) &&
                    (g_c4.origin[0] != 0.0f || g_c4.origin[1] != 0.0f || g_c4.origin[2] != 0.0f)) {
                    g_c4.state = C4_DROPPED;
                }
            }
        }
    }
}

/* Shared CS2 world (x, y, z) -> Leaflet radar (x=origin.y, y=origin.x)
 * transform, including unknown-map rotation. */
static void transform_xy(const float org[3], int know, float local_eye_yaw,
                         float *out_x, float *out_y)
{
    /* Frontend Leaflet L.latLng(s.x/10, s.y/10) expects lat = CS2 Y (org[1])
     * and lng = CS2 X (org[0]), matching PlayerAddressUpdateThread.class. */
    float raw_x = org[1];
    float raw_y = org[0];
    if (!know) {
        float rot = local_eye_yaw - 90.0f;
        double rad = (double)rot * (3.14159265358979323846 / 180.0);
        double cs = cos(rad), sn = sin(rad);
        *out_x = (float)((double)raw_x * cs - (double)raw_y * sn);
        *out_y = (float)((double)raw_x * sn + (double)raw_y * cs);
    } else {
        *out_x = raw_x;
        *out_y = raw_y;
    }
}

/* Append one player entry to the JSON buffer. */
static void emit_entry(StrBuf *sb, int *first, u64 ent, u64 pawn,
                       int team, int health, int armor, int life, int color,
                       int has_defuser, const float org[3], float eye_yaw,
                       int know, float local_z, int local_team, float local_eye_yaw)
{
    float out_x = 0, out_y = 0;
    transform_xy(org, know, local_eye_yaw, &out_x, &out_y);
    float z = org[2];
    float yaw = 90.0f - eye_yaw;
    if (!know) yaw += (local_eye_yaw - 90.0f);
    float dz = z - local_z;
    if (dz < 0) dz = -dz;
    int alive = (life == 256);
    int is_local = (g_local_player == pawn);
    int enemy = (local_team != team);
    int same_level = dz < LEVEL_HEIGHT;
    int has_c4 = (alive && g_c4.state == C4_CARRIED && g_c4.carrier_pawn == pawn);
    int has_def = (alive && has_defuser != 0);
    if (!*first) sb_append(sb, ",");
    *first = 0;
    sb_append(sb,
        "{\"entityAddress\":%llu,\"entityPawnAddress\":%llu,"
        "\"teamId\":%d,\"health\":%d,\"armor\":%d,"
        "\"alive\":%s,\"localPlayer\":%s,\"enemy\":%s,"
        "\"hasC4\":%s,\"hasDefuser\":%s,"
        "\"x\":%g,\"y\":%g,\"z\":%g,\"zDiff\":%g,\"angles\":%g,"
        "\"sameLevel\":%s,\"compTeammateColor\":%d}",
        (u64)ent, (u64)pawn, team, health, armor,
        alive ? "true" : "false",
        is_local ? "true" : "false",
        enemy ? "true" : "false",
        has_c4 ? "true" : "false",
        has_def ? "true" : "false",
        finite_d(out_x), finite_d(out_y), finite_d(z), finite_d(z - local_z), finite_d(yaw),
        same_level ? "true" : "false", color);
}

/* Synchronous fallback path (also used when the scatter API is unavailable):
 * refreshes dynamic entity/local pointers each frame, hoists local-player
 * reads out of the loop, merges origin into 12-byte read, uses hot flags. */
static void gather_frame_sync(StrBuf *sb, int *first, int know)
{
    u64 root = g_client_base ? rd64(g_client_base + g_off.dwEntityList) : 0;
    u64 chunk0 = root ? rd64(root + 16) : 0;
    g_entity_list_root = root;
    g_entity_chunk0 = chunk0;
    g_local_player = g_client_base ? rd64(g_client_base + g_off.dwLocalPlayerPawn) : 0;
    if (!root || !chunk0) {
        memset(&g_c4, 0, sizeof g_c4);
        record_empty_frame();
        return;
    }

    read_c4_state();

    float local_origin[3] = { 0, 0, 0 };
    float local_eye_yaw = 0;
    int   local_team = 0;
    if (g_local_player) {
        if (!read_vec3(g_local_player + g_off.m_vOldOrigin, local_origin))
            memset(local_origin, 0, sizeof local_origin);
        local_eye_yaw = rdf32(g_local_player + g_off.m_angEyeAngles + 4);
        local_team = rd32(g_local_player + g_off.m_iTeamNum);
    }
    g_scr.local_eye_yaw = local_eye_yaw;

    int any_ent = 0;
    for (int i = 0; i < ENTITY_SLOTS; i++) {
        u64 ent = rd64(g_entity_chunk0 + (u64)(i + 1) * ENTITY_STRIDE);
        if (!ent) continue;
        any_ent = 1;
        u32 h = (u32)rd32(ent + g_off.m_hPlayerPawn);
        if (!h || h == 0xFFFFFFFFu) continue;
        int color = rd32(ent + g_off.m_iCompTeammateColor);
        int team  = rd32(ent + g_off.m_iTeamNum);
        int has_defuser = g_off.m_bPawnHasDefuser ? (rd8(ent + g_off.m_bPawnHasDefuser) != 0) : 0;
        u64 mid = rd64(g_entity_list_root + 16 + ((u64)((h & 0x7FFFu) >> 9)) * 8);
        if (!mid) continue;
        u64 pawn = rd64(mid + (u64)(h & 511) * ENTITY_STRIDE);
        if (!pawn) continue;
        float org[3] = { 0, 0, 0 };
        read_vec3(pawn + g_off.m_vOldOrigin, org);
        int health = rd32(pawn + g_off.m_iHealth);
        int armor  = rd32(pawn + g_off.m_iPawnArmor);
        int life   = rd32(pawn + g_off.m_lifeState);
        float eye_yaw = rdf32(pawn + g_off.m_angEyeAngles + 4);
        emit_entry(sb, first, ent, pawn, team, health, armor, life, color, has_defuser,
                   org, eye_yaw, know, local_origin[2], local_team, local_eye_yaw);
    }
    if (!any_ent) record_empty_frame();
    else g_empty_frames = 0;
}

/* One radar frame, mirroring GameDataManager.initPlayerInfo + PlayerInfo. */
static int build_radar_json(char **out, int *out_len)
{
    int know = know_map_flag();
    StrBuf sb; sb_init(&sb, 64 * 1024);
    if (!sb.buf) return -1;
    sb_append(&sb, "{\"playerList\":[");
    int first = 1;
    if (scatter_api_ok() && gather_frame_scatter()) {
        read_c4_state();
        for (int i = 0; i < ENTITY_SLOTS; i++) {
            if (!g_scr.have_pawn[i]) continue;
            emit_entry(&sb, &first, g_scr.ent[i], g_scr.pawn[i],
                       g_scr.team[i], g_scr.health[i], g_scr.armor[i], g_scr.life[i],
                       g_scr.color[i], g_scr.has_defuser[i],
                       g_scr.origin[i], g_scr.eye_yaw[i], know,
                       g_scr.local_origin[2], g_scr.local_team, g_scr.local_eye_yaw);
        }
    } else {
        gather_frame_sync(&sb, &first, know);
    }
    sb_append(&sb, "],\"objects\":[");
    if (g_c4.state == C4_DROPPED || g_c4.state == C4_PLANTED) {
        float cx = 0, cy = 0;
        transform_xy(g_c4.origin, know, g_scr.local_eye_yaw, &cx, &cy);
        sb_append(&sb,
            "{\"type\":\"c4\",\"x\":%g,\"y\":%g,\"z\":%g,"
            "\"planted\":%s,\"dropped\":%s,\"ticking\":%s,\"beingDefused\":%s}",
            finite_d(cx), finite_d(cy), finite_d(g_c4.origin[2]),
            (g_c4.state == C4_PLANTED) ? "true" : "false",
            (g_c4.state == C4_DROPPED) ? "true" : "false",
            g_c4.ticking ? "true" : "false",
            g_c4.being_defused ? "true" : "false");
    }
    sb_append(&sb, "],\"mapName\":");
    json_escape(&sb, g_map_name);
    /* note: the caller appends ,"tick":<cycle ms>} like the Java server */
    *out = sb.buf; *out_len = (int)sb.len;
    return 0;
}

/* ------------------------------------------------------------ SHA1 + base64 */
static void sha1(const u8 *msg, size_t len, u8 out[20])
{
    u32 h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    size_t new_len = ((len + 8) / 64 + 1) * 64;
    u8 *buf = (u8 *)calloc(new_len, 1);
    if (!buf) return;
    memcpy(buf, msg, len);
    buf[len] = 0x80;
    u64 bits = (u64)len * 8;
    for (int i = 0; i < 8; i++) buf[new_len - 1 - i] = (u8)(bits >> (8 * i));
    for (size_t off = 0; off < new_len; off += 64) {
        u32 w[80];
        for (int i = 0; i < 16; i++)
            w[i] = ((u32)buf[off + i * 4] << 24) | ((u32)buf[off + i * 4 + 1] << 16) |
                   ((u32)buf[off + i * 4 + 2] << 8) | (u32)buf[off + i * 4 + 3];
        for (int i = 16; i < 80; i++) {
            u32 t = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
            w[i] = (t << 1) | (t >> 31);
        }
        u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            u32 f, k;
            if (i < 20)      { f = (b & c) | (~b & d);        k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d;                 k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else             { f = b ^ c ^ d;                 k = 0xCA62C1D6; }
            u32 tmp = ((a << 5) | (a >> 27)) + f + e + k + w[i];
            e = d; d = c; c = (b << 30) | (b >> 2); b = a; a = tmp;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (int i = 0; i < 5; i++) {
        out[i * 4]     = (u8)(h[i] >> 24);
        out[i * 4 + 1] = (u8)(h[i] >> 16);
        out[i * 4 + 2] = (u8)(h[i] >> 8);
        out[i * 4 + 3] = (u8)h[i];
    }
    free(buf);
}

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static void base64(const u8 *in, size_t len, char *out)
{
    size_t o = 0;
    for (size_t i = 0; i < len; i += 3) {
        u32 v = ((u32)in[i]) << 16;
        if (i + 1 < len) v |= ((u32)in[i + 1]) << 8;
        if (i + 2 < len) v |= (u32)in[i + 2];
        out[o++] = B64[(v >> 18) & 63];
        out[o++] = B64[(v >> 12) & 63];
        out[o++] = (i + 1 < len) ? B64[(v >> 6) & 63] : '=';
        out[o++] = (i + 2 < len) ? B64[v & 63] : '=';
    }
    out[o] = 0;
}

/* ------------------------------------------------------- WebSocket framing */
static int send_all(SOCKET s, const void *buf, int len)
{
    const char *p = (const char *)buf;
    int sent = 0;
    while (sent < len) {
        int r = send(s, p + sent, len - sent, 0);
        if (r <= 0) return -1;
        sent += r;
    }
    return 0;
}

/* Read exactly n bytes from the socket. Returns bytes read (<n on EOF/error). */
static int recv_exact(SOCKET s, u8 *buf, int n)
{
    int got = 0;
    while (got < n) {
        int r = recv(s, (char *)(buf + got), n - got, 0);
        if (r <= 0) return got;
        got += r;
    }
    return got;
}

/* Send one unmasked WebSocket frame carrying the given opcode and payload. */
static int ws_send_frame(SOCKET s, u8 opcode, const void *payload, int len)
{
    if (len < 0) return -1;
    u8 hdr[10];
    int hn;
    hdr[0] = (u8)(0x80 | (opcode & 0x0F)); /* FIN + opcode */
    if (len < 126) {
        hdr[1] = (u8)len;
        hn = 2;
    } else if (len < 65536) {
        hdr[1] = 126;
        hdr[2] = (u8)((len >> 8) & 0xFF);
        hdr[3] = (u8)(len & 0xFF);
        hn = 4;
    } else {
        u64 ulen = (u64)len;
        hdr[1] = 127;
        for (int i = 0; i < 8; i++)
            hdr[2 + i] = (u8)((ulen >> (56 - 8 * i)) & 0xFF);
        hn = 10;
    }
    if (send_all(s, hdr, hn) < 0) return -1;
    if (len > 0 && payload && send_all(s, payload, len) < 0) return -1;
    return 0;
}

/* Read one (client->server, masked) WebSocket frame, unmask it into out[].
 * Rejects frames larger than cap immediately.
 * Returns payload length or -1 on close/error/oversize. */
static int ws_read_frame(SOCKET s, u8 *out, int cap, int *popcode, int *pfin)
{
    u8 hdr[2];
    if (recv_exact(s, hdr, 2) < 2) return -1;
    int fin = (hdr[0] & 0x80) != 0;
    int opcode = hdr[0] & 0x0F;
    int masked = (hdr[1] & 0x80) != 0;
    u64 len = hdr[1] & 0x7F;
    if (len == 126) {
        u8 b[2];
        if (recv_exact(s, b, 2) < 2) return -1;
        len = ((u64)b[0] << 8) | b[1];
    } else if (len == 127) {
        u8 b[8];
        if (recv_exact(s, b, 8) < 8) return -1;
        len = 0;
        for (int i = 0; i < 8; i++) len = (len << 8) | b[i];
    }
    if (len > (u64)cap) return -1;
    u8 mask[4] = {0, 0, 0, 0};
    if (masked && recv_exact(s, mask, 4) < 4) return -1;
    u64 got = 0;
    u8 tmp[4096];
    while (got < len) {
        int want = (int)((len - got > (u64)sizeof tmp) ? (u64)sizeof tmp : (len - got));
        int r = recv(s, (char *)tmp, want, 0);
        if (r <= 0) return -1;
        for (int i = 0; i < r; i++) {
            u64 pos = got + (u64)i;
            u8 c = tmp[i];
            if (masked) c ^= mask[pos & 3];
            out[pos] = c;
        }
        got += (u64)r;
    }
    *popcode = opcode;
    if (pfin) *pfin = fin;
    return (int)got;
}

/* ------------------------------------------------------------- broadcasting */
/* Caller must hold g_clients[slot].send_cs (and NOT g_cs). */
static int stomp_send_message_locked(SOCKET s, const char *sub_id, const char *json, int len)
{
    /* stompjs dispatches MESSAGE frames by the 'subscription' header, which
     * must match the id the client chose in its SUBSCRIBE frame; without it
     * the frame falls through to onUnhandledMessage and the callback never
     * fires. */
    const char *sid = (sub_id && sub_id[0]) ? sub_id : "sub-0";
    char hdr[256];
    int hlen = snprintf(hdr, sizeof hdr,
                        "MESSAGE\nsubscription:%s\ndestination:/topic/radar\n"
                        "content-type:application/json\ncontent-length:%d\n\n",
                        sid, len);
    if (hlen <= 0 || hlen >= (int)sizeof hdr) return -1;
    char *pkt = (char *)malloc((size_t)hlen + (size_t)len + 1);
    if (!pkt) return -1;
    memcpy(pkt, hdr, (size_t)hlen);
    if (len > 0) memcpy(pkt + hlen, json, (size_t)len);
    /* +1 sends the NUL byte that terminates the STOMP frame (stompjs expects it) */
    pkt[hlen + len] = '\0';
    int rc = ws_send_frame(s, 0x1, pkt, hlen + len + 1);
    free(pkt);
    return rc;
}

typedef struct {
    int    slot;
    SOCKET sock;
    char   sub_id[64];
} BroadcastTarget;

static void publish_frame(const char *json, int len)
{
    if (!json || len < 0 || len >= (int)sizeof g_latest) return;
    BroadcastTarget targets[MAX_CLIENTS];
    int count = 0;

    EnterCriticalSection(&g_cs);
    memcpy(g_latest, json, (size_t)len);
    g_latest[len] = '\0';
    g_latest_len = len;
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i].alive && g_clients[i].subscribed && g_clients[i].sock != INVALID_SOCKET) {
            targets[count].slot = i;
            targets[count].sock = g_clients[i].sock;
            snprintf(targets[count].sub_id, sizeof targets[count].sub_id, "%s", g_clients[i].sub_id);
            count++;
        }
    }
    LeaveCriticalSection(&g_cs);

    for (int i = 0; i < count; i++) {
        int slot = targets[i].slot;
        EnterCriticalSection(&g_clients[slot].send_cs);
        if (g_clients[slot].alive && g_clients[slot].sock == targets[i].sock && g_clients[slot].subscribed) {
            if (stomp_send_message_locked(targets[i].sock, targets[i].sub_id, json, len) < 0) {
                shutdown(targets[i].sock, SD_BOTH);
            }
        }
        LeaveCriticalSection(&g_clients[slot].send_cs);
    }
}

/* ------------------------------------------------------------- STOMP / WS */
static int ws_handshake(SOCKET s, char *key, const char *proto)
{
    char accept_src[256];
    snprintf(accept_src, sizeof accept_src, "%s%s", key,
             "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    u8 digest[20];
    sha1((const u8 *)accept_src, strlen(accept_src), digest);
    char accept[64];
    base64(digest, 20, accept);
    /* Clients that request a subprotocol (e.g. v12.stomp) abort the handshake
     * when the server selects none, so echo back the first offered token. */
    char sel[128] = "";
    if (proto && proto[0]) {
        const char *comma = strchr(proto, ',');
        const char *end = comma ? comma : proto + strlen(proto);
        int plen = (int)(end - proto);
        while (plen > 0 && (proto[plen - 1] == ' ' || proto[plen - 1] == '\t')) plen--;
        if (plen > 0 && plen < (int)sizeof sel) { memcpy(sel, proto, (size_t)plen); sel[plen] = 0; }
    }
    char resp[640];
    int n;
    if (sel[0])
        n = snprintf(resp, sizeof resp,
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Protocol: %s\r\n"
            "Sec-WebSocket-Accept: %s\r\n\r\n", sel, accept);
    else
        n = snprintf(resp, sizeof resp,
            "HTTP/1.1 101 Switching Protocols\r\n"
            "Upgrade: websocket\r\n"
            "Connection: Upgrade\r\n"
            "Sec-WebSocket-Accept: %s\r\n\r\n", accept);
    if (n <= 0 || n >= (int)sizeof resp) return -1;
    if (send_all(s, resp, n) < 0) return -1;
    log_msg("[ws] handshake accept=%s proto=%s", accept, sel);
    return 0;
}

static void stomp_send_connected(int slot, SOCKET s)
{
    const char *f = "CONNECTED\nversion:1.2\n\n\x00";
    EnterCriticalSection(&g_clients[slot].send_cs);
    if (g_clients[slot].alive && g_clients[slot].sock == s) {
        if (ws_send_frame(s, 0x1, f, (int)strlen(f) + 1) < 0)
            shutdown(s, SD_BOTH);
    }
    LeaveCriticalSection(&g_clients[slot].send_cs);
}

/* ----------------------------------------------------------- HTTP / client */
static const char *mime_of(const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot) return "application/octet-stream";
    if (!strcmp(dot, ".html")) return "text/html; charset=utf-8";
    if (!strcmp(dot, ".js"))   return "application/javascript";
    if (!strcmp(dot, ".css"))  return "text/css";
    if (!strcmp(dot, ".json")) return "application/json";
    if (!strcmp(dot, ".png"))  return "image/png";
    if (!strcmp(dot, ".jpg"))  return "image/jpeg";
    if (!strcmp(dot, ".svg"))  return "image/svg+xml";
    if (!strcmp(dot, ".ico"))  return "image/x-icon";
    if (!strcmp(dot, ".woff")) return "font/woff";
    if (!strcmp(dot, ".woff2")) return "font/woff2";
    return "application/octet-stream";
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int url_decode_path(const char *src, char *dst, size_t cap)
{
    size_t di = 0;
    for (size_t si = 0; src[si]; si++) {
        if (di + 1 >= cap) return -1;
        if (src[si] == '%') {
            int hi = hex_val(src[si + 1]);
            int lo = (hi >= 0) ? hex_val(src[si + 2]) : -1;
            if (hi < 0 || lo < 0) return -1;
            u8 ch = (u8)((hi << 4) | lo);
            if (ch == 0) return -1; /* reject NUL byte injection */
            dst[di++] = (char)ch;
            si += 2;
        } else {
            dst[di++] = src[si];
        }
    }
    dst[di] = '\0';
    return 0;
}

static void http_send_error(SOCKET s, int code, const char *status, const char *msg)
{
    char resp[512];
    int mlen = (int)strlen(msg);
    int n = snprintf(resp, sizeof resp,
                     "HTTP/1.1 %d %s\r\n"
                     "Content-Type: text/plain\r\n"
                     "X-Content-Type-Options: nosniff\r\n"
                     "Content-Length: %d\r\n"
                     "Connection: close\r\n\r\n%s",
                     code, status, mlen, msg);
    if (n > 0 && n < (int)sizeof resp) send_all(s, resp, n);
}

static void handle_http(SOCKET s, const char *path)
{
    if (!path || !path[0]) {
        http_send_error(s, 400, "Bad Request", "Bad Request");
        return;
    }
    char decoded[MAX_PATH];
    if (url_decode_path(path, decoded, sizeof decoded) < 0) {
        http_send_error(s, 400, "Bad Request", "Bad Request");
        return;
    }
    if (decoded[0] != '/') {
        http_send_error(s, 400, "Bad Request", "Bad Request");
        return;
    }
    for (const char *p = decoded; *p; p++) {
        if ((u8)*p < 0x20 || *p == '\\' || *p == ':') {
            http_send_error(s, 403, "Forbidden", "Forbidden");
            return;
        }
    }
    if (strstr(decoded, "..") != NULL) {
        http_send_error(s, 403, "Forbidden", "Forbidden");
        return;
    }

    char rel[MAX_PATH];
    if (!strcmp(decoded, "/")) {
        snprintf(rel, sizeof rel, "\\index.html");
    } else {
        snprintf(rel, sizeof rel, "%s", decoded);
        for (int i = 0; rel[i]; i++) {
            if (rel[i] == '/') rel[i] = '\\';
        }
    }

    char candidate[MAX_PATH];
    int cn = snprintf(candidate, sizeof candidate, "%s%s", g_webdir_canon, rel);
    if (cn <= 0 || cn >= (int)sizeof candidate) {
        http_send_error(s, 400, "Bad Request", "Bad Request");
        return;
    }

    char full[MAX_PATH];
    DWORD fplen = GetFullPathNameA(candidate, sizeof full, full, NULL);
    if (fplen == 0 || fplen >= sizeof full) {
        http_send_error(s, 403, "Forbidden", "Forbidden");
        return;
    }

    size_t wlen = strlen(g_webdir_canon);
    int contained = 0;
    if (wlen > 0 && _strnicmp(full, g_webdir_canon, wlen) == 0) {
        if (g_webdir_canon[wlen - 1] == '\\' || full[wlen] == '\\')
            contained = 1;
    }
    if (!contained) {
        http_send_error(s, 403, "Forbidden", "Forbidden");
        return;
    }

    DWORD attrs = GetFileAttributesA(full);
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        http_send_error(s, 404, "Not Found", "Not Found");
        return;
    }

    FILE *f = fopen(full, "rb");
    if (!f) {
        http_send_error(s, 404, "Not Found", "Not Found");
        return;
    }
    long n = -1;
    if (fseek(f, 0, SEEK_END) == 0) n = ftell(f);
    if (n < 0 || n > MAX_HTTP_FILE_SZ || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        http_send_error(s, 500, "Internal Server Error", "Internal Server Error");
        return;
    }
    char *body = (char *)malloc((size_t)n + 1);
    if (!body) {
        fclose(f);
        http_send_error(s, 500, "Internal Server Error", "Internal Server Error");
        return;
    }
    if (n > 0 && fread(body, 1, (size_t)n, f) != (size_t)n) {
        free(body);
        fclose(f);
        http_send_error(s, 500, "Internal Server Error", "Internal Server Error");
        return;
    }
    fclose(f);

    char head[512];
    int hn = snprintf(head, sizeof head,
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %ld\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "Cache-Control: no-cache\r\n"
        "Connection: close\r\n\r\n", mime_of(full), n);
    if (hn > 0 && hn < (int)sizeof head) {
        if (send_all(s, head, hn) == 0 && n > 0)
            send_all(s, body, (int)n);
    }
    free(body);
}

/* Handle one STOMP frame. Returns 1 if the client asked to DISCONNECT. */
static int stomp_handle_frame(int slot, SOCKET s, const char *frame)
{
    if (!frame || !*frame) return 0;
    char cmd[64]; cmd[0] = 0;
    sscanf(frame, "%63s", cmd);
    log_msg("[stomp] <- %s", cmd);
    if (!strcmp(cmd, "CONNECT") || !strcmp(cmd, "STOMP")) {
        stomp_send_connected(slot, s);
    } else if (!strcmp(cmd, "SUBSCRIBE")) {
        if (strstr(frame, "/topic/radar")) {
            char *snap = NULL;
            int snap_len = 0;
            char sub_id_copy[64] = "";

            EnterCriticalSection(&g_cs);
            if (g_clients[slot].alive && g_clients[slot].sock == s) {
                g_clients[slot].subscribed = 1;
                const char *idh = strstr(frame, "\nid:");
                if (idh) {
                    const char *v = idh + 4;              /* skip "\nid:" */
                    while (*v == ' ' || *v == '\t') v++;
                    const char *eol = strpbrk(v, "\r\n");
                    int idlen = eol ? (int)(eol - v) : (int)strlen(v);
                    if (idlen > 0 && idlen < (int)sizeof g_clients[slot].sub_id) {
                        memcpy(g_clients[slot].sub_id, v, (size_t)idlen);
                        g_clients[slot].sub_id[idlen] = 0;
                    }
                }
                snprintf(sub_id_copy, sizeof sub_id_copy, "%s", g_clients[slot].sub_id);
                log_msg("[stomp] SUBSCRIBE id='%s'", sub_id_copy);
                if (g_latest_len > 0 && g_latest_len < (int)sizeof g_latest) {
                    snap = (char *)malloc((size_t)g_latest_len + 1);
                    if (snap) {
                        memcpy(snap, g_latest, (size_t)g_latest_len);
                        snap[g_latest_len] = '\0';
                        snap_len = g_latest_len;
                    }
                }
            }
            LeaveCriticalSection(&g_cs);

            log_msg("[stomp] SUBSCRIBE /topic/radar -> latest %d bytes", snap_len);
            if (snap) {
                EnterCriticalSection(&g_clients[slot].send_cs);
                if (g_clients[slot].alive && g_clients[slot].sock == s && g_clients[slot].subscribed) {
                    if (stomp_send_message_locked(s, sub_id_copy, snap, snap_len) < 0)
                        shutdown(s, SD_BOTH);
                }
                LeaveCriticalSection(&g_clients[slot].send_cs);
                free(snap);
            }
        }
    } else if (!strcmp(cmd, "UNSUBSCRIBE")) {
        EnterCriticalSection(&g_cs);
        if (g_clients[slot].alive && g_clients[slot].sock == s) {
            g_clients[slot].subscribed = 0;
            g_clients[slot].sub_id[0] = 0;
        }
        LeaveCriticalSection(&g_cs);
    } else if (!strcmp(cmd, "DISCONNECT")) {
        return 1;
    }
    return 0;
}

static int client_register(SOCKET s)
{
    int slot = -1;
    EnterCriticalSection(&g_cs);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (!g_clients[i].alive) {
            g_clients[i].sock = s;
            g_clients[i].alive = 1;
            g_clients[i].subscribed = 0;
            g_clients[i].sub_id[0] = 0;
            slot = i;
            break;
        }
    }
    LeaveCriticalSection(&g_cs);
    return slot;
}

/* Release the WebSocket client slot and wait for any active sender holding
 * send_cs to finish before the caller closesocket(s). */
static void client_unregister(int slot)
{
    if (slot < 0 || slot >= MAX_CLIENTS) return;
    EnterCriticalSection(&g_cs);
    g_clients[slot].alive = 0;
    g_clients[slot].subscribed = 0;
    g_clients[slot].sock = INVALID_SOCKET;
    g_clients[slot].sub_id[0] = 0;
    LeaveCriticalSection(&g_cs);
    EnterCriticalSection(&g_clients[slot].send_cs);
    LeaveCriticalSection(&g_clients[slot].send_cs);
}

static void dispatch_stomp_message(int slot, SOCKET s, u8 *buf, int plen, int *pgone)
{
    buf[plen] = 0;
    /* stompjs sends one STOMP frame per WS message, NUL-terminated.
     * Split on NUL; if a message carries no NUL, treat it as one frame. */
    char *start = (char *)buf;
    int found = 0;
    for (int i = 0; i < plen; i++) {
        if (buf[i] != 0) continue;
        char *frame = start;
        start = (char *)buf + i + 1;
        if (!*frame) continue;
        found = 1;
        if (stomp_handle_frame(slot, s, frame)) { *pgone = 1; break; }
    }
    if (!found && plen > 0) {
        if (stomp_handle_frame(slot, s, (char *)buf)) *pgone = 1;
    }
}

static void handle_ws(SOCKET s, char *key, const char *proto)
{
    int slot = client_register(s);
    if (slot < 0) {
        http_send_error(s, 503, "Service Unavailable", "Too many WebSocket clients");
        closesocket(s);
        return;
    }
    if (ws_handshake(s, key, proto) < 0) {
        client_unregister(slot);
        closesocket(s);
        return;
    }

    DWORD rcv_to = 0;
    DWORD snd_to = 2000;
    BOOL nodelay = TRUE;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&rcv_to, sizeof rcv_to);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&snd_to, sizeof snd_to);
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&nodelay, sizeof nodelay);

    log_msg("[+] websocket client connected (/radar) slot=%d key=%s", slot, key);
    u8 *fbuf = (u8 *)malloc(65536);
    u8 *reasm = (u8 *)malloc(65536);
    if (!fbuf || !reasm) {
        free(fbuf);
        free(reasm);
        client_unregister(slot);
        closesocket(s);
        return;
    }

    int gone = 0;
    int send_close = 0;
    int reasm_active = 0;
    int reasm_len = 0;
    while (InterlockedCompareExchange(&g_running, 0, 0) == 1 && !gone) {
        int opcode = 0;
        int fin = 1;
        int plen = ws_read_frame(s, fbuf, 65535, &opcode, &fin);
        if (plen < 0) break;                     /* socket closed or oversize */
        if (opcode == 0x8) {                     /* close */
            log_msg("[ws] close frame");
            EnterCriticalSection(&g_clients[slot].send_cs);
            if (g_clients[slot].alive && g_clients[slot].sock == s)
                ws_send_frame(s, 0x8, "", 0);
            LeaveCriticalSection(&g_clients[slot].send_cs);
            break;
        }
        if (opcode == 0x9) {                     /* ping -> pong */
            int pong_len = plen <= 125 ? plen : 125;
            EnterCriticalSection(&g_clients[slot].send_cs);
            if (g_clients[slot].alive && g_clients[slot].sock == s) {
                if (ws_send_frame(s, 0xA, fbuf, pong_len) < 0) gone = 1;
            }
            LeaveCriticalSection(&g_clients[slot].send_cs);
            continue;
        }
        if (opcode == 0xA) continue;             /* pong */

        if (opcode == 0x1 || opcode == 0x2) {
            if (fin) {
                reasm_active = 0;
                reasm_len = 0;
                dispatch_stomp_message(slot, s, fbuf, plen, &gone);
                if (gone) send_close = 1;
            } else {
                if (plen > 65535) break;
                memcpy(reasm, fbuf, (size_t)plen);
                reasm_len = plen;
                reasm_active = 1;
            }
        } else if (opcode == 0x0) {
            if (!reasm_active) continue;
            if (reasm_len + plen > 65535) break;
            memcpy(reasm + reasm_len, fbuf, (size_t)plen);
            reasm_len += plen;
            if (fin) {
                reasm_active = 0;
                dispatch_stomp_message(slot, s, reasm, reasm_len, &gone);
                if (gone) send_close = 1;
                reasm_len = 0;
            }
        }
    }
    if (send_close) {
        u8 close_body[2] = { 0x03, 0xE8 }; /* 1000 Normal Closure */
        EnterCriticalSection(&g_clients[slot].send_cs);
        if (g_clients[slot].alive && g_clients[slot].sock == s)
            ws_send_frame(s, 0x8, close_body, 2);
        LeaveCriticalSection(&g_clients[slot].send_cs);
    }
    free(reasm);
    free(fbuf);
    log_msg("[+] websocket client disconnected (slot=%d)", slot);
    client_unregister(slot);
    closesocket(s);
}

static DWORD WINAPI conn_thread(LPVOID arg)
{
    SOCKET s = (SOCKET)(uintptr_t)arg;
    DWORD rcv_to = 5000;
    DWORD snd_to = 2000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&rcv_to, sizeof rcv_to);
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&snd_to, sizeof snd_to);

    char buf[16384];
    int total = 0;
    int have_head = 0;
    while (total < (int)sizeof buf - 1) {
        int r = recv(s, buf + total, (int)sizeof buf - total - 1, 0);
        if (r <= 0) break;
        total += r;
        buf[total] = 0;
        if (strstr(buf, "\r\n\r\n")) { have_head = 1; break; }
    }
    if (!have_head) {
        closesocket(s);
        InterlockedDecrement(&g_active_conns);
        return 0;
    }
    /* parse request line + headers */
    char path[MAX_PATH] = "";
    char ws_key[256] = "";
    char ws_proto[256] = "";
    {
        char *line = buf;
        char *eol = strstr(line, "\r\n");
        if (eol) {
            *eol = 0;
            char *sp1 = strchr(line, ' ');
            char *sp2 = sp1 ? strchr(sp1 + 1, ' ') : NULL;
            if (sp1 && sp2) {
                int plen = (int)(sp2 - sp1 - 1);
                if (plen > 0 && plen < MAX_PATH) { memcpy(path, sp1 + 1, (size_t)plen); path[plen] = 0; }
            }
        }
        char *hdr = eol ? eol + 2 : buf + total;
        char *p = hdr;
        while (p && *p) {
            char *nl = strstr(p, "\r\n");
            if (nl && nl != p) {
                *nl = 0;
                char *colon = strchr(p, ':');
                if (colon) {
                    *colon = 0;
                    if (!_stricmp(p, "sec-websocket-key")) {
                        char *v = colon + 1;
                        while (*v == ' ' || *v == '\t') v++;
                        strncpy(ws_key, v, sizeof ws_key - 1);
                        ws_key[sizeof ws_key - 1] = 0;
                    } else if (!_stricmp(p, "sec-websocket-protocol")) {
                        char *v = colon + 1;
                        while (*v == ' ' || *v == '\t') v++;
                        strncpy(ws_proto, v, sizeof ws_proto - 1);
                        ws_proto[sizeof ws_proto - 1] = 0;
                    }
                    *colon = ':';
                }
            }
            p = nl ? nl + 2 : NULL;
            if (nl && nl[2] == 0) break;
        }
    }
    char *q = strchr(path, '?');
    if (q) *q = 0;
    if (!strcmp(path, "/radar") && ws_key[0]) {
        handle_ws(s, ws_key, ws_proto);
    } else {
        handle_http(s, path);
        closesocket(s);
    }
    InterlockedDecrement(&g_active_conns);
    return 0;
}

static DWORD WINAPI accept_thread(LPVOID arg)
{
    SOCKET listener = (SOCKET)(uintptr_t)arg;
    while (InterlockedCompareExchange(&g_running, 0, 0) == 1) {
        SOCKET s = accept(listener, NULL, NULL);
        if (s == INVALID_SOCKET) {
            if (InterlockedCompareExchange(&g_running, 0, 0) == 0) break;
            Sleep(50);
            continue;
        }
        if (InterlockedIncrement(&g_active_conns) > MAX_ACTIVE_CONNS) {
            InterlockedDecrement(&g_active_conns);
            closesocket(s);
            continue;
        }
        HANDLE t = CreateThread(NULL, 0, conn_thread, (LPVOID)(uintptr_t)s, 0, NULL);
        if (t) {
            CloseHandle(t);
        } else {
            InterlockedDecrement(&g_active_conns);
            closesocket(s);
        }
    }
    return 0;
}

/* --------------------------------------------------------------- game loop */
/* Number of WebSocket clients currently subscribed to /topic/radar. */
static int client_subscribed_count(void)
{
    int n = 0;
    EnterCriticalSection(&g_cs);
    for (int i = 0; i < MAX_CLIENTS; i++)
        if (g_clients[i].alive && g_clients[i].subscribed) n++;
    LeaveCriticalSection(&g_cs);
    return n;
}

static DWORD WINAPI game_thread(LPVOID arg)
{
    (void)arg;
    long long warn_at = 0;
    long long next_map_read = 0;
    long long next_tlb_refresh = 0;
    long long stats_frames = 0;
    double tick_sum = 0;
    long long tick_max = 0;
    /* Seed an empty radar payload so clients that subscribe before any DMA
       data exists receive a valid (empty) frame instead of waiting forever. */
    {
        const char *seed = "{\"playerList\":[],\"mapName\":\"undefined\",\"tick\":0}";
        publish_frame(seed, (int)strlen(seed));
    }
    while (InterlockedCompareExchange(&g_running, 0, 0) == 1) {
        long long t0 = (long long)GetTickCount64();

        /* Idle backoff: with no subscribers there is nothing to broadcast,
         * so skip all DMA reads and JSON work entirely. */
        if (client_subscribed_count() == 0) {
            Sleep(100);
            continue;
        }

        /* Periodic partial TLB refresh: VMMDLL_OPT_REFRESH_FREQ_* options are
         * write-triggered, so the one-time init setting does not keep page
         * tables fresh during long runs. */
        if (g_vmm && t0 >= next_tlb_refresh) {
            p_ConfigSet(g_vmm, VMMDLL_OPT_REFRESH_FREQ_TLB_PARTIAL, 1);
            next_tlb_refresh = t0 + 3000;
        }

        if (vmm_ensure() < 0 || game_refresh() < 0) {
            /* Full process refresh on the reconnect path so a game restart /
             * page-table replacement is picked up. */
            if (g_vmm) p_ConfigSet(g_vmm, VMMDLL_OPT_REFRESH_FREQ_MEDIUM, 1);
            if (t0 - warn_at > 5000) {
                warn_at = t0;
                log_msg("[!] no DMA data yet (waiting for DMA device / cs2.exe)");
            }
            Sleep(500);
            continue;
        }

        /* Map switches are a low-frequency event: poll ~1x/second, not 1x/frame. */
        if (t0 >= next_map_read) {
            read_map_name();
            next_map_read = t0 + 1000;
        }

        char *json = NULL; int jlen = 0;
        if (build_radar_json(&json, &jlen) == 0) {
            long long t1 = (long long)GetTickCount64();
            long long tick = t1 - t0;
            /* append tick = duration of this update cycle, like Java */
            StrBuf out; sb_init(&out, (size_t)jlen + 128);
            if (out.buf) {
                sb_append(&out, "%s", json);
                sb_append(&out, ",\"tick\":%lld}", tick);
                publish_frame(out.buf, (int)out.len);
                free(out.buf);
            }
            free(json);
            /* Rolling performance stats every 100 frames for benchmarking. */
            tick_sum += (double)tick;
            if (tick > tick_max) tick_max = tick;
            if (++stats_frames >= 100) {
                log_msg("[perf] avg %.2f ms / max %lld ms over %lld frames",
                        tick_sum / (double)stats_frames, tick_max, stats_frames);
                tick_sum = 0; tick_max = 0; stats_frames = 0;
            }
            /* Stale cached pointers after REVALIDATE_THRESHOLD consecutive empty
             * frames: force full pid/module re-resolution next cycle. */
            if (g_revalidate) {
                g_revalidate = 0;
                g_empty_frames = 0;
                g_pid = 0;
                g_client_base = 0;
                g_entity_list_root = 0;
                g_entity_chunk0 = 0;
                g_local_player = 0;
                g_map_name_addr = 0;
            }
        }

        /* Target frame pacing (--hz) instead of a fixed Sleep(5): only sleep
         * for the remainder of the target period. */
        long long elapsed = (long long)GetTickCount64() - t0;
        if (elapsed < g_target_ms) Sleep((DWORD)(g_target_ms - elapsed));
    }
    return 0;
}

static BOOL WINAPI console_ctrl_handler(DWORD ctrl_type)
{
    (void)ctrl_type;
    InterlockedExchange(&g_running, 0);
    SOCKET l = g_listener;
    if (l != INVALID_SOCKET) {
        g_listener = INVALID_SOCKET;
        closesocket(l);
    }
    return TRUE;
}

/* -------------------------------------------------------------------- main */
int main(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--port") && i + 1 < argc) g_port = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--host") && i + 1 < argc) g_host = argv[++i];
        else if (!strcmp(argv[i], "--device") && i + 1 < argc) g_device = argv[++i];
        else if (!strcmp(argv[i], "--web") && i + 1 < argc) snprintf(g_webdir, sizeof g_webdir, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--offsets") && i + 1 < argc) snprintf(g_offsets_path, sizeof g_offsets_path, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--hz") && i + 1 < argc) g_hz = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--help")) {
            printf("cs2dma_c [options]\n"
                   "  --host ADDR    bind IPv4 address (default 0.0.0.0)\n"
                   "  --port N       HTTP/WS port (default 8080)\n"
                   "  --device NAME  MemProcFS device (default FPGA)\n"
                   "  --web DIR      static web root (default ./web)\n"
                   "  --offsets P    offsets.json path (default ./offsets.json)\n"
                   "  --hz N         target radar frame rate (default 60)\n");
            return 0;
        }
    }
    if (g_port < 1 || g_port > 65535) {
        fprintf(stderr, "[!] invalid port: %d (must be 1..65535)\n", g_port);
        return 1;
    }
    if (g_hz < 1 || g_hz > 240) {
        fprintf(stderr, "[!] invalid --hz: %d (must be 1..240)\n", g_hz);
        return 1;
    }
    g_target_ms = 1000 / g_hz;
    if (g_target_ms < 1) g_target_ms = 1;

    InitializeCriticalSection(&g_log_cs);
    InitializeCriticalSection(&g_cs);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        g_clients[i].sock = INVALID_SOCKET;
        g_clients[i].alive = 0;
        g_clients[i].subscribed = 0;
        g_clients[i].sub_id[0] = 0;
        InitializeCriticalSection(&g_clients[i].send_cs);
    }

    exe_dir_of(g_exe_dir, sizeof g_exe_dir);
    if (!g_webdir[0]) snprintf(g_webdir, sizeof g_webdir, "%s\\web", g_exe_dir);
    if (!g_offsets_path[0]) snprintf(g_offsets_path, sizeof g_offsets_path, "%s\\offsets.json", g_exe_dir);
    /* canonicalize and strip trailing slash from webdir (unless drive root X:\) */
    if (!GetFullPathNameA(g_webdir, sizeof g_webdir_canon, g_webdir_canon, NULL)) {
        snprintf(g_webdir_canon, sizeof g_webdir_canon, "%s", g_webdir);
    }
    size_t wl = strlen(g_webdir_canon);
    while (wl > 3 && (g_webdir_canon[wl - 1] == '\\' || g_webdir_canon[wl - 1] == '/'))
        g_webdir_canon[--wl] = 0;

    printf("cs2dma_c - C port of CS2 DMA Radar backend (v1.6.75 protocol)\n");
    log_msg("[+] web root: %s", g_webdir_canon);
    log_msg("[+] offsets:  %s", g_offsets_path);

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { log_msg("[!] WSAStartup failed"); return 1; }
    if (load_offsets() < 0) { WSACleanup(); return 1; }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    if (inet_pton(AF_INET, g_host, &addr.sin_addr) != 1) {
        log_msg("[!] invalid --host address: %s", g_host);
        WSACleanup();
        return 1;
    }
    addr.sin_port = htons((u16)g_port);

    g_listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_listener == INVALID_SOCKET) {
        log_msg("[!] socket() failed (%d)", WSAGetLastError());
        WSACleanup();
        return 1;
    }
    BOOL reuse = TRUE;
    setsockopt(g_listener, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof reuse);

    if (bind(g_listener, (struct sockaddr *)&addr, sizeof addr) < 0) {
        log_msg("[!] bind %s:%d failed (%d)", g_host, g_port, WSAGetLastError());
        closesocket(g_listener);
        WSACleanup();
        return 1;
    }
    if (listen(g_listener, 16) < 0) {
        log_msg("[!] listen failed (%d)", WSAGetLastError());
        closesocket(g_listener);
        WSACleanup();
        return 1;
    }
    SetConsoleCtrlHandler(console_ctrl_handler, TRUE);
    log_msg("[+] listening on http://%s:%d/  (websocket: /radar)", g_host, g_port);

    timeBeginPeriod(1);
    HANDLE ta = CreateThread(NULL, 0, accept_thread, (LPVOID)(uintptr_t)g_listener, 0, NULL);
    HANDLE tg = CreateThread(NULL, 0, game_thread, NULL, 0, NULL);

    while (InterlockedCompareExchange(&g_running, 0, 0) == 1) Sleep(100);

    log_msg("[+] shutting down...");
    if (g_listener != INVALID_SOCKET) {
        SOCKET l = g_listener;
        g_listener = INVALID_SOCKET;
        closesocket(l);
    }
    EnterCriticalSection(&g_cs);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i].alive && g_clients[i].sock != INVALID_SOCKET)
            shutdown(g_clients[i].sock, SD_BOTH);
    }
    LeaveCriticalSection(&g_cs);

    if (ta) { WaitForSingleObject(ta, 3000); CloseHandle(ta); }
    if (tg) { WaitForSingleObject(tg, 3000); CloseHandle(tg); }

    for (int wait_ms = 0; wait_ms < 2000 && InterlockedCompareExchange(&g_active_conns, 0, 0) > 0; wait_ms += 50)
        Sleep(50);

    EnterCriticalSection(&g_cs);
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i].alive && g_clients[i].sock != INVALID_SOCKET) {
            closesocket(g_clients[i].sock);
            g_clients[i].sock = INVALID_SOCKET;
            g_clients[i].alive = 0;
        }
    }
    LeaveCriticalSection(&g_cs);

    if (g_scatter && p_Scatter_Close) {
        p_Scatter_Close(g_scatter);
        g_scatter = NULL;
    }
    if (g_vmm && p_Close) {
        p_Close(g_vmm);
        g_vmm = NULL;
    }
    timeEndPeriod(1);
    for (int i = 0; i < MAX_CLIENTS; i++) DeleteCriticalSection(&g_clients[i].send_cs);
    DeleteCriticalSection(&g_cs);
    DeleteCriticalSection(&g_log_cs);
    WSACleanup();
    return 0;
}