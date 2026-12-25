/*
  Copyright (C) 2026  OpenEX | RIG
  Factory presets table: Copyright (c) 2026 askit.fun (MIT)

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at http://www.apache.org/licenses/LICENSE-2.0
  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
  WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.

  Los presets de estudio por bloque de la app y los favoritos propios de la placa.
  La tabla sale de `fx_favorites.rs` de la etiqueta fijada (factory_presets), sin cambiar un dato.

  OpenRig data reproduced from tonex-one/software/app/src/fx_favorites.rs
  of OpenRig v1.5.20 (pedal firmware 1.3.83).
  Source: references/openrig-tonex-one@v1.5.20, sha256 dc1f848394c254879f0a82a262a1fc71bb1ac7632d7017732b7be79f7de12b0a.
  The OpenRig data remains under the MIT License, Copyright (c) 2026
  askit.fun.

  Permission is hereby granted, free of charge, to any person obtaining a copy
  of this software and associated documentation files (the "Software"), to deal
  in the Software without restriction, including without limitation the rights
  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
  copies of the Software, and to permit persons to whom the Software is
  furnished to do so, subject to the following conditions:

  The above copyright notice and this permission notice shall be included in all
  copies or substantial portions of the Software.

  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
  SOFTWARE.
*/

#include <stdio.h>
#include <string.h>

#include "esp_err.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "openrig_fx_presets.h"

const OpenRigFactoryPreset openrig_factory_presets[] =
{
    {  0, "Sentry/Zuul Tight Expander",   2, {  58,  92,  24,  18 } },
    {  0, "Smooth Natural Expander",   2, {  46,  48,  64,  52 } },
    {  0, "Tight Djent Chug",   1, {  62,  18,  12,   0 } },
    {  0, "Classic Rock Gate",   0, {  42,  34,  24,   0 } },
    {  0, "Gentle Clean Damp",   0, {  28,  52,  36,  32 } },
    {  1, "Nashville Chicken Pickin'",   2, {  80,  52,   0,  64 } },
    {  1, "Gilmour Lead Sustain",   3, {  96,  82,  20,  64 } },
    {  1, "Funk Parallel Squash",   4, {  90,  45,  72,  64 } },
    {  1, "Always-On Smooth Opto",   0, {  52,  48,  20,  64 } },
    {  1, "CS-3 Country Tick",   5, {  72,  20,  76,  64 } },
    {  1, "Cali76 Punch",   6, {  64,  30,  40,  64 } },
    {  1, "All-Buttons Crush",   6, {  84, 127,  30,  64 } },
    {  1, "Orange Squeezer Jangle",   7, {  72,  80,   0,  64 } },
    {  1, "Studio VCA Leveller",   1, {  62,  52,  84,  64 } },
    {  1, "Endless Lead Limiter",   1, {  92, 127,  30,  64 } },
    {  9, "Thick Sub Bass (-1 Oct)",   0, {  86, 110,  76,  52 } },
    {  9, "12-String Shimmer (+1)",   1, {  62, 112,  98,  44 } },
    {  9, "Cathedral Organ (-1/+1)",   2, {  80,  76,  98,  86 } },
    {  9, "80s Eventide Doubler",   3, {  34,  76,  64,  96 } },
    {  9, "Drop Eb (-1 Semi)",   5, {  11,  32, 108, 127 } },
    {  9, "Drop D Standard (-2 Semi)",   5, {  21,  36, 108, 127 } },
    {  9, "Drop C# (-3 Semi)",   5, {  32,  42, 104, 127 } },
    {  9, "Drop C (-4 Semi)",   5, {  42,  48, 100, 127 } },
    {  9, "5th Harmony (+7 Semi)",   4, { 101,  64,  92,  48 } },
    {  9, "Glide: Octave Rise",   7, {  95,  34,  49, 127 } },
    {  9, "Glide: Fifth Bend Up",   7, {  81,  52,  52, 127 } },
    {  9, "Glide: Octave Dive",   7, {  32,  70,  24, 127 } },
    { 10, "70s Funk Auto-Wah",   0, {  74,  84,  68, 112 } },
    { 10, "Deep Funk Down-Wah",   1, {  78,  86,  64, 114 } },
    { 10, "Cocked CryBaby Mid-Boost",   2, {  62,  76,  58, 102 } },
    { 10, "Q-Tron Quack Bandpass",   3, {  72,  92,  72, 118 } },
    { 10, "Space LFO Filter Sweep",   4, {  26,  78,  76, 104 } },
    {  2, "Tight Metal TS808 Boost",   0, {  14,  78,  96,   0 } },
    {  2, "Blues TS808 Grit",   0, {  68,  64,  74,  14 } },
    {  2, "Transparent Klon Edge",   1, {  36,  72,  86,  28 } },
    {  2, "Classic ProCo RAT",   2, {  72,  58,  76,   0 } },
    {  2, "Singing Big Muff Fuzz",   3, {  88,  62,  74,   0 } },
    {  2, "Open Bluesbreaker",   4, {  48,  74,  82,  18 } },
    {  2, "Classic Treble Boost",   5, {  64,  82,  92,   0 } },
    {  4, "Fender '65 Twin Clean",   1, {  34,  48,  68,  64 } },
    {  4, "Fender '59 Bassman Blues",   2, {  58,  72,  64,  64 } },
    {  4, "Vox AC30 Chime Crunch",   5, {  62,  74,  70,  64 } },
    {  4, "Marshall Plexi Classic Rock",   6, {  74,  82,  68,  64 } },
    {  4, "Marshall JCM800 80s Lead",   7, {  80,  68,  68,  64 } },
    {  4, "Mesa Dual Rectifier Metal",   9, {  82,  62,  66,  64 } },
    {  4, "Peavey 5150 Tight Djent",  11, {  78,  56,  72,  64 } },
    {  4, "Soldano SLO-100 Singing",  12, {  84,  64,  68,  64 } },
    {  4, "Ampeg SVT Classic Bass",  15, {  54,  72,  60,  66 } },
    {  5, "Flat Reference",   0, {  64,  64,  64,  64 } },
    {  5, "Modern Metal Scoop",   1, {  78,  38,  82,  78 } },
    {  5, "Lead Mid-Cut Boost",   2, {  58,  86,  70,  74 } },
    {  5, "Studio Sparkle",   3, {  60,  62,  84,  88 } },
    {  6, "Lush 80s Tri-Chorus",   1, {  22,  62,  58,  36 } },
    {  6, "Clean Jazz Chorus",   0, {  26,  48,  46,  18 } },
    {  6, "Classic Electric Flanger",   2, {  18,  68,  60,  72 } },
    {  6, "70s Jet Flanger",   3, {  14,  82,  76,  86 } },
    {  6, "Lo-Fi Pitch Vibrato",   4, {  46,  52, 118,   0 } },
    { 11, "Script Phase 90",   0, {  28,  74,  66,  58 } },
    { 11, "Deep 8-Stage Swirl",   1, {  20,  84,  72,  76 } },
    { 11, "Psychedelic Uni-Vibe",   2, {  36,  80,  74,  52 } },
    { 11, "Twin Optical Tremolo",   3, {  44,  74,  86,  12 } },
    { 11, "Brownface Harmonic Trem",   4, {  38,  80,  92,  64 } },
    { 11, "Slow Leslie Swirl",   5, {  18,  66,  84,  70 } },
    { 11, "Fast Leslie Rotary",   5, {  84,  78,  88,  80 } },
    {  7, "Warm Tape Echo",   0, {  96,  54,  42,  48 } },
    {  7, "Dotted-8th Ping-Pong",   1, {  92,  58,  48,  74 } },
    {  7, "Crisp Lead Digital",   2, {  88,  42,  34,  96 } },
    {  7, "Dark Analog BBD",   3, {  76,  52,  44,  34 } },
    {  7, "Ambient Modulated Echo",   4, { 108,  68,  52,  72 } },
    {  7, "Rockabilly Slapback",   5, {  64,  18,  54,  62 } },
    {  7, "Backwards Swell",   7, {  74,  30,  70,  90 } },
    {  7, "Long Reverse Wash",   7, { 127,  55,  80,  70 } },
    {  8, "Lush Concert Hall",   0, {  74,  48,  42,  98 } },
    {  8, "Studio Gold Plate",   1, {  64,  34,  38,  90 } },
    {  8, "Surf Drip Spring",   2, {  70,  38,  52,  72 } },
    {  8, "Intimate Studio Room",   3, {  46,  56,  32,  76 } },
    {  8, "Angelic Ambient Shimmer",   4, {  98,  36,  58,  86 } },
    {  8, "Vocal Studio Plate",   5, {  64,  40,  44, 100 } },
    {  8, "Short Bright Plate",   5, {  36,  18,  40, 110 } },
    {  8, "Endless Cloud",   6, {  90,  50,  60, 127 } },
    {  8, "Frozen Cloud Pad",   6, { 127,  40,  74, 127 } },
    {  8, "Heavenly Shimmer Plate",   7, { 100,  36,  52,  84 } },
    {  8, "Shimmer Swell",   7, { 127,  30,  60, 104 } },
    { 13, "Mesa Boogie 4x12 (Celestion V30)",   1, {  42,  92,  64,   0 } },
    { 13, "Marshall 1960A 4x12 (Greenback G12M)",   2, {  38,  86,  64,   0 } },
    { 13, "Marshall 1960B 4x12 (Celestion G12T-75)",   3, {  40,  96,  64,   0 } },
    { 13, "Orange PPC412 4x12 (Dark V30)",   5, {  36,  80,  66,   0 } },
    { 13, "Fender '65 Twin 2x12 (Jensen C12K)",   8, {  28, 108,  64,   0 } },
    { 13, "Vox AC30 2x12 (Celestion Alnico Blue)",   9, {  32, 100,  64,   0 } },
    { 13, "Ampeg SVT-810E 8x10 Fridge (Bass)",  15, {  12,  82,  66,   0 } },
    { 16, "RC Booster: Clean Lift",   0, {  40,  64,  64,  64 } },
    { 16, "RC Booster: Bright Lead Push",   0, {  96,  84,  58,  56 } },
    { 16, "Fuzz Face Ge: Hendrix Smooth",   1, { 110,  64,  60, 127 } },
    { 16, "Fuzz Face Ge: Cleaned Up (Vol 7)",   1, { 120,  64,  72,  70 } },
    { 16, "Fuzz Face Si: Gilmour Lead",   2, { 100,  70,  56, 127 } },
    { 16, "Fuzz Face Si: Starved Sputter",   2, { 127,  12,  64, 127 } },
    { 17, "Cranked Stack Howl (Auto)",   0, {  96,  64,  90,  30 } },
    { 17, "Octave Scream Lead (Auto)",   1, {  90,  50, 100,  40 } },
    { 17, "Slow Bloom, Ambient Swell",   0, {  80, 110, 120,  70 } },
    { 17, "Fifth Harmonic Sustainer",   2, {  84,  40, 110,  20 } },
    { 17, "On-Demand Feedback (Hold)",   4, { 100,  10, 127,  25 } },
    { 17, "Two-Octave Whistle (Hold)",   7, {  70,  20, 127,  50 } },
    { 15, "Ambient Organ Pad (Latch)",   0, {  96,  42,  72,  74 } },
    { 15, "Instant Chord Hold (Latch)",   0, {  92,  14,  48,  96 } },
    { 15, "Momentary Sustain Swell",   1, { 100,  32,  60,  82 } },
};

const uint16_t openrig_factory_preset_count =
    (uint16_t)(sizeof(openrig_factory_presets) / sizeof(openrig_factory_presets[0]));

uint8_t openrig_factory_category(uint8_t block)
{
    // FX_GATE..FX_DYNEQ de pod-midi, en orden, y su categoría del pedal (FXCAT_* de fw/fx.h).
    static const uint8_t category[19] = { 1, 2, 3, 32, 32, 4, 6, 9, 10, 8, 5, 7, 33, 33, 11, 12, 13, 14, 15 };

    return (block < 19U) ? category[block] : 0U;
}

#define OPENRIG_FAVORITE_NVS_NAMESPACE "storage"
#define OPENRIG_FAVORITE_NVS_KEY       "favs"

static OpenRigFavorite favorites[OPENRIG_FAVORITE_MAX];
static uint8_t favorite_count;
static uint8_t favorites_loaded;

static void openrig_favorite_load(void)
{
    nvs_handle_t handle;
    size_t size = sizeof(favorites);

    favorites_loaded = 1;
    favorite_count = 0;
    if (nvs_open(OPENRIG_FAVORITE_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK)
        return;
    if (nvs_get_blob(handle, OPENRIG_FAVORITE_NVS_KEY, favorites, &size) == ESP_OK)
        favorite_count = (uint8_t)((size / sizeof(OpenRigFavorite)) <= OPENRIG_FAVORITE_MAX ?
                                   (size / sizeof(OpenRigFavorite)) : OPENRIG_FAVORITE_MAX);
    nvs_close(handle);
}

static void openrig_favorite_store(void)
{
    nvs_handle_t handle;

    if (nvs_open(OPENRIG_FAVORITE_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK)
        return;
    nvs_set_blob(handle, OPENRIG_FAVORITE_NVS_KEY, favorites,
                 (size_t)favorite_count * sizeof(OpenRigFavorite));
    nvs_commit(handle);
    nvs_close(handle);
}

uint8_t openrig_favorite_count(void)
{
    if (!favorites_loaded)
        openrig_favorite_load();
    return favorite_count;
}

const OpenRigFavorite* openrig_favorite(uint8_t index)
{
    if (!favorites_loaded)
        openrig_favorite_load();
    return (index < favorite_count) ? &favorites[index] : NULL;
}

void openrig_favorite_add(uint8_t category, uint8_t model, const uint8_t* p, const char* name)
{
    OpenRigFavorite* entry;

    if (!favorites_loaded)
        openrig_favorite_load();
    if (favorite_count >= OPENRIG_FAVORITE_MAX)
        return;
    entry = &favorites[favorite_count++];
    entry->category = category;
    entry->model = model;
    memcpy(entry->p, p, sizeof(entry->p));
    snprintf(entry->name, sizeof(entry->name), "%s", (name != NULL) ? name : "");
    openrig_favorite_store();
}

void openrig_favorite_remove(uint8_t index)
{
    if (!favorites_loaded)
        openrig_favorite_load();
    if (index >= favorite_count)
        return;
    for (uint8_t row = index; (row + 1) < favorite_count; row++)
        favorites[row] = favorites[row + 1];
    favorite_count--;
    openrig_favorite_store();
}