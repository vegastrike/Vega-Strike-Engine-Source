/*
 * vega_profile.h
 *
 * Vega Strike - Space Simulation, Combat and Trading
 * Copyright (C) 2001-2026 The Vega Strike Contributors:
 * Project creator: Daniel Horn
 * Original development team: As listed in the AUTHORS file
 * Current development team: Roy Falk, Benjamen R. Meyer, Stephen G. Tuggy,
 * Evert Vorster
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


#ifndef VEGA_STRIKE_LIBRARIES_ROOT_GENERIC_VEGA_PROFILE_H
#define VEGA_STRIKE_LIBRARIES_ROOT_GENERIC_VEGA_PROFILE_H

#include "src/vs_logging.h"
#include <boost/format.hpp>
#include <chrono>

using namespace std::chrono_literals;
constexpr auto kThresholdDuration = 20ms;

#ifdef LOG_TIME_TAKEN_DETAILS
/**
 * Starts a block of code in which you want to profile (time) an operation
 *
 * @param operation A unique identifier-like string that describes the operation being profiled
 */
#    define START_PROFILE(operation) const auto operation##_start_time = std::chrono::steady_clock::now()
#else
#    define START_PROFILE(operation) \
        do {                         \
        } while (false)
#endif

#ifdef LOG_TIME_TAKEN_DETAILS
/**
 * Concludes a block of code that is being profiled (timed). Logs the time taken if >= 20 ms
 *
 * @param operation A unique identifier-like string matching the corresponding parameter of the start macro
 */
#    define END_PROFILE(operation)                                                                                     \
        const auto operation##_end_time = std::chrono::steady_clock::now();                                            \
        {                                                                                                              \
            const auto duration = std::chrono::duration<double>(operation##_end_time - operation##_start_time);        \
            if (duration >= kThresholdDuration) {                                                                      \
                const auto duration_in_seconds      = std::chrono::duration_cast<std::chrono::seconds>(duration);      \
                const auto duration_in_microseconds = std::chrono::duration_cast<std::chrono::microseconds>(duration); \
                VS_LOG(trace, (boost::format("%1$s: %2$s took %3$.3f microseconds (%4$.9f seconds)") % __FUNCTION__ %  \
                               #operation % duration_in_microseconds.count() % duration_in_seconds.count()));          \
            }                                                                                                          \
        }
#else
#    define END_PROFILE(operation) \
        do {                       \
        } while (false)
#endif

#ifdef LOG_TIME_TAKEN_DETAILS
/**
 * Starts a block of code in which you want to profile (time) a certain repeated operation
 *
 * @param operation A unique identifier-like string that describes the operation being profiled
 */
#    define START_CUMULATIVE_PROFILE(operation) \
        auto operation##_cumulative_duration = std::chrono::duration<double>(0.0)
#else
#    define START_CUMULATIVE_PROFILE(operation) \
        do {                                    \
        } while (false)
#endif

#ifdef LOG_TIME_TAKEN_DETAILS
/**
 * Starts an individual code segment to profile (time) an individual operation as part of a larger cumulative block
 *
 * @param operation A unique identifier-like string matching the corresponding parameter of the start macro
 */
#    define START_CUMULATIVE_PROFILE_SEGMENT(operation) \
        const auto operation##_segment_start_time = std::chrono::steady_clock::now()
#else
#    define START_CUMULATIVE_PROFILE_SEGMENT(operation) \
        do {                                            \
        } while (false)
#endif

#ifdef LOG_TIME_TAKEN_DETAILS
/**
 * Concludes an individual code segment to profile (time) an individual operation as part of a larger cumulative block.
 * Logs the time taken if >= 20 ms
 *
 * @param operation A unique identifier-like string matching the corresponding parameter of the start macro
 */
#    define END_CUMULATIVE_PROFILE_SEGMENT(operation)                                                                 \
        const auto operation##_segment_end_time = std::chrono::steady_clock::now();                                   \
        {                                                                                                             \
            const auto segment_duration =                                                                             \
                    std::chrono::duration<double>(operation##_segment_end_time - operation##_segment_start_time);     \
            if (segment_duration >= kThresholdDuration) {                                                             \
                const auto duration_in_seconds = std::chrono::duration_cast<std::chrono::seconds>(segment_duration);  \
                const auto duration_in_microseconds =                                                                 \
                        std::chrono::duration_cast<std::chrono::microseconds>(segment_duration);                      \
                VS_LOG(trace,                                                                                         \
                       (boost::format("%1$s: %2$s took %3$.3f microseconds (%4$.9f seconds) incrementally") %         \
                        __FUNCTION__ % #operation % duration_in_microseconds.count() % duration_in_seconds.count())); \
                operation##_cumulative_duration += segment_duration;                                                  \
            }                                                                                                         \
        }
#else
#    define END_CUMULATIVE_PROFILE_SEGMENT(operation) \
        do {                                          \
        } while (false)
#endif

#ifdef LOG_TIME_TAKEN_DETAILS
/**
 * Concludes a block of code in which a certain repeated operation is being profiled (timed). Logs the time taken if >=
 * 20 ms
 *
 * @param operation A unique identifier-like string matching the corresponding parameter of the start macro
 */
#    define END_CUMULATIVE_PROFILE(operation)                                                                      \
        if (operation##_cumulative_duration >= kThresholdDuration) {                                               \
            const auto duration_in_seconds =                                                                       \
                    std::chrono::duration_cast<std::chrono::seconds>(operation##_cumulative_duration);             \
            const auto duration_in_microseconds =                                                                  \
                    std::chrono::duration_cast<std::chrono::microseconds>(operation##_cumulative_duration);        \
            VS_LOG(trace,                                                                                          \
                   (boost::format("%1$s: %2$s took %3$.3f microseconds (%4$.9f seconds) overall") % __FUNCTION__ % \
                    #operation % duration_in_microseconds.count() % duration_in_seconds.count()));                 \
        }
#else
#    define END_CUMULATIVE_PROFILE(operation) \
        do {                                  \
        } while (false)
#endif

#endif  // VEGA_STRIKE_LIBRARIES_ROOT_GENERIC_VEGA_PROFILE_H
