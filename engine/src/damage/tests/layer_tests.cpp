/*
 * layer_tests.cpp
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

#include "damage/damageable_layer.h"
#include "damage/core_vector.h"

// Demonstrate some basic assertions.
TEST(Layer, Sanity) {
    DamageableLayer layer = DamageableLayer(DamageLayer::hull, FacetConfiguration::four, 10, Damage(1.0,1.0), true);

    EXPECT_EQ(layer.GetFacetIndex(CoreVector(0, 0, 0)), 0);

    EXPECT_EQ(layer.GetFacetIndex(CoreVector(1, 0, 1)), 0);
    EXPECT_EQ(layer.GetFacetIndex(CoreVector(1, 0, 2)), 2);
    EXPECT_EQ(layer.GetFacetIndex(CoreVector(2, 0, 1)), 0);

    EXPECT_EQ(layer.GetFacetIndex(CoreVector(-1, 0, 1)), 2);
    EXPECT_EQ(layer.GetFacetIndex(CoreVector(-1, 0, 2)), 2);
    EXPECT_EQ(layer.GetFacetIndex(CoreVector(-2, 0, 1)), 1);

    EXPECT_EQ(layer.GetFacetIndex(CoreVector(1, 0, -1)), 0);
    EXPECT_EQ(layer.GetFacetIndex(CoreVector(1, 0, -2)), 3);
    EXPECT_EQ(layer.GetFacetIndex(CoreVector(2, 0, -1)), 0);

    EXPECT_EQ(layer.GetFacetIndex(CoreVector(-1, 0, -1)), 3);
    EXPECT_EQ(layer.GetFacetIndex(CoreVector(-1, 0, -2)), 3);
    EXPECT_EQ(layer.GetFacetIndex(CoreVector(-2, 0, -1)), 1);

}

// Gives tests access to a layer's facets
class InspectableLayer : public DamageableLayer {
public:
    using DamageableLayer::DamageableLayer;

    const Resource<double> &Facet(int index) const {
        return facets[index];
    }
};

// A hit lowers a facet's current value, not its maximum, so shields can
// recharge to full and armor can be repaired to full afterwards
TEST(Layer, DamageKeepsMaximum) {
    InspectableLayer layer(DamageLayer::shield, FacetConfiguration::four, 200, Damage(1.0, 1.0), false);
    InflictedDamage inflicted_damage;
    double damage = 50;

    layer.DealDamageComponent(0, 0, damage, 1.0, inflicted_damage);

    EXPECT_EQ(damage, 0);
    EXPECT_EQ(layer.Facet(0).Value(), 150);
    EXPECT_EQ(layer.Facet(0).AdjustedValue(), 200);
    EXPECT_EQ(layer.Facet(0).MaxValue(), 200);
}

TEST(Layer, Destroy) {
    DamageableLayer layer = DamageableLayer(DamageLayer::armor, FacetConfiguration::four, 10, Damage(1.0,1.0), false);

    layer.Destroy();

    for (int i = 0; i < 4; i++) {
        EXPECT_EQ(layer.Percent(i), 0);
    }
    EXPECT_EQ(layer.TotalLayerValue(), 0);
}
