#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "hexcan_slot_power.h"
#include "slot_spi_bus.h"

enum { GPIO_NUM_2=2, GPIO_NUM_3=3, GPIO_NUM_5=5, GPIO_NUM_14=14,
       GPIO_MODE_INPUT=1, GPIO_MODE_OUTPUT, ESP_OK=0 };
#define pdMS_TO_TICKS(ms) (ms)
static int gpio[15];
static int64_t now;
static bool gate_locked, can_borrow, maintenance, paired=true;
static unsigned cut_count, run_count, random_count;
static uint8_t flags[2]={HEXCAN_POWER_GOOD|HEXCAN_POWER_RO,HEXCAN_POWER_GOOD|HEXCAN_POWER_RO};
static bool missing[2], power_stuck, wake_after_a_ack;
static struct { uint32_t seq; uint8_t op; } requests[2];

static int gpio_set_direction(int pin, int mode) { (void)pin; (void)mode; return ESP_OK; }
static int gpio_set_level(int pin, int level)
{
    if (pin==GPIO_NUM_2 && gpio[pin]!=level) {
        if (!level) {
            assert(gate_locked && (flags[0]&HEXCAN_POWER_PARKED) && (flags[1]&HEXCAN_POWER_PARKED));
            ++cut_count;
        }
        for (unsigned i=0; i<2; ++i) {
            if (level || power_stuck) { flags[i]|=HEXCAN_POWER_GOOD; }
            else { flags[i]&=~HEXCAN_POWER_GOOD; }
        }
    }
    gpio[pin]=level;
    return ESP_OK;
}
static int gpio_get_level(int pin) { return gpio[pin]; }
static int64_t esp_timer_get_time(void) { return now; }
static void vTaskDelay(unsigned ticks) { now+=1000*ticks; }
static uint32_t esp_random(void) { return 100; }
static void esp_fill_random(void *out, size_t len) { memset(out,++random_count,len); }
static void hexcan_diag_info(const char *tag,const char *fmt,...) { (void)tag; (void)fmt; }
static void hexcan_watchdog_feed(void) {}
void slot_board_irq_watch(char slot,bool want) { (void)slot; (void)want; }
bool slot_uart_power_begin(void) { assert(!gate_locked); can_borrow=false; return gate_locked=true; }
bool slot_uart_power_can_restore(void) { can_borrow=true; return !maintenance; }
bool slot_uart_power_end(void)
{
    assert(gate_locked && gpio[GPIO_NUM_2]);
    if (maintenance) { return false; }
    for (unsigned i=0; i<2; ++i) {
        assert(flags[i]==(HEXCAN_POWER_GOOD|HEXCAN_POWER_RO));
    }
    ++run_count;
    gate_locked=can_borrow=false;
    return true;
}

slot_spi_result_t slot_spi_frame(char slot,const uint8_t *tx,size_t len,uint8_t *rx,size_t cap,size_t *got)
{
    unsigned i=(unsigned)(slot-'A');
    assert(gate_locked && !maintenance && i<2);
    *got=0;
    if (tx) {
        canview_uart_stream_t parser;
        canview_wire_view_t msg;
        bool valid=false;
        assert(canview_uart_stream_reset(&parser)==CANVIEW_OK);
        for (size_t j=0;j<len;++j) {
            valid=canview_uart_stream_feed(&parser,tx[j],&msg)==CANVIEW_OK;
        }
        assert(valid && hexcan_power_message(&msg,false));
        requests[i].seq=msg.header.sequence;
        requests[i].op=msg.payload[0];
    } else if (!missing[i]) {
        uint8_t op=requests[i].op;
        if (op==HEXCAN_POWER_PARK) {
            flags[i]|=HEXCAN_POWER_PARKED;
            if (!i && wake_after_a_ack) { gpio[GPIO_NUM_3]=0; }
        } else if (op==HEXCAN_POWER_RESUME && (flags[i]&HEXCAN_POWER_GOOD)) {
            flags[i]=HEXCAN_POWER_RO|HEXCAN_POWER_GOOD;
            gpio[i ? GPIO_NUM_14 : GPIO_NUM_3]=1;
        }
        assert(cap>=HEXCAN_POWER_PACKET);
        *got=hexcan_power_packet(true,requests[i].seq,op,flags[i]|HEXCAN_POWER_ACCEPTED,rx);
    }
    return SLOT_SPI_DONE;
}

#include "park_power.c"

static pair_wake_t input, sent_frame;
static unsigned delivered;
bool pair_radio_wake_available(void) { return paired; }
bool pair_radio_wake_send(pair_wake_t *frame) { sent_frame=*frame; ++delivered; return true; }
bool pair_radio_wake_next(pair_wake_t *frame)
{
    if (!input.op) { return false; }
    *frame=input;
    input.op=0;
    return true;
}

static void park(void)
{
    unsigned prior=cut_count;
    now+=IGN_OFF_US;
    assert(park_power_service() && !gpio[HOLD_GPIO] && gate_locked && cut_count==prior+1);
    now+=OFF_CHECK_US;
    assert(park_power_service() && !gpio[HOLD_GPIO]);
}

static void restore_after_irq(int pin)
{
    gpio[pin]=0;
    assert(park_power_service() && gpio[HOLD_GPIO]);
    assert(!park_power_service() && !gate_locked);
}

int main(void)
{
    gpio[IGN_GPIO]=gpio[IRQ_A]=gpio[IRQ_B]=1;
    assert(park_power_init() && gpio[HOLD_GPIO]);
    assert(park_power_service() && gate_locked);
    missing[1]=true;
    assert(park_power_service() && gate_locked && gpio[HOLD_GPIO] && run_count==0 && can_borrow);
    maintenance=true;
    now+=RECOVERY_RETRY_US;
    assert(park_power_service() && gate_locked && run_count==0);
    maintenance=false;
    missing[1]=false;
    assert(!park_power_service() && run_count==1);

    paired=false;
    now+=IGN_OFF_US;
    assert(!park_power_service() && !cut_count);
    paired=true;
    wake_after_a_ack=true;
    now+=IGN_OFF_US;
    assert(park_power_service() && !cut_count && gpio[HOLD_GPIO]);
    wake_after_a_ack=false;
    assert(!park_power_service());

    park();
    restore_after_irq(IRQ_A);
    park();
    restore_after_irq(IRQ_B);
    park();
    gpio[IGN_GPIO]=0;
    assert(park_power_service() && gpio[HOLD_GPIO]);
    assert(!park_power_service());
    gpio[IGN_GPIO]=1;

    park();
    input.op=PAIR_WAKE_QUERY;
    input.request[0]=42;
    assert(park_power_service() && delivered==1 && sent_frame.op==PAIR_WAKE_CHALLENGE);
    input=sent_frame;
    input.op=PAIR_WAKE_COMMIT;
    input.epoch[0]^=1U;
    assert(park_power_service() && !gpio[HOLD_GPIO] && delivered==1);
    pair_wake_t commit=sent_frame;
    commit.op=PAIR_WAKE_COMMIT;
    input=commit;
    flags[1]&=~HEXCAN_POWER_RO;
    missing[1]=true;
    assert(park_power_service() && gpio[HOLD_GPIO] && delivered==1 && gate_locked);
    now+=RECOVERY_RETRY_US;
    missing[1]=false;
    assert(!park_power_service() && sent_frame.op==PAIR_WAKE_READY && delivered==2 && !gate_locked);
    input=commit;
    assert(!park_power_service() && delivered==3); /* Retransmit the transaction receipt. */
    now+=REMOTE_REPLY_US;
    input=commit;
    assert(!park_power_service() && delivered==3);

    power_stuck=true;
    now+=IGN_OFF_US;
    assert(park_power_service() && !gpio[HOLD_GPIO]);
    now+=OFF_CHECK_US;
    assert(park_power_service() && gpio[HOLD_GPIO]);
    assert(!park_power_service() && !gate_locked);
    power_stuck=false;
    park();
    input=commit; /* A previous park epoch cannot wake the system. */
    assert(park_power_service() && !gpio[HOLD_GPIO] && delivered==3);
    flags[1]=HEXCAN_POWER_RO; /* Slot rebooted; no longer confirms PARKED. */
    now+=PARK_AUDIT_US;
    assert(park_power_service() && gpio[HOLD_GPIO]);
    assert(!park_power_service() && !gate_locked);
}
