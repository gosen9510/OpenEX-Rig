// The captures: how to get to each screen, touching it as a player would. A new screen = a function
// here and a line in SCENES. The name is the file name of the capture.

static void mode_selector(void) { selector(); }

// ---- OpenEX (Controller mode)

static void stage(void)          { openex(); }
static void stage_no_pedal(void) { sim_pedal = false; openex(); }
static void tuner(void)          { sim_tuner = true; openex(); }
static void tempo(void)          { openex(); tap1("BPM"); }
static void rename_preset(void)  { openex(); tap("RENAME"); }
static void save_preset(void)    { openex(); tap1("SAVE"); }
static void bluetooth(void)      { openex(); tap("BT: "); }

static void presets(void)        { openex(); tap("PRESETS"); }
static void preset_menu(void)    { presets(); hold("Clean Chime"); }

static void blocks(void)         { openex(); tap("BLOCKS"); }
static void split(void)          { blocks(); tap("SPLIT"); }
static void block_editor(void)   { blocks(); hold_block(8); }
static void block_type(void)     { block_editor(); tap("TYPE"); }
static void block_model(void)    { block_editor(); tap("MODEL"); }
static void block_presets(void)  { block_editor(); tap("PRESETS"); }
static void block_extra(void)    { block_editor(); tap("EXTRA"); }
static void four_tap(void)       { blocks(); hold_block(9); tap("EXTRA"); tap("TIMELINE"); }
static void eq(void)             { blocks(); hold_block(5); tap("EXTRA"); }
static void cab_mics(void)       { blocks(); hold_block(12); tap("MIC"); }

static void global(void)         { openex(); tap("GLOBAL"); }
static void knobs(void)          { global(); tap("KNOBS"); }
static void wifi(void)           { global(); tap("WIFI"); }
static void pedal(void)          { global(); tap("PEDAL  "); }
static void midi_map(void)       { pedal(); tap("MIDI MAP"); }
static void ext_cycle(void)      { pedal(); tap("EXT CYCLE"); }

static void looper(void)         { openex(); tap("LOOPER"); }

// ---- Tonex Rig (Songs mode)

static void songs(void)          { rig(); }
static void songs_edit(void)     { rig(); tap("Edit"); }
static void songs_button(void)   { songs_edit(); tap("Verse"); }
static void songs_job(void)      { songs_button(); tap("Change what this button does"); }
static void menu(void)           { rig(); tap("Menu"); }
static void setlists(void)       { menu(); tap("  Setlists"); }
static void song_list(void)      { menu(); tap("Songs in this setlist"); }
static void sounds(void)         { menu(); tap("  Sounds"); }
static void master_eq(void)      { menu(); tap("Volume and EQ"); }
static void part_adjust(void)    { menu(); tap("Adjust the part"); }
static void part_block(void)     { part_adjust(); tap("Analog BBD"); }
static void rig_tuner(void)      { menu(); tap("Tuner"); run(200); }
static void rig_wifi_off(void)   { menu(); tap("WiFi and web page"); }
static void rig_wifi_on(void)    { sim_wifi = true; rig_wifi_off(); }
static void rig_midi(void)       { menu(); tap("MIDI controller"); }
static void rig_update(void)     { menu(); tap("Update from a PC"); }

static const struct {
    const char* name;
    void (*draw)(void);
} SCENES[] = {
    { "screen-mode-selector", mode_selector },

    { "screen-openex-stage", stage },
    { "screen-openex-stage-no-pedal", stage_no_pedal },
    { "screen-openex-tuner", tuner },
    { "screen-openex-tempo", tempo },
    { "screen-openex-rename", rename_preset },
    { "screen-openex-save", save_preset },
    { "screen-openex-bluetooth", bluetooth },
    { "screen-openex-presets", presets },
    { "screen-openex-preset-menu", preset_menu },
    { "screen-openex-blocks", blocks },
    { "screen-openex-split", split },
    { "screen-openex-editor", block_editor },
    { "screen-openex-block-type", block_type },
    { "screen-openex-block-model", block_model },
    { "screen-openex-block-presets", block_presets },
    { "screen-openex-block-extra", block_extra },
    { "screen-openex-4tap", four_tap },
    { "screen-openex-eq", eq },
    { "screen-openex-cab-mics", cab_mics },
    { "screen-openex-global", global },
    { "screen-openex-knobs", knobs },
    { "screen-openex-wifi", wifi },
    { "screen-openex-pedal", pedal },
    { "screen-openex-midi-map", midi_map },
    { "screen-openex-ext-cycle", ext_cycle },
    { "screen-openex-looper", looper },

    { "screen-rig-songs", songs },
    { "screen-rig-edit", songs_edit },
    { "screen-rig-button", songs_button },
    { "screen-rig-button-job", songs_job },
    { "screen-rig-menu", menu },
    { "screen-rig-setlists", setlists },
    { "screen-rig-song-list", song_list },
    { "screen-rig-sounds", sounds },
    { "screen-rig-master-eq", master_eq },
    { "screen-rig-part", part_adjust },
    { "screen-rig-block", part_block },
    { "screen-rig-tuner", rig_tuner },
    { "screen-rig-wifi-off", rig_wifi_off },
    { "screen-rig-wifi-on", rig_wifi_on },
    { "screen-rig-midi", rig_midi },
    { "screen-rig-update", rig_update },
};
