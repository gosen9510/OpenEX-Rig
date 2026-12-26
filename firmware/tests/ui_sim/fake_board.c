// Fakes of what both programs share: board, WiFi, Bluetooth MIDI and crash records.
#include <string.h>

#include "board.h"
#include "crash.h"
#include "midi_control.h"
#include "net.h"
#include "openrig_crash.h"
#include "openrig_midi_learn.h"
#include "sim.h"

// The screen is already set up by the simulator.
void board_set_upside_down(bool on) { (void)on; }
esp_err_t board_init(void) { return ESP_OK; }
void board_lvgl_lock(void) { }
void board_lvgl_unlock(void) { }
void board_download_mode(void) { }
bool board_switches_ok(void) { return true; }

void net_get(net_info_t* out)
{
    memset(out, 0, sizeof(*out));
    strcpy(out->pass, "kd7mwp3xqa");
    strcpy(out->code, "482913");
    if (sim_wifi)
    {
        out->state = NET_HOTSPOT;
        strcpy(out->name, "ToneX-Rig-5460");
        strcpy(out->ip, "192.168.4.1");
    }
}
void net_on(bool on) { sim_wifi = on; }
bool net_wanted(void) { return sim_wifi; }
void net_use_hotspot(bool hotspot) { (void)hotspot; }

void midi_bluetooth_get_status(midi_bluetooth_status_t* status)
{
    memset(status, 0, sizeof(*status));
    status->connected = 1;
    status->remembered = 1;
    strcpy(status->device_name, "Chocolate");
}

static const midi_bluetooth_device_t DEVICES[] = {
    { "Chocolate", { 0 }, -48 },
    { "FootCtrl Plus", { 0 }, -71 },
};
void midi_bluetooth_scan_restart(void) { }
uint8_t midi_bluetooth_scan_count(void) { return 2; }
uint8_t midi_bluetooth_scan_get(uint8_t index, midi_bluetooth_device_t* out)
{
    if (index >= 2)
        return 0;
    *out = DEVICES[index];
    return 1;
}
void midi_bluetooth_connect(uint8_t index) { (void)index; }
void midi_bluetooth_disconnect(void) { }
void midi_delete_bluetooth_bonds(void) { }
void openrig_midi_set_learn_callback(openrig_midi_learn_callback_t callback) { (void)callback; }

const OpenRigCrashInfo* openrig_crash_info(void)
{
    static const OpenRigCrashInfo none;
    return &none;
}
bool crash_wifi_off(void) { return false; }
