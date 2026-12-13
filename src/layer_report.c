/*
 * KeyGlance 用：いま入っているレイヤーを Raw HID でパソコンに知らせる。
 *
 * 送る（32バイトのうち先頭8バイト。残りは 0）
 *   [0] 'K'  [1] 'L'  [2] 版（1）
 *   [3..6] いま入っているレイヤー（ビットの並び。下位バイトから）
 *   [7] いちばん上のレイヤー
 * 受け取る（問い合わせ）
 *   [0] 'K'  [1] 'Q'  → すぐに今の状態を送り返す
 *
 * レイヤーが変わるたびに送る。送るのはワークキューに回し、キー処理を待たせない。
 */
#include <zephyr/kernel.h>
#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/keymap.h>
#include <raw_hid/events.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

static uint8_t report[8];

static void send_layers(struct k_work *work) {
    uint32_t mask = (uint32_t)zmk_keymap_layer_state();
    report[0] = 'K';
    report[1] = 'L';
    report[2] = 1;
    report[3] = mask & 0xFF;
    report[4] = (mask >> 8) & 0xFF;
    report[5] = (mask >> 16) & 0xFF;
    report[6] = (mask >> 24) & 0xFF;
    report[7] = zmk_keymap_highest_layer_active();
    raise_raw_hid_sent_event((struct raw_hid_sent_event){.data = report, .length = sizeof(report)});
}

static K_WORK_DEFINE(send_work, send_layers);

static int on_layer_state_changed(const zmk_event_t *eh) {
    if (as_zmk_layer_state_changed(eh)) {
        k_work_submit(&send_work);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(keyglance_layer, on_layer_state_changed);
ZMK_SUBSCRIPTION(keyglance_layer, zmk_layer_state_changed);

static int on_raw_hid_received(const zmk_event_t *eh) {
    struct raw_hid_received_event *ev = as_raw_hid_received_event(eh);
    if (ev && ev->length >= 2 && ev->data[0] == 'K' && ev->data[1] == 'Q') {
        k_work_submit(&send_work);
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(keyglance_query, on_raw_hid_received);
ZMK_SUBSCRIPTION(keyglance_query, raw_hid_received_event);
