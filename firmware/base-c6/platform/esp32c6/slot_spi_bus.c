#include "slot_spi_bus.h"
#include "slot_board.h"
#include "hexcan_spi_mailbox.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_rom_gpio.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "soc/spi_periph.h"
#include "soc/gpio_sig_map.h"
#include <string.h>

typedef struct { gpio_num_t sck,miso,mosi,nss; } slot_pins_t;
static const slot_pins_t pins[]={{7,6,19,SLOT_A_NSS},{21,20,23,SLOT_B_NSS}};
static SemaphoreHandle_t gate;
static spi_device_handle_t app,rom;
static bool initialized;
static int routed=-1,selected=-1;
static int64_t next_frame[2];
static DMA_ATTR uint8_t output[HEXCAN_SPI_BLOCK],input[HEXCAN_SPI_BLOCK];

static int index_of(char slot) { return slot=='A'?0:slot=='B'?1:-1; }

/* With both chip selects released, isolate the previous socket before connecting
 * SPI2 through the GPIO matrix. Its GPIO output latches were initialized low. */
static void route(int i)
{
    if (routed==i) { return; }
    if (routed>=0) {
        esp_rom_gpio_connect_out_signal(pins[routed].sck,SIG_GPIO_OUT_IDX,false,false);
        esp_rom_gpio_connect_out_signal(pins[routed].mosi,SIG_GPIO_OUT_IDX,false,false);
    }
    const spi_signal_conn_t *sig=&spi_periph_signal[SPI2_HOST];
    esp_rom_gpio_connect_in_signal(pins[i].miso,sig->spiq_in,false);
    esp_rom_gpio_connect_out_signal(pins[i].mosi,sig->spid_out,false,false);
    esp_rom_gpio_connect_out_signal(pins[i].sck,sig->spiclk_out,false,false);
    routed=i;
}

static bool add_clock(int hz,spi_device_handle_t *dev)
{
    spi_device_interface_config_t cfg={.clock_source=SPI_CLK_SRC_PLL_F80M,.clock_speed_hz=hz,
        .mode=0,.spics_io_num=-1,.queue_size=1};
    int khz=0;
    return spi_bus_add_device(SPI2_HOST,&cfg,dev)==ESP_OK &&
           spi_device_get_actual_freq(*dev,&khz)==ESP_OK && khz==hz/1000;
}

void slot_spi_bus_close(void)
{
    if (app) { (void)spi_bus_remove_device(app); app=NULL; }
    if (rom) { (void)spi_bus_remove_device(rom); rom=NULL; }
    if (initialized) { (void)spi_bus_free(SPI2_HOST); initialized=false; }
    if (gate) { vSemaphoreDelete(gate); gate=NULL; }
    selected=routed=-1;
}

bool slot_spi_bus_start(void)
{
    /* Drive inactive NSS before any SCK output is connected. */
    for (int i=0;i<2;++i) {
        if (gpio_set_level(pins[i].nss,1)!=ESP_OK ||
            gpio_set_direction(pins[i].nss,GPIO_MODE_OUTPUT)!=ESP_OK) { return false; }
    }
    for (int i=0;i<2;++i) {
        if (gpio_set_level(pins[i].sck,0)!=ESP_OK || gpio_set_level(pins[i].mosi,0)!=ESP_OK ||
            gpio_set_direction(pins[i].sck,GPIO_MODE_OUTPUT)!=ESP_OK ||
            gpio_set_direction(pins[i].mosi,GPIO_MODE_OUTPUT)!=ESP_OK ||
            gpio_set_direction(pins[i].miso,GPIO_MODE_INPUT)!=ESP_OK ||
            gpio_set_pull_mode(pins[i].miso,GPIO_PULLDOWN_ONLY)!=ESP_OK) { return false; }
    }
    gate=xSemaphoreCreateMutex();
    if (!gate) { return false; }
    spi_bus_config_t cfg={.mosi_io_num=pins[0].mosi,.miso_io_num=pins[0].miso,.sclk_io_num=pins[0].sck,
        .quadwp_io_num=-1,.quadhd_io_num=-1,.max_transfer_sz=HEXCAN_SPI_BLOCK,
        .flags=SPICOMMON_BUSFLAG_GPIO_PINS|SPICOMMON_BUSFLAG_MASTER};
    initialized=spi_bus_initialize(SPI2_HOST,&cfg,SPI_DMA_CH_AUTO)==ESP_OK;
    routed=0;
    if (!initialized || !add_clock(20000000,&app) || !add_clock(8000000,&rom)) {
        slot_spi_bus_close(); return false;
    }
    return true;
}

slot_spi_result_t slot_spi_frame(char slot,const uint8_t *tx,size_t len,uint8_t *rx,size_t cap,size_t *received)
{
    int i=index_of(slot);
    if (i<0 || !gate || !received) { return SLOT_SPI_ERROR; }
    *received=0;
    if (xSemaphoreTake(gate,0)!=pdTRUE) { return SLOT_SPI_BUSY; }
    slot_spi_result_t result=SLOT_SPI_BUSY;
    if (esp_timer_get_time()>=next_frame[i]) {
        result=SLOT_SPI_ERROR;
        if (hexcan_spi_pack(output,tx,len)) {
            route(i);
            spi_transaction_t t={.length=HEXCAN_SPI_BLOCK*8,.tx_buffer=output,.rx_buffer=input};
            bool ok=gpio_set_level(pins[i].nss,0)==ESP_OK;
            esp_rom_delay_us(2);
            if (ok) { ok=spi_device_polling_transmit(app,&t)==ESP_OK; }
            esp_rom_delay_us(2);
            if (gpio_set_level(pins[i].nss,1)!=ESP_OK) { ok=false; }
            next_frame[i]=esp_timer_get_time()+1000;
            if (ok) {
                result=SLOT_SPI_DONE;
                const uint8_t *payload=NULL;
                size_t n=0;
                if (rx && hexcan_spi_unpack(input,&payload,&n) && n && n<=cap) {
                    memcpy(rx,payload,n); *received=n;
                }
            }
        }
    }
    xSemaphoreGive(gate);
    return result;
}

bool slot_spi_rom_select(char slot,bool active)
{
    int i=index_of(slot);
    if (i<0 || !gate) { return false; }
    if (active) {
        if (xSemaphoreTake(gate,pdMS_TO_TICKS(100)+1)!=pdTRUE) { return false; }
        int64_t gap=next_frame[i]-esp_timer_get_time();
        if (gap>0) { esp_rom_delay_us((uint32_t)gap); }
        route(i);
        if (gpio_set_level(pins[i].nss,0)!=ESP_OK) {
            (void)gpio_set_level(pins[i].nss,1); xSemaphoreGive(gate); return false;
        }
        selected=i;
        return true;
    }
    if (selected!=i) { return false; }
    esp_rom_delay_us(2);
    bool ok=gpio_set_level(pins[i].nss,1)==ESP_OK;
    selected=-1; next_frame[i]=esp_timer_get_time()+1000;
    xSemaphoreGive(gate);
    return ok;
}

bool slot_spi_rom_byte(char slot,uint8_t tx,uint8_t *rx)
{
    if (selected<0 || selected!=index_of(slot)) { return false; }
    spi_transaction_t t={.length=8,.flags=SPI_TRANS_USE_TXDATA|SPI_TRANS_USE_RXDATA};
    t.tx_data[0]=tx;
    esp_rom_delay_us(15);
    if (spi_device_polling_transmit(rom,&t)!=ESP_OK) { return false; }
    if (rx) { *rx=t.rx_data[0]; }
    return true;
}
