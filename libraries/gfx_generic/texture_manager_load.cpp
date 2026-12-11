/*
 * texture_manager_load.cpp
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

#include "gfx_generic/texture_manager.h"
#include "vegadisk/vsfilesystem.h"

Texture *TextureManager::GetTexture(std::string const &name, enum FILTER mipmap) {
    std::string hash_name = VSFileSystem::GetHashName(name);
    auto        it        = texture_map_.find(hash_name);
    if (it != texture_map_.end()) {
        return it->second;
    }

    hash_name = VSFileSystem::GetSharedTextureHashName(name);
    it        = texture_map_.find(hash_name);
    if (it != texture_map_.end()) {
        return it->second;
    }

    // Need to create/load texture
    Texture *texture = new Texture(name.c_str(), 0, mipmap, TEXTURE2D, TEXTURE_2D, GFXTRUE);
    texture_vec_.push_back(texture);
    texture_map_.insert(std::make_pair(hash_name, texture));

    return texture;
}

Texture *TextureManager::GetTexture(std::string const &name, bool shared, FILTER mipmap) {
    std::string hash_name = GetTextureHashName(name, shared);
    const auto  iterator  = texture_map_.find(hash_name);
    if (iterator != texture_map_.end()) {
        return iterator->second;
    }

    // Need to create/load texture
    Texture *texture = new Texture(hash_name.c_str(), 0, mipmap, TEXTURE2D, TEXTURE_2D, GFXTRUE);
    texture_vec_.push_back(texture);
    texture_map_.insert(std::make_pair(hash_name, texture));

    return texture;
}
