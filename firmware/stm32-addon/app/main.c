#include "addon_io.h"

int main(void)
{
    static hexcan_slot_queue_t queue;
    static canview_uart_stream_t parser;
    static hexcan_slot_response_t reply;
    size_t sent = 0, size = 0;
    bool discard = false;
    if (addon_io_start() && canview_uart_stream_reset(&parser) == CANVIEW_OK) {
        while (addon_io_service()) {
            addon_io_capture(&queue);
            for (uint8_t i = 0; i < 16; ++i) {
                int32_t byte = addon_io_read();
                if (byte == -1) { break; }
                if (byte < 0) {
                    (void)canview_uart_stream_reset(&parser);
                    discard = true;
                } else if (discard) {
                    if (byte == 0) { discard = false; }
                } else {
                    canview_wire_view_t view;
                    if (canview_uart_stream_feed(&parser, (uint8_t)byte, &view) == CANVIEW_OK &&
                        sent == size) {
                        size = hexcan_slot_reply(&queue, addon_io_loopback(), &view, &reply);
                        sent = 0;
                    }
                }
            }
            if (sent < size && addon_io_write(reply.bytes[sent])) { ++sent; }
        }
    }
    addon_io_stop();
    for (;;) {}
}
