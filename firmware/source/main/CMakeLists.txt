idf_component_register(SRCS "openex/openrig_catalog.c" "openex/openrig_units.c" "openex/openrig_controls.c" "openex/openrig_icons.c" "openex/openrig_protocol.c" "openex/openrig_caps.c" "openex/openrig_session.c" "openex/openrig_press.c" "openex/openrig_draft.c" "openex/openrig_fx_presets.c" "openex/openrig_router.c" "openex/openrig_usb.c" "openex/openrig_ui.c" "openex/midi_control.c" "openex/control.c" "openex/controller_start.c" "openex/foot.c" "openex/footswitches.c" "openex/CH422G.c" "openex/display.c" "openex/tonex_params.c" "openex/SX1509.c" "openex/usb_comms.c" "openex/usb_tonex_common.c" "openex/usb_midi_device.c" "openex/midi_serial.c" "openex/leds.c" "openex/midi_helper.c" "openex/midi_helper_tonex.c" "openex/LP5562.c" "openex/platform_ws43.c" "openex/ws_io_extension.c" "openex/openrig_crash.c"
                            "rig/openrig_router_songs.c" "rig/songs.c" "rig/songs_ui.c" "rig/songs_web.c" "rig/ui_pages.c" "rig/stage.c" "rig/pedalfw.c" "rig/note_glyphs.c"
                            "shared/main.c" "shared/store.c" "shared/net.c" "shared/web.c" "shared/openrig_mode.c" "shared/openrig_select.c" "shared/openrig_logos.c" "shared/crash.c" "shared/metrics.c"
                            INCLUDE_DIRS "." "openex" "rig" "shared"
                            LDFRAGMENTS "rig/songs_psram.lf"
                            EMBED_TXTFILES "library/starter.json"
                            EMBED_FILES "library/starter.bin" "web/index.html" "web/editor.js" "web/extras.js" "web/desk.js"
                                        "web/import.js" "web/effects.js" 
)                           

target_compile_options(${COMPONENT_LIB} PRIVATE -Werror)

# El manejador del panic se envuelve para guardar el motivo, la tarea y las direcciones en la RAM
# del RTC (openrig_crash.c). El símbolo real sigue siendo el del IDF.
target_link_options(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_panic_handler")
