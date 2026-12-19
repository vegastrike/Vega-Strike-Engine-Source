/*
 * cast_performance_tests.cpp
 *
 * Vega Strike - Space Simulation, Combat and Trading
 * Copyright (C) 2001-2026 The Vega Strike Contributors:
 * Project creator: Daniel Horn
 * Original development team: As listed in the AUTHORS file
 * Current development team: Roy Falk, Benjamen R. Meyer,
 * Stephen G. Tuggy, David Wales, Evert Vorster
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

#include "gfx_generic/tvector.h"
#include "resource/random_utils.h"
#include "vega_cast_utils.h"
#include "vega_test.h"
#include "gtest/gtest.h"

using namespace vega_test;

TEST(Cast_Performance, QVector) {
    VegaTest::PerformanceTestHarness(
            "QVector Cast()", []()->volatile void {
                const double random_i = randomDouble();
                const double random_j = randomDouble();
                const double random_k = randomDouble();
                QVector               q_vector(random_i, random_j, random_k);
                // ReSharper disable once CppDFAUnreadVariable
                // ReSharper disable once CppDeclaratorNeverUsed
                // ReSharper disable once CppDFAUnusedValue
                const volatile Vector vector = q_vector.Cast();
            });
}

TEST(Cast_Performance, Vector) {
    VegaTest::PerformanceTestHarness(
            "Vector Cast()", []()->volatile void {
                const float random_i = static_cast<float>(randomDouble());
                const float random_j = static_cast<float>(randomDouble());
                const float random_k = static_cast<float>(randomDouble());
                Vector               vector(random_i, random_j, random_k);
                // ReSharper disable once CppDeclaratorNeverUsed
                // ReSharper disable once CppDFAUnreadVariable
                // ReSharper disable once CppDFAUnusedValue
                const volatile QVector q_vector = vector.Cast();
            });
}

namespace {
class B {
public:
    B()          = default;
    virtual ~B() = default;
};

class C : public B {
public:
    C()           = default;
    ~C() override = default;
};
}  // namespace

TEST(Cast_Performance, vega_dynamic_cast_ptr) {
    VegaTest::PerformanceTestHarness(
            "vega_dynamic_cast_ptr", []()->volatile void {
                C child_class_instance;
                // ReSharper disable once CppDFAUnusedValue
                // ReSharper disable once CppDeclaratorNeverUsed
                // ReSharper disable once CppDFAUnreadVariable
                const volatile B *child_class_instance_as_parent_class =
                        vega_dynamic_cast_ptr<B>(&child_class_instance);
            });
}

TEST(Cast_Performance, vega_dynamic_const_cast_ptr) {
    VegaTest::PerformanceTestHarness(
            "vega_dynamic_const_cast_ptr", []()->volatile void {
                const C child_class_instance;
                // ReSharper disable once CppDFAUnusedValue
                // ReSharper disable once CppDeclaratorNeverUsed
                // ReSharper disable once CppDFAUnreadVariable
                const volatile B *child_class_instance_as_parent_class =
                        vega_dynamic_const_cast_ptr<const B>(&child_class_instance);
            });
}
