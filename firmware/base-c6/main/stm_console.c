#include "slot_update.h"
#include "stm_console.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

static int nibble(char c)
{
    if (c >= '0' && c <= '9') { return c - '0'; }
    if (c >= 'a' && c <= 'f') { return c - 'a' + 10; }
    if (c >= 'A' && c <= 'F') { return c - 'A' + 10; }
    return -1;
}

static bool decode_uid(const char *p, uint8_t uid[12])
{
    if (strlen(p) != 24) { return false; }
    for (size_t i = 0; i < 12; ++i) {
        int hi = nibble(p[2*i]), lo = nibble(p[2*i+1]);
        if (hi < 0 || lo < 0) { return false; }
        uid[i] = (uint8_t)(16*hi + lo);
    }
    return true;
}

static void hex_string(const uint8_t *p, size_t size, char *out)
{
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < size; ++i) {
        *out++ = hex[p[i] >> 4];
        *out++ = hex[p[i] & 15];
    }
    *out = 0;
}

static void info(char slot)
{
    hexcan_stm_info_t i;
    if (!slot_update_probe(slot, &i)) { printf("HXSTM %c INFO UNAVAILABLE\n", slot); return; }
    char uid[25];
    hex_string(i.uid, sizeof(i.uid), uid);
    printf("HXSTM %c INFO uid=%s board=%04x layout=%u state=RUNNING release=%" PRIu32 "\n",
           slot, uid, (unsigned)i.board, (unsigned)i.layout, i.release);
}

void slot_update_console(const char *line)
{
    char command[8], slot, separator, uid_text[25], trailing;
    uint8_t uid[12];
    int n = sscanf(line, "STM %7s %c%c%24s %c", command, &slot, &separator, uid_text, &trailing);
    if (n >= 2 && (slot == 'A' || slot == 'B')) {
        if (n == 2 && !strcmp(command, "INFO")) { info(slot); return; }
        if (n == 2 && !strcmp(command, "STATUS")) {
            slot_update_status_t s;
            if (slot_update_status(slot, &s)) {
                printf("HXSTM %c STATUS %s active=%u bytes=%" PRIu32 "/%" PRIu32 "\n", slot,
                       slot_update_phase_name(s.phase), (unsigned)s.active, s.bytes, s.length);
            }
            return;
        }
        if (n == 4 && separator == ' ' && decode_uid(uid_text, uid)) {
            if (!strcmp(command, "RESUME")) {
                printf("HXSTM %c RESUME %s\n", slot, hexcan_ota_resume_stm(slot, uid) ? "RUNNING" : "FAILED");
                return;
            }
            if (!strcmp(command, "RESTORE")) {
                printf("HXSTM %c RESTORE %s\n", slot, hexcan_ota_restore_stm(slot, uid) ? "RUNNING" : "FAILED");
                return;
            }
            if (!strcmp(command, "CANCEL")) {
                printf("HXSTM %c CANCEL %s\n", slot, slot_update_cancel(slot, uid) ? "ACCEPTED" : "REFUSED");
                return;
            }
        }
    }
    puts("HXSTM INVALID");
}
