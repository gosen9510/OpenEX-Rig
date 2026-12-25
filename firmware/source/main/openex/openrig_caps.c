/*
  Capacidades del pedal según el firmware que anuncia. Ver openrig_caps.h.
*/

#include "openrig_caps.h"

#include <string.h>

void openrig_caps_init(OpenRigCaps* caps)
{
    if (caps != NULL)
        memset(caps, 0, sizeof(*caps));
}

uint8_t openrig_caps_at_least(const OpenRigCaps* caps, uint8_t major, uint8_t minor, uint8_t patch)
{
    if ((caps == NULL) || (caps->known == 0))
        return 0;

    if (caps->major != major)
        return (uint8_t)(caps->major > major);
    if (caps->minor != minor)
        return (uint8_t)(caps->minor > minor);

    return (uint8_t)(caps->patch >= patch);
}

void openrig_caps_from_hello(OpenRigCaps* caps, uint8_t major, uint8_t minor, uint8_t patch,
                             uint16_t features, uint8_t slots)
{
    if (caps == NULL)
        return;

    openrig_caps_init(caps);
    caps->known = 1;
    caps->major = major;
    caps->minor = minor;
    caps->patch = patch;
    caps->features = features;
    caps->slots = slots;

    caps->feature_looper = (uint8_t)((features & OPENRIG_FEATURE_LOOPER) != 0);
    caps->feature_tuner = (uint8_t)((features & OPENRIG_FEATURE_TUNER) != 0);
    caps->feature_meters = (uint8_t)((features & OPENRIG_FEATURE_METERS) != 0);
    caps->feature_preset_names = (uint8_t)((features & OPENRIG_FEATURE_PRESET_NAMES) != 0);
    caps->feature_blocks = (uint8_t)((features & OPENRIG_FEATURE_BLOCKS) != 0);
    caps->feature_chain = (uint8_t)((features & OPENRIG_FEATURE_CHAIN) != 0);
    caps->feature_slots_150 = (uint8_t)((features & OPENRIG_FEATURE_SLOTS_150) != 0);

    // Las versiones salen de las constantes del driver de la app y de la tabla de comandos del
    // firmware (cada una con su versión en el comentario).
    caps->sysex_parameters = openrig_caps_at_least(caps, 1, 3, 46);
    caps->mmc_map = openrig_caps_at_least(caps, 1, 3, 47);
    caps->clear_slot = openrig_caps_at_least(caps, 1, 3, 49);
    caps->usb_audio = openrig_caps_at_least(caps, 1, 3, 53);
    caps->spectrum = openrig_caps_at_least(caps, 1, 3, 54);
    caps->block_type = openrig_caps_at_least(caps, 1, 3, 55);
    caps->asset_info = openrig_caps_at_least(caps, 1, 3, 60);
    caps->dyneq = openrig_caps_at_least(caps, 1, 3, 61);
    caps->nam_calibration = openrig_caps_at_least(caps, 1, 3, 62);
    caps->pedal_lock = openrig_caps_at_least(caps, 1, 3, 70);
    caps->flash_backup = openrig_caps_at_least(caps, 1, 3, 70);
    caps->shimmer = openrig_caps_at_least(caps, 1, 3, 71);
    caps->dyneq_per_block = openrig_caps_at_least(caps, 1, 3, 73);
    caps->hardware_report = openrig_caps_at_least(caps, 1, 3, 74);
    caps->knob_lock = openrig_caps_at_least(caps, 1, 3, 74);
    caps->eq_per_block = openrig_caps_at_least(caps, 1, 3, 77);
    caps->no_hiss_compressor = openrig_caps_at_least(caps, 1, 3, 77);
    caps->select_slot_high = openrig_caps_at_least(caps, 1, 4, 0);
}
