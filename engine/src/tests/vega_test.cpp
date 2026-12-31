/*
 * vega_test.cpp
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

#include "vega_test.h"
#include "src/vs_logging.h"
#include <chrono>

namespace vega_test {
constexpr int kIterations = 100'000;

void VegaTest::PerformanceTestHarness(const std::string test_description, volatile void (*to_test)()) {
    VS_LOG_AND_FLUSH(important_info, (boost::format("Starting %1% performance test") % test_description));
    const auto start_time = std::chrono::steady_clock::now();
    for (int i = 0; i < kIterations; ++i) {
        to_test();
    }
    const auto end_time                 = std::chrono::steady_clock::now();
    const auto duration                 = std::chrono::duration<double>(end_time - start_time);
    const auto duration_in_seconds      = std::chrono::duration_cast<std::chrono::seconds>(duration);
    const auto duration_in_microseconds = std::chrono::duration_cast<std::chrono::microseconds>(duration);
    VS_LOG_AND_FLUSH(
            important_info,
            (boost::format("Finished %1% performance test. Took %2% microseconds (%3% seconds) for %4% iterations") %
             test_description % duration_in_seconds.count() % duration_in_microseconds.count() % kIterations));
}
}  // namespace vega_test
