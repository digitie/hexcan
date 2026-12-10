#include "can_console.h"
#include "slot_uart.h"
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

static bool parse_tx(char **parts, canview_wire_can_record_t *tx)
{
    if (!strcmp(parts[3], "HS1")) { tx->bus_id = 0; }
    else if (!strcmp(parts[3], "HS2")) { tx->bus_id = 1; }
    else if (!strcmp(parts[3], "FT")) { tx->bus_id = 2; }
    else { return false; }
    if (!strcmp(parts[4], "EXT")) { tx->flags = 1; }
    else if (strcmp(parts[4], "STD")) { return false; }
    size_t digits = strlen(parts[5]);
    if (!digits || digits > 8) { return false; }
    for (size_t i = 0; i < digits; ++i) {
        int v = nibble(parts[5][i]);
        if (v < 0) { return false; }
        tx->can_id = (tx->can_id << 4) | (uint32_t)v;
    }
    if (tx->can_id > (tx->flags ? 0x1fffffffU : 0x7ffU)) { return false; }
    if (!strcmp(parts[6], "-")) { return true; }
    digits = strlen(parts[6]);
    if ((digits & 1U) || digits > 16) { return false; }
    tx->dlc = (uint8_t)(digits / 2);
    for (size_t i = 0; i < tx->dlc; ++i) {
        int hi = nibble(parts[6][2*i]), lo = nibble(parts[6][2*i+1]);
        if (hi < 0 || lo < 0) { return false; }
        tx->data[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

static const char *outcome(const slot_uart_status_t *s)
{
    switch (s->state) {
    case SLOT_UART_REPLIED:
        switch (s->wire_status) {
        case HEXCAN_SLOT_OK: return "OK";
        case HEXCAN_SLOT_QUEUED: return "HW_QUEUED";
        case HEXCAN_SLOT_BUSY: return "STM_BUSY";
        case HEXCAN_SLOT_REFUSED: return "REFUSED";
        default: return "STM_FAULT";
        }
    case SLOT_UART_INVALID: return "INVALID";
    case SLOT_UART_OFFLINE: return "OFFLINE";
    case SLOT_UART_BUSY: return "HOST_BUSY";
    case SLOT_UART_TIMEOUT: return "TIMEOUT_UNKNOWN";
    case SLOT_UART_INHIBITED: return "INHIBITED";
    case SLOT_UART_NOT_ARMED: return "NOT_ARMED";
    default: return "IO_UNKNOWN";
    }
}

void hexcan_can_console(const char *line)
{
    if (!line || strncmp(line, "CAN", 3) || (line[3] && line[3] != ' ')) { return; }
    char buffer[80], *parts[7], *save = NULL;
    size_t length = strlen(line), n = 0;
    if (length >= sizeof(buffer)) { goto usage; }
    memcpy(buffer, line, length + 1);
    for (char *s = strtok_r(buffer, " ", &save); s; s = strtok_r(NULL, " ", &save)) {
        if (n == 7) { goto usage; }
        parts[n++] = s;
    }
    if (n == 2 && !strcmp(parts[1], "SLOTS")) {
        slot_inventory_t inventory = slot_uart_inventory();
        printf("HXCAN addons=%u A=%s B=%s\n", inventory.count,
               slot_presence_name(inventory.a), slot_presence_name(inventory.b));
        fflush(stdout);
        return;
    }
    if (n < 3 || (strcmp(parts[2], "A") && strcmp(parts[2], "B"))) { goto usage; }
    slot_uart_request_t req = {0};
    if (n == 3 && !strcmp(parts[1], "STATUS")) { req.op = SLOT_UART_QUERY; }
    else if (n == 6 && !strcmp(parts[1], "MODE")) {
        req.op = SLOT_UART_MODE;
        for (size_t i = 0; i < 3; ++i) {
            if (!strcmp(parts[3+i], "RW")) { req.rw_mask |= (uint8_t)(1U << i); }
            else if (strcmp(parts[3+i], "RO")) { goto usage; }
        }
    } else if (n == 7 && !strcmp(parts[1], "TX") && parse_tx(parts, &req.frame)) {
        req.op = SLOT_UART_TX;
    } else { goto usage; }
    slot_uart_status_t result = {0};
    slot_uart_control(parts[2][0], &req, &result);
    printf("HXCAN %s req=%" PRIu32 " %s", parts[2], result.request_id, outcome(&result));
    if (result.mask_known) {
        printf(" HS1=%s HS2=%s FT=%s", result.rw_mask & 1U ? "RW" : "RO",
               result.rw_mask & 2U ? "RW" : "RO", result.rw_mask & 4U ? "RW" : "RO");
    } else { printf(" modes=UNKNOWN"); }
    puts("");
    fflush(stdout);
    return;
usage:
    puts("HXCAN usage: CAN SLOTS / CAN STATUS A|B / CAN MODE A|B <RO|RW HS1> <RO|RW HS2> <RO|RW FT> / CAN TX A|B HS1|HS2|FT STD|EXT <hex-id> <hex-data|->");
}
