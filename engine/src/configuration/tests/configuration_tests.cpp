/*
 * configuration_tests.cpp
 *
 * Vega Strike - Space Simulation, Combat and Trading
 * Copyright (C) 2001-2026 The Vega Strike Contributors:
 * Project creator: Daniel Horn
 * Original development team: As listed in the AUTHORS file
 * Current development team: Roy Falk, Benjamen R. Meyer, Stephen G. Tuggy, David Wales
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
#include "configuration/game_config.h"
#include "src/vs_logging.h"

#include <string>
#include <vector>

#include <boost/filesystem.hpp>

#include "configuration/configuration.h"
#include "gfx/quadsquare.h"
#include "resource/random_utils.h"
#include "root_generic/lin_time.h"
#include "src/vega_cast_utils.h"
#include "tests/vega_test.h"

// 1. Fixes the three 'Cannot resolve symbol fs' errors
namespace fs = boost::filesystem;

// 2. Fixes the 'Cannot resolve symbol GetTestPaths' error
// This tells the compiler that the function exists elsewhere in your project
std::shared_ptr<std::vector<std::shared_ptr<fs::path>>> GetTestPaths();

using namespace vega_test;

TEST(configuration, const_Performance) {
    VegaTest::PerformanceTestHarness(
            "configuration()...._dbl", []()->volatile void {
                // ReSharper disable once CppDFAUnreadVariable
                // ReSharper disable once CppDeclaratorNeverUsed
                // ReSharper disable once CppDFAUnusedValue
                const double asteroid_difficulty = configuration().physics.asteroid_difficulty_dbl;
            });
}

TEST(configuration, const_volatile_Performance) {
    VegaTest::PerformanceTestHarness(
            "configuration()...._dbl", []()->volatile void {
                // ReSharper disable once CppDFAUnreadVariable
                // ReSharper disable once CppDeclaratorNeverUsed
                // ReSharper disable once CppDFAUnusedValue
                const volatile double asteroid_difficulty = configuration().physics.asteroid_difficulty_dbl;
            });
}

TEST(configuration, static_optional_Performance) {
    static boost::optional<double> setting{};
    VegaTest::PerformanceTestHarness(
            "static optional setting variable", []()->volatile void {
                if (setting == boost::none) {
                    setting = configuration().physics.asteroid_difficulty_dbl;
                }
            });
}

TEST(configuration, Performance_of_static_optional_with_get) {
    static boost::optional<double> setting{};
    VegaTest::PerformanceTestHarness(
            "static optional setting variable with .get()", []()->volatile void {
                if (setting == boost::none) {
                    setting = configuration().physics.asteroid_difficulty_dbl;
                }
                setting.get();
            });
}

TEST(LoadConfig, Sanity) {
    // Test without configuration
    const bool        default_bool           = vega_config::GetGameConfig().GetBool("test.boolean_variable", false);
    const int32_t     default_int_32_t       = vega_config::GetGameConfig().GetInt32("test.int_variable", 1);
    const float       default_float          = vega_config::GetGameConfig().GetFloat("test.float_variable", 7.8F);
    const std::string default_string         = vega_config::GetGameConfig().GetString("test.string_variable", "World");
    const std::string default_escaped_string = vega_config::GetGameConfig().GetEscapedString(
            "test.default_escaped_string", "#00FF00Hi\\\r\\\nthere!#000000");
    EXPECT_FALSE(default_bool);
    EXPECT_EQ(default_int_32_t, 1);
    EXPECT_FLOAT_EQ(default_float, 7.8F);
    EXPECT_EQ(default_string, "World");
    EXPECT_EQ(default_escaped_string, "#00FF00Hi\r\nthere!#000000");

    // 1. Fetch the cached, absolute paths (O(1) pointer copy)
    auto paths = GetTestPaths();
    ASSERT_NE(paths, nullptr) << "Failed to resolve test paths.";

    // Index 1 is your verified 'test_assets' directory
    const fs::path &test_assets_dir = *(paths->at(1));

    // 2. Build a robust, absolute path to the file
    fs::path config_file = test_assets_dir / "vegastrike.config";

    // 3. Proceed with the test safely
    ASSERT_TRUE(fs::exists(config_file)) << "Config missing at: " << config_file;
    // ... rest of your test

    // Read the configuration from the config file
    const std::string filename = config_file.generic_string();
    vega_config::GetGameConfig().LoadGameConfig(filename);

    // Test again
    const bool        test_bool      = vega_config::GetGameConfig().GetBool("test.boolean_variable", false);
    const int         test_int32_t   = vega_config::GetGameConfig().GetInt32("test.int_variable", 1);
    const float       test_float     = vega_config::GetGameConfig().GetFloat("test.float_variable", 7.8F);
    const std::string test_string    = vega_config::GetGameConfig().GetString("test.string_variable", "World");
    const std::string escaped_string = vega_config::GetGameConfig().GetEscapedString("test.escaped_string_variable",
                                                                                     "#00FF00Hi\\\r\\\nthere!#000000");
    EXPECT_TRUE(test_bool);
    EXPECT_EQ(test_int32_t, 15) << "Expected 15 but got " << test_int32_t;
    EXPECT_FLOAT_EQ(test_float, 4.2F) << "Expected 4.2 but got " << test_float;
    EXPECT_EQ(test_string, "hello");
    EXPECT_EQ(escaped_string, "#FF0000Hello\r\nthere!#000000");

    // Test subsection functionality
    const bool subsection_bool =
            vega_config::GetGameConfig().GetBool("test.subsection.subsection_boolean_variable", false);
    const int32_t subsection_int_32_t =
            vega_config::GetGameConfig().GetInt32("test.subsection.subsection_int_variable", 2);
    const float subsection_float =
            vega_config::GetGameConfig().GetFloat("test.subsection.subsection_float_variable", 8.9F);
    const std::string subsection_string =
            vega_config::GetGameConfig().GetString("test.subsection.subsection_string_variable", "World");
    const std::string subsection_escaped_string = vega_config::GetGameConfig().GetEscapedString(
            "test.subsection.subsection_escaped_string_variable", "#00FF00Hi\\\r\\\nthere!#000000");
    EXPECT_TRUE(subsection_bool);
    EXPECT_EQ(subsection_int_32_t, 15) << "Expected 15 but got " << subsection_int_32_t;
    EXPECT_FLOAT_EQ(subsection_float, 4.2F) << "Expected 4.2 but got " << subsection_float;
    EXPECT_EQ(subsection_string, "hello");
    EXPECT_EQ(subsection_escaped_string, "#FF0000Hello\r\nthere!#000000");

    // Another main section
    const bool        test_bool2      = vega_config::GetGameConfig().GetBool("test2.boolean_variable2", true);
    const int32_t     test_int32_t_2  = vega_config::GetGameConfig().GetInt32("test2.int_variable2", 3);
    const float       test_float2     = vega_config::GetGameConfig().GetFloat("test2.float_variable2", 10.0F);
    const std::string test_string2    = vega_config::GetGameConfig().GetString("test2.string_variable2", "World");
    const std::string escaped_string2 = vega_config::GetGameConfig().GetEscapedString("test2.escaped_string_variable2",
                                                                                      "#00FF00Hi\\\r\\\nthere!#000000");
    EXPECT_TRUE(test_bool2);
    EXPECT_EQ(test_int32_t_2, 15) << "Expected 15 but got " << test_int32_t_2;
    EXPECT_FLOAT_EQ(test_float2, 4.2F) << "Expected 4.2 but got " << test_float2;
    EXPECT_EQ(test_string2, "hello");
    EXPECT_EQ(escaped_string2, "#FF0000Hello\r\nthere!#000000");
}

TEST(GameConfig, GetFloat_Performance) {
    VegaTest::PerformanceTestHarness(
            "GetFloat", []()->volatile void {
                vega_config::GetGameConfig().GetFloat("test.subsection.subsection_float_variable", 11.1F);
            });
}
