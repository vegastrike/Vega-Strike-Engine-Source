/*
 * texture_manager.h
 *
 * Vega Strike - Space Simulation, Combat and Trading
 * Copyright (C) 2001-2026 The Vega Strike Contributors:
 * Project creator: Daniel Horn
 * Original development team: As listed in the AUTHORS file
 * Current development team: Roy Falk, Benjamen R. Meyer, Stephen G. Tuggy
 *
 * https://github.com/vegastrike/Vega-Strike-Engine-Source
 *
 * This file is part of Vega Strike.
 *
 * Vega Strike is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Vega Strike is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Vega Strike.  If not, see <https://www.gnu.org/licenses/>.
 */
#ifndef VEGA_STRIKE_LIBRARIES_GFX_GENERIC_TEXTURE_MANAGER_H
#define VEGA_STRIKE_LIBRARIES_GFX_GENERIC_TEXTURE_MANAGER_H

#include <unordered_map>
#include <vector>

#include "gfx/aux_texture.h"

class TextureManager {
    std::vector<Texture *> texture_vec_;
    std::unordered_map<std::string, Texture *> texture_map_;

    TextureManager();

public:
    static TextureManager &GetInstance();

    static std::string GetTextureHashName(const std::string &s, bool shared);

    static std::string GetTextureHashName(const std::string &s, const std::string &a, bool shared);

    Texture *GetTexture(std::string const &name, enum FILTER mipmap);

    Texture *GetTexture(std::string const &name, bool shared, FILTER mipmap);
};

#endif //VEGA_STRIKE_LIBRARIES_GFX_GENERIC_TEXTURE_MANAGER_H
