/*
  Copyright (C) 2026  OpenEX | RIG

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at http://www.apache.org/licenses/LICENSE-2.0
  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS, WITHOUT
  WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.

  Los presets de estudio por bloque de la app (fx_favorites.rs: factory_presets) y los favoritos
  propios de la placa, que van en su NVS. La tabla es Copyright (c) 2026 askit.fun (MIT): el aviso
  completo, con la fuente y su sha256, está en openrig_fx_presets.c.
*/

#pragma once

#include <stdint.h>

typedef struct
{
    uint8_t block;          // el bloque efectivo de la app (FX_* de pod-midi)
    const char* name;
    uint8_t model;
    uint8_t p[4];
} OpenRigFactoryPreset;

extern const OpenRigFactoryPreset openrig_factory_presets[];
extern const uint16_t openrig_factory_preset_count;

// La categoría del pedal de un bloque efectivo de la app (FXCAT_* de fw/fx.h), o 0 si no tiene.
uint8_t openrig_factory_category(uint8_t block);

// Los favoritos propios de la placa.
#define OPENRIG_FAVORITE_MAX 16
#define OPENRIG_FAVORITE_NAME 20

typedef struct
{
    uint8_t category;       // la categoría del pedal a la que pertenece
    uint8_t model;
    uint8_t p[4];
    char name[OPENRIG_FAVORITE_NAME];
} OpenRigFavorite;

uint8_t openrig_favorite_count(void);
const OpenRigFavorite* openrig_favorite(uint8_t index);
void openrig_favorite_add(uint8_t category, uint8_t model, const uint8_t* p, const char* name);
void openrig_favorite_remove(uint8_t index);