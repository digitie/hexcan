#include "can_console.h"
#include "slot_uart.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <string.h>

static unsigned calls;
static unsigned scans;
slot_inventory_t slot_uart_inventory(void)
{
    ++scans;
    return (slot_inventory_t){.a=SLOT_DISABLED, .b=SLOT_ONLINE, .count=1};
}
const char *slot_presence_name(slot_presence_t state)
{
    return state == SLOT_ONLINE ? "ONLINE" : "DISABLED";
}
static char selected;
static slot_uart_request_t request;
void slot_uart_control(char slot, const slot_uart_request_t *req, slot_uart_status_t *out)
{
    ++calls;
    selected = slot;
    request = *req;
    out->state = SLOT_UART_OFFLINE;
}
int main(void)
{
    hexcan_can_console("CAN SLOTS");
    hexcan_can_console("CAN SLOTS A");
    assert(scans == 1 && calls == 0);
    hexcan_can_console("CAN STATUS B");
    assert(calls == 1 && selected == 'B' && request.op == SLOT_UART_QUERY);
    hexcan_can_console("CAN MODE A RW RO RW");
    assert(calls == 2 && selected == 'A' && request.op == SLOT_UART_MODE && request.rw_mask == 5);
    hexcan_can_console("CAN TX B FT STD 321 0102ABcd");
    assert(calls == 3 && selected == 'B' && request.op == SLOT_UART_TX && request.frame.bus_id == 2 &&
           request.frame.can_id == 0x321 && request.frame.dlc == 4 &&
           !memcmp(request.frame.data,(uint8_t[]){1,2,0xab,0xcd},4));
    hexcan_can_console("CAN TX A HS1 EXT 1fffffff -");
    assert(calls == 4 && request.frame.flags == 1 && !request.frame.dlc);
    const char *invalid[] = {"CAN STATUS C","CAN MODE A RO RO","CAN MODE A RO RW RX",
        "CAN TX B HS1 STD 800 01","CAN TX B FT EXT 20000000 02","CAN TX A HS2 STD 321 112",
        "CAN TX A HS1 STD 12 000102030405060708","CAN TX A HS2 STD 321 00 trailing",
        "CAN TX A HS1 STD -3 00", "CAN TX A HS1 STD 32J FF", "OTAWIRE", "CANMORE"};
    for (size_t i = 0; i < sizeof(invalid)/sizeof(invalid[0]); ++i) { hexcan_can_console(invalid[i]); }
    assert(calls == 4);
    return 0;
}
