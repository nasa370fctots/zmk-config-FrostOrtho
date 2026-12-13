/*
 * KeyGlance 用：いま入っているレイヤーと、押している・離したキーを Raw HID でパソコンに知らせる。
 *
 * 送る（32バイトのうち先頭の数バイト。残りは 0）
 *   レイヤー  [0] 'K'  [1] 'L'  [2] 版（1）
 *             [3..6] いま入っているレイヤー（ビットの並び。下位バイトから）
 *             [7] いちばん上のレイヤー
 *   キー      [0] 'K'  [1] 'P'  [2] 版（1）  [3] キーの位置（keymap の並び順）  [4] 1=押した 0=離した
 * 受け取る（問い合わせ）
 *   [0] 'K'  [1] 'Q'  → すぐに今のレイヤーを送り返す
 *
 * 送るのはワークキューに回し、キー処理を待たせない。順番を保つため、知らせることはいったん列に並べる。
 */
#include <zephyr/kernel.h>
#include <zmk/event_manager.h>
#include <zmk/events/layer_state_changed.h>
#include <zmk/events/position_state_changed.h>
#include <zmk/keymap.h>
#include <raw_hid/events.h>

#include <zephyr/logging/log.h>
LOG_MODULE_DECLARE(zmk, CONFIG_ZMK_LOG_LEVEL);

#define KIND_LAYERS 0
#define KIND_KEY 1

struct note {
    uint8_t kind;
    uint8_t position;
    uint8_t pressed;
};

K_MSGQ_DEFINE(notes, sizeof(struct note), 32, 1);

static uint8_t report[8];

static void send_layers(void) {
    uint32_t mask = (uint32_t)zmk_keymap_layer_state();
    report[0] = 'K';
    report[1] = 'L';
    report[2] = 1;
    report[3] = mask & 0xFF;
    report[4] = (mask >> 8) & 0xFF;
    report[5] = (mask >> 16) & 0xFF;
    report[6] = (mask >> 24) & 0xFF;
    report[7] = zmk_keymap_highest_layer_active();
    raise_raw_hid_sent_event((struct raw_hid_sent_event){.data = report, .length = 8});
}

static void send_key(uint8_t position, uint8_t pressed) {
    report[0] = 'K';
    report[1] = 'P';
    report[2] = 1;
    report[3] = position;
    report[4] = pressed;
    report[5] = 0;
    report[6] = 0;
    report[7] = 0;
    raise_raw_hid_sent_event((struct raw_hid_sent_event){.data = report, .length = 8});
}

static void drain(struct k_work *work) {
    struct note n;
    while (k_msgq_get(&notes, &n, K_NO_WAIT) == 0) {
        if (n.kind == KIND_LAYERS) {
            send_layers();
        } else {
            send_key(n.position, n.pressed);
        }
    }
}

static K_WORK_DEFINE(drain_work, drain);

static void push(struct note n) {
    if (k_msgq_put(&notes, &n, K_NO_WAIT) != 0) {
        // 列があふれたら古いものを捨てて、レイヤーの最新状態だけは必ず届ける
        k_msgq_purge(&notes);
        struct note layers = {.kind = KIND_LAYERS};
        k_msgq_put(&notes, &layers, K_NO_WAIT);
    }
    k_work_submit(&drain_work);
}

static int on_layer_state_changed(const zmk_event_t *eh) {
    if (as_zmk_layer_state_changed(eh)) {
        push((struct note){.kind = KIND_LAYERS});
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(keyglance_layer, on_layer_state_changed);
ZMK_SUBSCRIPTION(keyglance_layer, zmk_layer_state_changed);

static int on_position_state_changed(const zmk_event_t *eh) {
    const struct zmk_position_state_changed *ev = as_zmk_position_state_changed(eh);
    if (ev && ev->position < 256) {
        push((struct note){.kind = KIND_KEY, .position = (uint8_t)ev->position, .pressed = ev->state ? 1 : 0});
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(keyglance_key, on_position_state_changed);
ZMK_SUBSCRIPTION(keyglance_key, zmk_position_state_changed);

static int on_raw_hid_received(const zmk_event_t *eh) {
    struct raw_hid_received_event *ev = as_raw_hid_received_event(eh);
    if (ev && ev->length >= 2 && ev->data[0] == 'K' && ev->data[1] == 'Q') {
        push((struct note){.kind = KIND_LAYERS});
    }
    return ZMK_EV_EVENT_BUBBLE;
}

ZMK_LISTENER(keyglance_query, on_raw_hid_received);
ZMK_SUBSCRIPTION(keyglance_query, raw_hid_received_event);
