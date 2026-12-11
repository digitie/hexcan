/* Run the actual SPI2 adapter against register/IDF service doubles. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "hexcan_spi_mailbox.h"
#define DMA_ATTR
typedef int gpio_num_t;
typedef void *SemaphoreHandle_t;
typedef const int *spi_device_handle_t;
static const int app_hz=20000000,rom_hz=8000000;
typedef struct { int spiclk_out,spid_out,spiq_in; } spi_signal_conn_t;
typedef struct { int clock_source,clock_speed_hz,mode,spics_io_num,queue_size; } spi_device_interface_config_t;
typedef struct { int mosi_io_num,miso_io_num,sclk_io_num,quadwp_io_num,quadhd_io_num,max_transfer_sz,flags; } spi_bus_config_t;
typedef struct { unsigned length,flags; const void *tx_buffer; void *rx_buffer; uint8_t tx_data[4],rx_data[4]; } spi_transaction_t;
enum { ESP_OK=0,SPI2_HOST=1,SPI_DMA_CH_AUTO=3,GPIO_MODE_OUTPUT=4,GPIO_MODE_INPUT=5,GPIO_PULLDOWN_ONLY=6,
       SPI_CLK_SRC_PLL_F80M=7,SPICOMMON_BUSFLAG_GPIO_PINS=1,SPICOMMON_BUSFLAG_MASTER=2,SIG_GPIO_OUT_IDX=128,
       SPI_TRANS_USE_TXDATA=1,SPI_TRANS_USE_RXDATA=2,pdTRUE=1 };
#define pdMS_TO_TICKS(ms) (ms)
static const spi_signal_conn_t spi_periph_signal[]={{0},{33,34,35}};
static int64_t now=10000,last_clocked,asserted_at;
static int levels[24],routed_sck[24],miso,selected_cs=-1;
static bool taken,clock_error,transmit_error;
static const uint8_t packet[]={2,1,0};
static int sem;
static SemaphoreHandle_t xSemaphoreCreateMutex(void) { return &sem; }
static int xSemaphoreTake(SemaphoreHandle_t gate,int ticks)
{ assert(gate==&sem); if (taken) { return 0; } taken=true; return 1; }
static void xSemaphoreGive(SemaphoreHandle_t gate) { assert(gate==&sem && taken); taken=false; }
static void vSemaphoreDelete(SemaphoreHandle_t gate) { assert(!taken); }
static int64_t esp_timer_get_time(void) { return now; }
static void esp_rom_delay_us(unsigned n) { now+=n; }
static int gpio_set_level(int pin,int val)
{
    if (pin==18 || pin==22) {
        if (!val) {
            assert(taken && selected_cs==-1);
            selected_cs=pin;
            asserted_at=now;
        } else if (selected_cs==pin) {
            assert(now-last_clocked>=2);
            selected_cs=-1;
        }
    }
    levels[pin]=val;
    return 0;
}
static int gpio_set_direction(int gpio,int dir) { return 0; }
static int gpio_set_pull_mode(int gpio,int pull) { return 0; }
static void esp_rom_gpio_connect_out_signal(int pin,int sig,bool invert,bool en)
{
    assert(selected_cs==-1 && !en && !invert);
    routed_sck[pin]=sig;
}
static void esp_rom_gpio_connect_in_signal(int pin,int sig,bool invert)
{
    assert(selected_cs==-1 && sig==35 && !invert);
    miso=pin;
}
static int spi_bus_initialize(int host,const spi_bus_config_t *cfg,int dma)
{
    assert(host==SPI2_HOST && dma==SPI_DMA_CH_AUTO && cfg->max_transfer_sz==HEXCAN_SPI_BLOCK);
    assert(levels[18] && levels[22]);
    routed_sck[cfg->sclk_io_num]=33;
    routed_sck[cfg->mosi_io_num]=34;
    miso=cfg->miso_io_num;
    return 0;
}
static int spi_bus_add_device(int host,const spi_device_interface_config_t *cfg,spi_device_handle_t *dev)
{
    assert(host==SPI2_HOST && cfg->mode==0 && cfg->spics_io_num==-1 && cfg->clock_source==SPI_CLK_SRC_PLL_F80M);
    assert(cfg->clock_speed_hz==app_hz || cfg->clock_speed_hz==rom_hz);
    *dev=cfg->clock_speed_hz==app_hz?&app_hz:&rom_hz;
    return 0;
}
static int spi_device_get_actual_freq(spi_device_handle_t dev,int *khz) { *khz=*dev/1000+clock_error; return 0; }
static int spi_bus_remove_device(spi_device_handle_t dev) { return 0; }
static int spi_bus_free(int host) { return 0; }
static int spi_device_polling_transmit(spi_device_handle_t device,spi_transaction_t *t)
{
    assert(taken && (selected_cs==18 || selected_cs==22));
    bool a=selected_cs==18;
    assert(miso==(a?6:20) && routed_sck[a?7:21]==33 && routed_sck[a?19:23]==34);
    assert(routed_sck[a?21:7]!=33 && routed_sck[a?23:19]!=34);
    if (*device==20000000) {
        const uint8_t *payload;
        size_t len;
        assert(now-asserted_at>=2 && t->length==HEXCAN_SPI_BLOCK*8);
        assert(hexcan_spi_unpack(t->tx_buffer,&payload,&len));
        assert(!len || (len==sizeof(packet) && !memcmp(payload,packet,len)));
        assert(hexcan_spi_pack(t->rx_buffer,packet,sizeof(packet)));
    } else {
        assert(*device==8000000 && t->length==8 && now-last_clocked>=15);
        t->rx_data[0]=t->tx_data[0]^0x5a;
    }
    last_clocked=now;
    return transmit_error?-1:0;
}
#include "slot_spi_bus.c"

int main(void)
{
    clock_error=true;
    assert(!slot_spi_bus_start() && !gate && !initialized);
    clock_error=false;
    assert(slot_spi_bus_start());
    uint8_t rx[16];
    size_t got;
    assert(slot_spi_frame('A',packet,sizeof(packet),rx,sizeof(rx),&got)==SLOT_SPI_DONE && got==sizeof(packet));
    assert(slot_spi_frame('A',NULL,0,rx,sizeof(rx),&got)==SLOT_SPI_BUSY && !got);
    assert(slot_spi_frame('B',NULL,0,rx,sizeof(rx),&got)==SLOT_SPI_DONE && got==sizeof(packet));
    assert(slot_spi_rom_select('B',true));
    assert(now-asserted_at==0 && now-last_clocked>=1000);
    assert(slot_spi_frame('A',NULL,0,rx,sizeof(rx),&got)==SLOT_SPI_BUSY);
    assert(slot_spi_rom_byte('B',0x79,rx) && rx[0]==(0x79^0x5a));
    assert(!slot_spi_rom_byte('A',0,NULL));
    assert(slot_spi_rom_byte('B',0x1f,rx));
    assert(slot_spi_rom_select('B',false) && selected_cs==-1 && !taken);
    transmit_error=true;
    assert(slot_spi_frame('A',NULL,0,rx,sizeof(rx),&got)==SLOT_SPI_ERROR && !taken && selected_cs==-1);
    slot_spi_bus_close();
    return 0;
}
