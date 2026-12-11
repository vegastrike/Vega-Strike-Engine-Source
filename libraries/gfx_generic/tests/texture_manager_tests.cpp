/*
 * texture_manager_tests.cpp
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

#include <gtest/gtest.h>

#include "gfx_generic/texture_manager.h"
#include "vegadisk/vsfilesystem.h"

namespace VSFileSystem {

std::string GetHashName(const std::string &name) {
    return "local:" + name;
}

std::string GetSharedTextureHashName(const std::string &name) {
    return "shared:" + name;
}

}  // namespace VSFileSystem

TEST(TextureManager, GetInstanceReturnsSameInstance) {
    EXPECT_EQ(&TextureManager::GetInstance(), &TextureManager::GetInstance());
}

TEST(TextureManager, SharedHashUsesSharedTextureHash) {
    EXPECT_EQ("shared:textures/ships/fighter.png",
              TextureManager::GetTextureHashName("textures/ships/fighter.png", true));
}

TEST(TextureManager, LocalHashUsesRegularHash) {
    EXPECT_EQ("local:textures/ships/fighter.png",
              TextureManager::GetTextureHashName("textures/ships/fighter.png", false));
}

TEST(TextureManager, HashCombinesNameAndSuffixBeforeHashing) {
    EXPECT_EQ("shared:textures/ships/fighter.ani",
              TextureManager::GetTextureHashName("textures/ships/fighter", ".ani", true));
}
