# De tonex-rig (MIT, ver LICENSE). La sesión y el USB solo arrancan en el modo canciones.
idf_component_register(SRCS "orl_codec.c" "orl_preset.c" "orl_bundle.c" "orl_session.c" "orl_slots.c" "orl_usb.c"
                       INCLUDE_DIRS "include"
                       PRIV_REQUIRES esp_timer espressif__usb)
