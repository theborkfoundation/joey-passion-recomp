/* Text fields: scripted input hook.
 *
 * The game draws its own text fields (LAN player name, deck export file name, replay title). They all go through
 * one routine, 0x44e900 (thiscall, `this` = the field), which runs every frame while a field has focus and
 * nowhere else. hle_game.c wraps it and calls host_text_field() first. The field object keeps its text as an
 * std::string at +0x18 (data pointer at +0x1c, length at +0x20; at most 20 characters) and the cursor at +0x28.
 *
 * The real keyboard works as on Windows; JOEY_TYPE="text" fills the first field (for tests). */
#include "host.h"

#define FIELD_DELETE_AT 0x44e7d0u      /* void __thiscall (int pos) */
#define FIELD_INSERT_AT 0x44e6f0u      /* void __thiscall (char c, int pos), pos < 0 = end; advances the cursor */
#define FIELD_ALLOWED   0x44ec64u      /* byte per char 0x20..0x7c: 0 = rejected (file-name characters) */
#define FIELD_MAX       20

static uint32_t field, field_seen;    /* field object and last frame it was active */
static int offered;                    /* JOEY_TYPE already applied to this field */

uint32_t host_ticks(void);

static void field_text(uint32_t obj, char *out, size_t n) {
    uint32_t p = RD32(obj + 0x1c), len = RD32(obj + 0x20);
    size_t i = 0;
    for (; p && i < len && i + 1 < n; i++) out[i] = (char)RD8(p + (uint32_t)i);
    out[i] = 0;
}
static void thiscall1(CPU *ctx, uint32_t obj, uint32_t fn, uint32_t a) {
    uint32_t ecx = ctx->ecx; ctx->ecx = obj; guest_call(ctx, fn, 1, a); ctx->ecx = ecx;
}
static void thiscall2(CPU *ctx, uint32_t obj, uint32_t fn, uint32_t a, uint32_t b) {
    uint32_t ecx = ctx->ecx; ctx->ecx = obj; guest_call(ctx, fn, 2, a, b); ctx->ecx = ecx;
}
static void replace_text(CPU *ctx, uint32_t obj, const char *s) {
    for (int guard = 0; RD32(obj + 0x20) > 0 && guard < 256; guard++) thiscall1(ctx, obj, FIELD_DELETE_AT, 0);
    WR32(obj + 0x28, 0); WR32(obj + 0x2c, 0);
    for (const unsigned char *c = (const unsigned char *)s; *c && RD32(obj + 0x20) < FIELD_MAX; c++) {
        if (*c < 0x20) continue;
        if (*c == ' ') { thiscall2(ctx, obj, FIELD_INSERT_AT, '_', 0xFFFFFFFFu); continue; }   /* the game rejects spaces */
        if (*c <= 0x7c && !RD8(FIELD_ALLOWED + (*c - 0x20u))) continue;
        thiscall2(ctx, obj, FIELD_INSERT_AT, (uint32_t)(int8_t)*c, 0xFFFFFFFFu);
    }
    char now[64]; field_text(obj, now, sizeof now);
    hlog("text field: set to \"%s\"\n", now);
}

/* called by the 0x44e900 wrapper while a field is focused */
void host_text_field(CPU *ctx) {
    uint32_t obj = ctx->ecx, now = host_ticks();
    if (obj != field || now - field_seen > 500) { field = obj; offered = 0; }
    field_seen = now;
    if (!offered) {
        offered = 1;
        const unsigned char *t = (const unsigned char *)getenv("JOEY_TYPE");
        if (t) {                         /* UTF-8 -> Latin-1 */
            char l1[64]; int n = 0;
            for (; *t && n < 63; t++) {
                if (*t < 0x80) l1[n++] = (char)*t;
                else if ((*t & 0xE0) == 0xC0 && (t[1] & 0xC0) == 0x80) { unsigned cp = (*t & 0x1Fu) << 6 | (t[1] & 0x3Fu); l1[n++] = cp < 0x100 ? (char)cp : '?'; t++; }
            }
            l1[n] = 0; replace_text(ctx, obj, l1);
        }
    }
}
