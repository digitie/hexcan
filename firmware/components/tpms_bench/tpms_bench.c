#include "tpms_bench.h"
#include "hexcan_watchdog.h"
#include "donor_sample.h"
#include "pair_radio.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "psa/crypto.h"
#include <string.h>
#include <stdatomic.h>
#include <inttypes.h>

#define BOOTSTRAP_ID 1U
#define LAB_PROFILE 0x48545031U
#define LINK_TIMEOUT_US 3000000
#define MAX_SAMPLE_AGE_US 1000000
#define PERIOD_US 250000

/* All link state, sequence numbers, and replay windows have one owner. */
static struct {
    bool sender, peer_seen, snapshot_sent, caps_received, sent_caps;
    uint8_t nonce[16], peer_nonce[16];
    uint64_t boot, peer_boot, sync_request, last_request;
    uint32_t sid, sequence, step;
    int64_t last_peer, next_tick, next_data, established, clock_delta, last_capture[3];
    canview_peer_session_t session;
} link;
static QueueHandle_t display_queue, raw_display_queue;
static QueueHandle_t donor_queue, donor_raw_queue;
static atomic_bool donor_mode = true;
static atomic_bool sender_ready;
static atomic_uint donor_epoch;

static void put(uint8_t *dst, uint64_t value, size_t width)
{
    for (size_t i = 0; i < width; ++i) {
        dst[i] = (uint8_t)(value >> (8 * i));
    }
}
static uint64_t get(const uint8_t *src, size_t width)
{
    uint64_t v = 0;
    for (size_t i = 0; i < width; ++i) {
        v |= (uint64_t)src[i] << (8 * i);
    }
    return v;
}

static canview_role_t role(bool sender)
{
    return sender ? CANVIEW_ROLE_COMMUNICATOR : CANVIEW_ROLE_READ_ONLY_CONTROLLER;
}

static canview_transport_meta_t meta(bool outgoing, canview_link_state_t state, uint32_t sid)
{
    bool from_sender = outgoing == link.sender;
    return (canview_transport_meta_t){
        .sender_role = role(from_sender), .receiver_role = role(!from_sender),
        .link_state = state, .expected_session_id = sid, .now_ms = esp_timer_get_time()/1000,
        .encrypted = true, .peer_authenticated = true, .peer_known = true
    };
}

static bool send_frame(uint8_t type, uint8_t priority, canview_link_state_t state,
                       const uint8_t *payload, size_t size)
{
    uint32_t sid = type == CANVIEW_MSG_HELLO ? BOOTSTRAP_ID : link.sid;
    canview_encode_request_t req = {
        .meta = meta(true, state, sid), .header = {.message_type = type, .priority = priority,
            .session_id = sid, .sequence = ++link.sequence, .sender_time = (uint32_t)(esp_timer_get_time()/1000)},
        .variant_index = CANVIEW_ESPNOW_CONTRACT_VARIANT_NONE, .payload = payload, .payload_size = size
    };
    uint8_t frame[CANVIEW_MAX_FRAME_SIZE];
    size_t written;
    canview_encode_result_t result = canview_frame_encode(&req, frame, sizeof(frame), &written);
    if (result != CANVIEW_ENCODE_OK) {
        ESP_LOGW("pair","encode type=%u error=%u",type,result);
        return false;
    }
    return pair_radio_send(frame, written);
}

static void reset_link(int64_t now)
{
    esp_fill_random(link.nonce, sizeof(link.nonce));
    memset(link.peer_nonce, 0, sizeof(link.peer_nonce));
    link.peer_seen = link.snapshot_sent = link.caps_received = link.sent_caps = false;
    link.last_request = link.sync_request = link.sid = 0;
    link.last_peer = now;
    for (size_t i = 0; i < 3; ++i) link.last_capture[i] = -1;
    link.next_tick = now;
    (void)canview_peer_session_reset(&link.session);
}

static void hello(void)
{
    uint8_t p[86] = {0};
    put(p, pair_radio_id(true), 8);
    put(p+8, link.boot, 8);
    memcpy(p+16, link.nonce, 16);
    p[32] = role(link.sender);
    p[33] = 1; p[34] = 3; p[36] = CANVIEW_MAX_FRAME_SIZE;
    memcpy(p+54, link.peer_nonce, 16);
    send_frame(CANVIEW_MSG_HELLO, 0, CANVIEW_LINK_SECURE_HELLO, p, sizeof(p));
}

static void accept_hello(const pair_frame_t *frame, int64_t now)
{
    canview_peer_session_t bootstrap = {0};
    canview_decoded_frame_t view;
    canview_transport_meta_t m = meta(false, CANVIEW_LINK_SECURE_HELLO, BOOTSTRAP_ID);
    canview_peer_session_start(&bootstrap, role(link.sender), BOOTSTRAP_ID, true, true, m.now_ms);
    if (canview_frame_decode(&m, frame->bytes, frame->length, &bootstrap, &view) != CANVIEW_DECODE_DELIVER) {
        return;
    }
    const uint8_t *p = view.payload;
    if (get(p,8) != pair_radio_id(false) || p[33] != 1 || p[34] != 3 || get(p+36,2) != CANVIEW_MAX_FRAME_SIZE) {
        return;
    }
    if (link.sid) {
        /* Rebooted peer gets a new challenge after the established session times out. */
        return;
    }
    link.peer_boot = get(p+8,8);
    memcpy(link.peer_nonce,p+16,16);
    link.peer_seen = true;
    if (memcmp(p+54, link.nonce, 16)) {
        return;
    }
    uint8_t material[32], digest[32];
    size_t size;
    memcpy(material, link.sender ? link.nonce : link.peer_nonce, 16);
    memcpy(material+16, link.sender ? link.peer_nonce : link.nonce, 16);
    if (psa_hash_compute(PSA_ALG_SHA_256, material, sizeof(material), digest, sizeof(digest), &size) != PSA_SUCCESS) {
        return;
    }
    link.sid = (uint32_t)get(digest,4);
    if (link.sid <= BOOTSTRAP_ID) {
        reset_link(now);
        return;
    }
    hello();
    canview_peer_session_start(&link.session, role(link.sender), link.sid, true, true, m.now_ms);
    canview_peer_session_authorize(&link.session, role(!link.sender), 0,
        CANVIEW_MSG_CLASS_LINK | CANVIEW_MSG_CLASS_TELEMETRY, 1);
    canview_peer_session_on_message(&link.session, CANVIEW_MSG_HELLO, m.now_ms);
    link.established = link.last_peer = now;
    link.next_tick = now;
}

static void caps(void)
{
    uint8_t p[122] = {0};
    put(p, pair_radio_id(true), 8); put(p+8,link.boot,8);
    p[16] = role(link.sender); p[17] = 1; p[18] = 3; p[20] = CANVIEW_MAX_FRAME_SIZE;
    p[22] = 2; p[27] = 1; p[28] = 3;
    put(p+30, LAB_PROFILE, 4); p[34] = 1;
    link.sent_caps = send_frame(CANVIEW_MSG_CAPABILITIES, 0, CANVIEW_LINK_NEGOTIATING, p, sizeof(p));
}

static void sync_request(int64_t now)
{
    uint8_t p[24] = {0};
    put(p, now, 8); put(p+8, now, 8); p[16] = 1;
    if (send_frame(CANVIEW_MSG_TIME_SYNC_REQUEST, 0, CANVIEW_LINK_TIME_SYNC, p, sizeof(p))) {
        link.sync_request = now;
    }
}

static void snapshot(void)
{
    uint8_t p[60] = {0};
    put(p,link.boot,8); p[8] = 1; p[12] = 1;
    p[34] = 1; p[37] = CANVIEW_LINK_STATE_SYNC;
    put(p+52,LAB_PROFILE,4);
    link.snapshot_sent = send_frame(CANVIEW_MSG_STATE_SNAPSHOT, 1, CANVIEW_LINK_STATE_SYNC, p, sizeof(p));
}

static void heartbeat(void)
{
    uint8_t p[44] = {0};
    put(p,link.boot,8); put(p+12,esp_timer_get_time()/1000,4);
    put(p+16,250,2); p[19] = CANVIEW_LINK_ONLINE;
    send_frame(CANVIEW_MSG_HEARTBEAT, 0, CANVIEW_LINK_ONLINE, p, sizeof(p));
}

typedef struct {
    canview_wire_can_batch_t batch;
    uint32_t epoch;
} donor_record_t;

static void send_data(int64_t now)
{
    canview_wire_can_batch_t batch = {.count = 1, .base_time_us = now};
    donor_record_t donor;
    bool is_donor = atomic_load(&donor_mode);
    if (is_donor) {
        if ((xQueueReceive(donor_queue, &donor, 0) != pdTRUE &&
             xQueueReceive(donor_raw_queue, &donor, 0) != pdTRUE) ||
            donor.epoch != atomic_load(&donor_epoch) ||
            esp_timer_get_time() - (int64_t)donor.batch.base_time_us > MAX_SAMPLE_AGE_US) {
            return;
        }
        batch = donor.batch;
    } else {
        if (now < link.next_data) {
            return;
        }
        tpms_fixture_record(link.step, &batch.records[0]);
        batch.count = 2;
        batch.records[1] = (canview_wire_can_record_t){.bus_id=0, .can_id=0x701, .dlc=4,
            .data={22,23,24,25}};
        if ((link.step / 3U) % 3U == 2U) {
            batch.records[1].data[3] = 0x80;
        }
    }
    uint8_t payload[CANVIEW_MAX_PAYLOAD_SIZE];
    size_t size;
    if (canview_wire_can_batch_encode(&batch, payload, sizeof(payload), &size) != CANVIEW_OK) {
        return;
    }
    if (is_donor != atomic_load(&donor_mode) || (is_donor && donor.epoch != atomic_load(&donor_epoch))) {
        return;
    }
    if (send_frame(CANVIEW_MSG_CAN_BATCH, 4, CANVIEW_LINK_ONLINE, payload, size)) {
        ESP_LOGI("mock", "TX step=%"PRIu32" seq=%"PRIu32" source=%s", link.step, link.sequence,
                 is_donor ? "donor" : "fixture");
        ++link.step;
        link.next_data = now + (link.step == 9 ? 12000000 : 1000000);
    }
}

static bool receive_data(const canview_decoded_frame_t *view, int64_t arrival)
{
    canview_wire_can_batch_t batch;
    if (canview_wire_can_batch_decode(view->payload, view->payload_size, &batch) != CANVIEW_OK ||
        batch.count == 0 || batch.base_time_us > (uint64_t)INT64_MAX - 65536) {
        return false;
    }
    int64_t remote_time = (int64_t)batch.base_time_us + batch.records[0].delta_us;
    if (remote_time > arrival - link.clock_delta + 50000 ||
        remote_time < arrival - link.clock_delta - MAX_SAMPLE_AGE_US) {
        return false;
    }
    int64_t capture = remote_time + link.clock_delta;
    tpms_bench_event_t event = {.sequence = view->header.sequence,
        .captured_ms = (capture < arrival ? capture : arrival)/1000};
    const canview_wire_can_record_t *r = &batch.records[0];
    if (r->bus_id == 1 && batch.count == 1 && r->can_id == 0x593 && r->dlc == 6 && r->flags == 0) {
        event.donor = true;
        memcpy(event.raw, r->data, 6);
    } else if (donor_sample_decode(&batch, event.sample.pressure, event.temperature, &event.sample.missing)) {
        event.donor = event.diagnostic = true;
    } else if (batch.count == 2 && tpms_fixture_decode(r, &event.sample)) {
        const canview_wire_can_record_t *temp = &batch.records[1];
        if (temp->bus_id || temp->flags || temp->can_id != 0x701 || temp->dlc != 4 || temp->delta_us != r->delta_us) {
            return false;
        }
        for (unsigned i = 0; i < 4; ++i) {
            event.temperature[i] = (int8_t)temp->data[i];
        }
    } else {
        return false;
    }
    size_t stream = event.diagnostic ? 2 : event.donor ? 1 : 0;
    if (remote_time <= link.last_capture[stream]) return false;
    link.last_capture[stream] = remote_time;
    xQueueOverwrite(event.donor && !event.diagnostic ? raw_display_queue : display_queue, &event);
    return true;
}

static void receive_frame(const pair_frame_t *frame, int64_t now)
{
    const uint8_t type = frame->bytes[5];
    if (type == CANVIEW_MSG_HELLO) {
        accept_hello(frame, now);
        return;
    }
    if (!link.sid) {
        return;
    }
    canview_link_state_t state = link.session.state;
    if (type != CANVIEW_MSG_CAPABILITIES && type != CANVIEW_MSG_HEARTBEAT &&
        !(link.sender && type == CANVIEW_MSG_TIME_SYNC_REQUEST) &&
        !(!link.sender && (type == CANVIEW_MSG_TIME_SYNC_RESPONSE || type == CANVIEW_MSG_STATE_SNAPSHOT ||
                          type == CANVIEW_MSG_CAN_BATCH))) {
        return;
    }
    /* Decode on a copy. Invalid boot identity, sync tokens or semantic profile
     * never advance the live replay window or freshness timers. */
    canview_peer_session_t candidate = link.session;
    canview_transport_meta_t m = meta(false, state, link.sid);
    if (link.sender && type == CANVIEW_MSG_TIME_SYNC_REQUEST && state == CANVIEW_LINK_STATE_SYNC) {
        m.link_state = CANVIEW_LINK_TIME_SYNC;  /* response was lost */
    }
    canview_decoded_frame_t v;
    if (canview_frame_decode(&m, frame->bytes, frame->length, &candidate, &v) != CANVIEW_DECODE_DELIVER) {
        return;
    }
    const uint8_t *p = v.payload;
    switch (type) {
    case CANVIEW_MSG_CAPABILITIES:
        if (get(p,8) != pair_radio_id(false) || get(p+8,8) != link.peer_boot ||
            p[17] != 1 || p[18] != 3 || get(p+20,2) != CANVIEW_MAX_FRAME_SIZE ||
            get(p+24,2) || get(p+30,4) != LAB_PROFILE || get(p+34,4) != 1) {
            return;
        }
        if (!link.sent_caps || !link.caps_received) {
            caps();
        }
        link.caps_received = true;
        break;
    case CANVIEW_MSG_TIME_SYNC_REQUEST: {
        uint64_t token = get(p,8);
        if (!link.caps_received || token <= link.last_request || token != get(p+8,8) || get(p+16,4) != 1) {
            return;
        }
        link.last_request = token;
        uint8_t response[44] = {0};
        memcpy(response,p,16); put(response+16,frame->received_us,8); put(response+24,now,8); response[32] = 1;
        send_frame(CANVIEW_MSG_TIME_SYNC_RESPONSE, 0, CANVIEW_LINK_TIME_SYNC, response, sizeof(response));
        break;
    }
    case CANVIEW_MSG_TIME_SYNC_RESPONSE: {
        if (!link.sync_request || get(p,8) != link.sync_request || get(p+8,8) != link.sync_request ||
            get(p+32,4) != 1 || get(p+16,8) > get(p+24,8) || get(p+24,8) > INT64_MAX/2 ||
            now - (int64_t)link.sync_request > 150000) {
            return;
        }
        link.clock_delta = ((int64_t)link.sync_request - (int64_t)get(p+16,8) + frame->received_us - (int64_t)get(p+24,8))/2;
        link.sync_request = 0;
        break;
    }
    case CANVIEW_MSG_STATE_SNAPSHOT:
        if (get(p,8) != link.peer_boot || get(p+52,4) != LAB_PROFILE || p[33] || p[36]) {
            return;
        }
        break;
    case CANVIEW_MSG_HEARTBEAT:
        if (get(p,8) != link.peer_boot || p[19] != CANVIEW_LINK_ONLINE) {
            return;
        }
        if (link.sender && state == CANVIEW_LINK_STATE_SYNC && link.snapshot_sent) {
            canview_peer_session_on_message(&candidate, CANVIEW_MSG_STATE_SNAPSHOT, m.now_ms);
        }
        break;
    case CANVIEW_MSG_CAN_BATCH:
        if (!receive_data(&v, frame->received_us)) return;
        break;
    default:
        return;
    }
    /* The codec reserves one RX slot on DELIVER. All payload consumers above
     * finish synchronously or copy their data before the frame goes away. */
    if (canview_peer_session_release_rx(&candidate) != CANVIEW_OK) return;
    link.session = candidate;
    link.last_peer = now;
    if (state != CANVIEW_LINK_ONLINE && candidate.state == CANVIEW_LINK_ONLINE) {
        ESP_LOGI("pair","CANView online session=%08"PRIx32" role=%u",link.sid,role(link.sender));
        (void)pair_radio_log_text("CANView telemetry session online");
    }
}

static void run(void *unused)
{
    (void)unused;
    hexcan_watchdog_subscribe();
    esp_fill_random(&link.boot, sizeof(link.boot));
    reset_link(esp_timer_get_time());
    for (;;) {
        pair_frame_t frame;
        bool got = pair_radio_next(&frame);
        int64_t now = esp_timer_get_time();
        if (now - link.last_peer >= LINK_TIMEOUT_US || (link.sid && now-link.established >= 300000000)) {
            ESP_LOGI("pair","renew session state=%u peer_hello=%u",link.session.state,link.peer_seen);
            pair_radio_log_stats();
            reset_link(now);
        }
        if (got) {
            receive_frame(&frame,now);
        }
        if (now >= link.next_tick) {
            link.next_tick = now + PERIOD_US;
            if (!link.sid || (link.session.state == CANVIEW_LINK_NEGOTIATING && now - link.established < LINK_TIMEOUT_US)) {
                hello();
            }
            if (link.sid && !link.caps_received) {
                caps();
            } else if (link.sid && link.session.state == CANVIEW_LINK_TIME_SYNC && !link.sender) {
                sync_request(now);
            } else if (link.sid && link.session.state == CANVIEW_LINK_STATE_SYNC && link.sender) {
                snapshot();
            } else if (link.sid && link.session.state == CANVIEW_LINK_ONLINE) {
                heartbeat();
            }
        }
        if (link.sender && link.sid && link.session.state == CANVIEW_LINK_ONLINE) {
            send_data(now);
        }
        hexcan_watchdog_feed();
    }
}

esp_err_t tpms_bench_start(bool sender)
{
    link.sender = sender;
    display_queue = xQueueCreate(1, sizeof(tpms_bench_event_t));
    raw_display_queue = xQueueCreate(1, sizeof(tpms_bench_event_t));
    donor_queue = xQueueCreate(1, sizeof(donor_record_t));
    donor_raw_queue = xQueueCreate(1, sizeof(donor_record_t));
    if (!display_queue || !raw_display_queue || !donor_queue || !donor_raw_queue) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = pair_radio_start(sender);
    if (err != ESP_OK) {
        return err;
    }
    if (xTaskCreate(run, "tpms_link", 8192, NULL, 5, NULL) != pdPASS) { return ESP_ERR_NO_MEM; }
    atomic_store(&sender_ready, sender);
    return ESP_OK;
}

bool tpms_bench_receive(tpms_bench_event_t *event)
{
    return event && (xQueueReceive(display_queue, event, pdMS_TO_TICKS(50)) == pdTRUE ||
                     xQueueReceive(raw_display_queue, event, 0) == pdTRUE);
}

void tpms_bench_source(bool donor)
{
    atomic_store(&donor_mode, donor);
}

void tpms_bench_donor_epoch(uint32_t epoch)
{
    atomic_store(&donor_epoch, epoch);
}

bool tpms_bench_donor_publish(const canview_wire_can_batch_t *batch, uint32_t epoch)
{
    if (!batch || !atomic_load(&sender_ready) || !atomic_load(&donor_mode) ||
        epoch != atomic_load(&donor_epoch)) {
        return false;
    }
    uint64_t now = (uint64_t)esp_timer_get_time();
    if (batch->base_time_us > now || now - batch->base_time_us > MAX_SAMPLE_AGE_US) { return false; }
    const canview_wire_can_record_t *first = &batch->records[0];
    bool broadcast = batch->count == 1 && first->bus_id == 1 && first->can_id == 0x593 &&
                     first->dlc == 6 && !first->flags && !first->delta_us;
    if (!broadcast) {
        uint16_t pressure[4];
        int8_t temperature[4];
        uint8_t missing;
        if (!donor_sample_decode(batch, pressure, temperature, &missing)) { return false; }
    }
    donor_record_t sample = {.batch=*batch, .epoch=epoch};
    return xQueueOverwrite(broadcast ? donor_raw_queue : donor_queue, &sample) == pdTRUE;
}

bool tpms_bench_donor_records(const uint8_t *bytes, size_t length)
{
    if (!bytes || (length != 6 && length != 24)) { return false; }
    canview_wire_can_batch_t batch = {.count=length == 6 ? 1 : 3,
                                      .base_time_us=(uint64_t)esp_timer_get_time()};
    for (unsigned i = 0; i < batch.count; ++i) {
        canview_wire_can_record_t *r = &batch.records[i];
        r->bus_id = 1;
        r->can_id = length == 6 ? 0x593 : 0x7de;
        r->dlc = length == 6 ? 6 : 8;
        memcpy(r->data, bytes + i * 8, r->dlc);
    }
    return tpms_bench_donor_publish(&batch, 0);
}
