/*
 * Tux Racer
 * Copyright (C) 1999-2001 Jasmin F. Patry
 * Copyright (C) 2001-2026 Daniel Horn, pyramid3d, Stephen G. Tuggy,
 * and other Vega Strike contributors as part of Vega Strike (see below)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 *
 * Incorporated into Vega Strike
 *
 * Copyright (C) 2001-2026 Daniel Horn, pyramid3d, Stephen G. Tuggy,
 * and other Vega Strike contributors.
 *
 * https://github.com/vegastrike/Vega-Strike-Engine-Source
 *
 * Vega Strike is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Vega Strike is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Vega Strike. If not, see <https://www.gnu.org/licenses/>.
 */


#include "winsys.h"

#include <assert.h>
#include <cmath>
#include <cstdlib>
#include <mutex>
#include <sstream>

#include <boost/filesystem.hpp>

#include <SDL3/SDL_video.h>

#include "backends/imgui_impl_sdl3.h"
#include "configuration/configuration.h"
#include "gl_globals.h"
#include "gldrv/mouse_cursor.h"
#include "gui/config_screen.h"
#include "libraries/gui/gui.h"
#include "root_generic/options.h"
#include "root_generic/vs_globals.h"
#include "root_generic/xml_support.h"
#include "src/config_xml.h"
#include "src/in_joystick.h"
#include "src/vs_exit.h"
#include "src/vs_logging.h"
#include "vegadisk/vsfilesystem.h"
/*
 * Windowing System Abstraction Layer
 * Abstracts creation of windows, handling of events, etc.
 */

/*
 * *---------------------------------------------------------------------------
 * *---------------------------------------------------------------------------
 * SDL version
 *******************************---------------------------------------------------------------------------
 *******************************---------------------------------------------------------------------------
 */

static SDL_Window   *window     = nullptr;
static SDL_Renderer *renderer   = nullptr;
static SDL_GLContext gl_context = nullptr;

static winsys_display_func_t  display_func        = nullptr;
static winsys_idle_func_t     idle_func           = nullptr;
static winsys_reshape_func_t  reshape_func        = nullptr;
static winsys_keyboard_func_t keyboard_func       = nullptr;
static winsys_mouse_func_t    mouse_func          = nullptr;
static winsys_motion_func_t   motion_func         = nullptr;
static winsys_motion_func_t   passive_motion_func = nullptr;
static winsys_atexit_func_t   atexit_func         = nullptr;

static bool redisplay    = false;
static bool keep_running = true;

#define VS_LOG_SDL_ERROR(operation)                                                                            \
    do {                                                                                                       \
        const std::string log_msg = (boost::format("%1%:%2%: %3%: %4% encountered SDL Error %5%") % __FILE__ % \
                                     __LINE__ % __FUNCTION__ % (operation) % SDL_GetError())                   \
                                            .str();                                                            \
        VegaStrikeLogging::VegaStrikeLogger::instance().LogAndFlush(VegaStrikeLogging::vega_log_level::error,  \
                                                                    log_msg);                                  \
        SDL_ClearError();                                                                                      \
    } while (false)
#define VS_LOG_SDL_SUCCESS(operation)                                                                                  \
    do {                                                                                                               \
        const std::string log_msg =                                                                                    \
                (boost::format("%1%:%2%: %3%: %4% succeeded") % __FILE__ % __LINE__ % __FUNCTION__ % (operation))      \
                        .str();                                                                                        \
        VegaStrikeLogging::VegaStrikeLogger::instance().LogAndFlush(VegaStrikeLogging::vega_log_level::important_info, \
                                                                    log_msg);                                          \
    } while (false)
#define VS_LOG_SDL_INFO(message)                                                                                       \
    do {                                                                                                               \
        const std::string log_msg =                                                                                    \
                (boost::format("%1%:%2%: %3%: %4%") % __FILE__ % __LINE__ % __FUNCTION__ % (message)).str();           \
        VegaStrikeLogging::VegaStrikeLogger::instance().LogAndFlush(VegaStrikeLogging::vega_log_level::important_info, \
                                                                    log_msg);                                          \
    } while (false)

/*---------------------------------------------------------------------------*/
/*!
 *  Requests that the screen be redrawn
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_post_redisplay() {
    redisplay = true;
}

/*---------------------------------------------------------------------------*/
/*!
 *  Sets the display callback
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_set_display_func(winsys_display_func_t func) {
    display_func = func;
}

/*---------------------------------------------------------------------------*/
/*!
 *  Sets the idle callback
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_set_idle_func(winsys_idle_func_t func) {
    idle_func = func;
}

/*---------------------------------------------------------------------------*/
/*!
 *  Sets the reshape callback
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_set_reshape_func(winsys_reshape_func_t func) {
    reshape_func = func;
}

/*---------------------------------------------------------------------------*/
/*!
 *  Sets the keyboard callback
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_set_keyboard_func(winsys_keyboard_func_t func) {
    keyboard_func = func;
}

/*---------------------------------------------------------------------------*/
/*!
 *  Sets the mouse button-press callback
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_set_mouse_func(winsys_mouse_func_t func) {
    mouse_func = func;
}

/*---------------------------------------------------------------------------*/
/*!
 *  Sets the mouse motion callback (when a mouse button is pressed)
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_set_motion_func(winsys_motion_func_t func) {
    motion_func = func;
}

/*---------------------------------------------------------------------------*/
/*!
 *  Sets the mouse motion callback (when no mouse button is pressed)
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_set_passive_motion_func(winsys_motion_func_t func) {
    passive_motion_func = func;
}

/*---------------------------------------------------------------------------*/
/*!
 *  Copies the OpenGL back buffer to the front buffer
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_swap_buffers() {
    SDL_Window *current_window = SDL_GL_GetCurrentWindow();
    SDL_GL_SwapWindow(current_window);
}

// The effective software frame cap (0 = none), recomputed from the config and the
// monitor refresh whenever the setting or monitor changes.
static int g_frame_rate_limit = 0;

int winsys_frame_rate_limit() {
    return g_frame_rate_limit;
}

int winsys_monitor_refresh() {
    SDL_Window *window = SDL_GL_GetCurrentWindow();
    if (!window) {
        return 0;
    }
    const SDL_DisplayMode *mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    if (!mode) {
        return 0;
    }
    // Refresh rates are floats (59.94 and the like) and the cap is whole Hz. The floating point
    // rounding mode is the default round-to-nearest, and nothing in the engine changes it, so this
    // is "round to the nearest whole Hz" spelled out.
    return static_cast<int>(std::nearbyint(mode->refresh_rate));
}

// SDL's swap-interval values are exactly what these carry, so there is nothing to translate at the
// point the mode is used.
enum class VegaVSyncMode {
    kOff       = 0,
    kOnMonitor = 1,
    kAdaptive  = -1,
};

// The config keeps vsync as a string, which is what the config file and the settings screen speak,
// so turn it into the mode here.
static VegaVSyncMode ParseVSyncMode(const std::string &mode) {
    if (mode == "off") {
        return VegaVSyncMode::kOff;
    }
    if (mode == "adaptive") {
        return VegaVSyncMode::kAdaptive;
    }
    return VegaVSyncMode::kOnMonitor;  // "on", or anything not recognised
}

void winsys_apply_frame_limit() {
    const auto &g = configuration().graphics;

    const int         interval              = static_cast<int>(ParseVSyncMode(g.vsync));
    const std::string operation_description = (boost::format("SDL_GL_SetSwapInterval(%1%)") % interval).str();
    SDL_ClearError();
    if (SDL_GL_SetSwapInterval(interval)) {
        VS_LOG_SDL_SUCCESS(operation_description);
    } else {
        VS_LOG_SDL_ERROR(operation_description);
    }
    int limit = 0;
    if (g.frame_limit_mode == "half") {
        limit = winsys_monitor_refresh() / 2;
    } else if (g.frame_limit_mode == "fixed") {
        limit = g.max_framerate;
    }
    g_frame_rate_limit = (limit > 0) ? limit : 0;
}

void winsys_wait_for_frame() {
    if (g_frame_rate_limit <= 0) {
        return;
    }
    const Uint64  now        = SDL_GetTicks();
    const Uint64  budget     = 1'000 / static_cast<Uint64>(g_frame_rate_limit);
    static Uint64 next_frame = 0;
    if (next_frame != 0 && now < next_frame + budget) {
        // Within this frame's budget. Sleep only if we are ahead of schedule -- the
        // remaining time is only positive then, so there is no unsigned underflow.
        if (now < next_frame) {
            SDL_Delay(static_cast<Uint32>(next_frame - now));
        }
        next_frame += budget;
    } else {
        // First frame, or we fell a whole frame behind: start a fresh schedule.
        next_frame = now + budget;
    }
}

/*---------------------------------------------------------------------------*/
/*!
 *  Moves the mouse pointer to (x,y)
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_warp_pointer(int x, int y) {
    SDL_Window *current_window = SDL_GL_GetCurrentWindow();
    SDL_WarpMouseInWindow(current_window, x, y);
}

// Store real resolution
int native_resolution_x;
int native_resolution_y;

SDL_Rect total_display_bounds{};
SDL_Rect usable_display_bounds{};
SDL_Rect total_window_size_in_pixels{};
SDL_Rect usable_window_size_in_pixels{};
SDL_Rect total_logical_window_size{};
SDL_Rect usable_logical_window_size{};

/*---------------------------------------------------------------------------*/
// pmx-20251026
bool GetSDLDisplayNameByNumber(int screen_number, std::string &screen_name, SDL_DisplayID &id) {
    std::ostringstream display_names;
    int                num_displays = 0;
    bool               found        = false;
    SDL_DisplayID     *displays     = SDL_GetDisplays(&num_displays);
    if (displays) {
        for (int i = 0; i < num_displays; ++i) {
            const SDL_DisplayID instance_id = displays[i];
            const char         *name        = SDL_GetDisplayName(instance_id);
            if (i == screen_number) {
                screen_name = name ? name : "Unknown";
                id          = instance_id;
                found       = true;
            }
        }
        SDL_free(displays);
    }

    return found;
}

static bool TryCreatingWindowAndRenderer(const char *title, const int width, const int height,
                                         const char *render_driver_hint, const Uint32 video_flags, SDL_Window **window,
                                         SDL_Renderer **renderer, const SDL_DisplayID display_ID) {
    *window   = nullptr;
    *renderer = nullptr;

    std::string operation_description =
            (boost::format("SDL_SetHint(SDL_HINT_RENDER_DRIVER, %1%)") % render_driver_hint).str();
    if (SDL_SetHint(SDL_HINT_RENDER_DRIVER, render_driver_hint)) {
        VS_LOG_SDL_SUCCESS(operation_description);
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description = (boost::format("SDL_CreateWindowAndRenderer(%1%, %2%, %3%, %4%, ..., ...)") % title %
                             width % height % video_flags)
                                    .str();
    if (SDL_CreateWindowAndRenderer(title, width, height, video_flags, window, renderer)) {
        VS_LOG_SDL_SUCCESS(operation_description);
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    // Always mark the window resizable (SDL_SetWindowResizable works dynamically,
    // independent of the creation flags). On a fullscreen launch the window was
    // created without SDL_WINDOW_RESIZABLE, so switching to windowed would lose
    // the resize handles/maximize button. Setting it explicitly here ensures a
    // windowed resize is possible whether we started fullscreen or windowed.
    operation_description = "SDL_SetWindowResizable(..., true)";
    if (SDL_SetWindowResizable(*window, true)) {
        VS_LOG_SDL_SUCCESS(operation_description);
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    int x                 = SDL_WINDOWPOS_CENTERED_DISPLAY(display_ID);
    int y                 = SDL_WINDOWPOS_CENTERED_DISPLAY(display_ID);
    operation_description = (boost::format("Setting the main window to centered on display ID %1%") % display_ID).str();
    if (SDL_SetWindowPosition(*window, x, y)) {
        VS_LOG_SDL_SUCCESS(operation_description);
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        operation_description = (boost::format("Setting the main window to unspecified position on display ID %1%") % display_ID).str();
        x = SDL_WINDOWPOS_UNDEFINED_DISPLAY(display_ID);
        y = SDL_WINDOWPOS_UNDEFINED_DISPLAY(display_ID);
        if (SDL_SetWindowPosition(*window, x, y)) {
            VS_LOG_SDL_SUCCESS(operation_description);
        } else {
            VS_LOG_SDL_ERROR(operation_description);
        }
    }

    return true;
}

static bool GetScreenAndWindowMeasurements() {
    total_display_bounds.x         = 0;
    total_display_bounds.y         = 0;
    total_display_bounds.w         = 0;
    total_display_bounds.h         = 0;
    usable_display_bounds.x        = 0;
    usable_display_bounds.y        = 0;
    usable_display_bounds.w        = 0;
    usable_display_bounds.h        = 0;
    total_window_size_in_pixels.x  = 0;
    total_window_size_in_pixels.y  = 0;
    total_window_size_in_pixels.w  = 0;
    total_window_size_in_pixels.h  = 0;
    usable_window_size_in_pixels.x = 0;
    usable_window_size_in_pixels.y = 0;
    usable_window_size_in_pixels.w = 0;
    usable_window_size_in_pixels.h = 0;
    total_logical_window_size.x    = 0;
    total_logical_window_size.y    = 0;
    total_logical_window_size.w    = 0;
    total_logical_window_size.h    = 0;
    usable_logical_window_size.x   = 0;
    usable_logical_window_size.y   = 0;
    usable_logical_window_size.w   = 0;
    usable_logical_window_size.h   = 0;

    std::string   screen_name = "";
    SDL_DisplayID instance_ID;
    int           configured_width  = configuration().graphics.resolution_x;
    int           configured_height = configuration().graphics.resolution_y;
    int           screen_number     = configuration().graphics.screen;
    bool          full_screen       = configuration().graphics.full_screen;

    std::string operation_description =
            (boost::format("GetSDLDisplayNameByNumber(%1%, screen_name, instance_ID)") % screen_number).str();
    if (GetSDLDisplayNameByNumber(screen_number, screen_name, instance_ID)) {
        VS_LOG_SDL_SUCCESS(operation_description);
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    {
        VS_LOG_SDL_INFO((boost::format("configured width: %1%; configured height: %2%; full screen configured: %3%") %
                         configured_width % configured_height % full_screen)
                                .str());
    }

    operation_description = (boost::format("SDL_GetDisplayBounds(%1%, &total_display_bounds)") % instance_ID).str();
    if (SDL_GetDisplayBounds(instance_ID, &total_display_bounds)) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("total display bounds: x=%1%, y=%2%, w=%3%, h=%4%") % total_display_bounds.x %
                         total_display_bounds.y % total_display_bounds.w % total_display_bounds.h)
                                .str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description =
            (boost::format("SDL_GetDisplayUsableBounds(%1%, &usable_display_bounds)") % instance_ID).str();
    if (SDL_GetDisplayUsableBounds(instance_ID, &usable_display_bounds)) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("usable display bounds: x=%1%, y=%2%, w=%3%, h=%4%") % usable_display_bounds.x %
                         usable_display_bounds.y % usable_display_bounds.w % usable_display_bounds.h)
                                .str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description =
            (boost::format(
                     "SDL_GetWindowSizeInPixels(%1%, &total_window_size_in_pixels.w, &total_window_size_in_pixels.h)") %
             window)
                    .str();
    if (SDL_GetWindowSizeInPixels(window, &total_window_size_in_pixels.w, &total_window_size_in_pixels.h)) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("window size in pixels: w=%1%, h=%2%") % total_window_size_in_pixels.w %
                         total_window_size_in_pixels.h)
                                .str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description =
            (boost::format("SDL_GetWindowSize(%1%, &total_logical_window_size.w, &total_logical_window_size.h)") %
             window)
                    .str();
    if (SDL_GetWindowSize(window, &total_logical_window_size.w, &total_logical_window_size.h)) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("total logical window size: w=%1%, h=%2%") % total_logical_window_size.w %
                         total_logical_window_size.h)
                                .str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description =
            (boost::format(
                     "SDL_GetRenderOutputSize(%1%, &usable_window_size_in_pixels.w, &usable_window_size_in_pixels.h)") %
             renderer)
                    .str();
    if (SDL_GetRenderOutputSize(renderer, &usable_window_size_in_pixels.w, &usable_window_size_in_pixels.h)) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("usable window size in pixels: w=%1%, h=%2%") % usable_window_size_in_pixels.w %
                         usable_window_size_in_pixels.h)
                                .str());
        native_resolution_x = usable_window_size_in_pixels.w;
        native_resolution_y = usable_window_size_in_pixels.h;
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description = (boost::format("SDL_GetCurrentRenderOutputSize(%1%, &usable_logical_window_size.w, "
                                           "&usable_logical_window_size.h)") %
                             renderer)
                                    .str();
    if (SDL_GetCurrentRenderOutputSize(renderer, &usable_logical_window_size.w, &usable_logical_window_size.h)) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("usable logical window size: w=%1%, h=%2%") % usable_logical_window_size.w %
                         usable_logical_window_size.h)
                                .str());
        configuration().graphics.resolution_x = usable_logical_window_size.w;
        configuration().graphics.resolution_y = usable_logical_window_size.h;
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    return true;
}

/**
 * Set the GL color depth, acceleration (true or false), and associated settings. Called from SetupSDLVideoMode().
 * Introduced to try to reduce the cognitive complexity of the latter.
 */
static void SetColorDepthEtc() {
    int const bpp = gl_options.color_depth;

    int rs;
    int gs;
    int bs;
    rs = gs = bs = (bpp == 16) ? 5 : 8;
    if (configuration().graphics.rgb_pixel_format == "undefined") {
        configuration().graphics.rgb_pixel_format = ((bpp == 16) ? "555" : "888");
    }
    if ((configuration().graphics.rgb_pixel_format.length() == 3) &&
        isdigit(configuration().graphics.rgb_pixel_format[0]) &&
        isdigit(configuration().graphics.rgb_pixel_format[1]) &&
        isdigit(configuration().graphics.rgb_pixel_format[2])) {
        rs = configuration().graphics.rgb_pixel_format[0] - '0';
        gs = configuration().graphics.rgb_pixel_format[1] - '0';
        bs = configuration().graphics.rgb_pixel_format[2] - '0';
    }
    int otherbpp;
    int otherattributes;
    if (bpp == 16) {
        otherattributes = 8;
        otherbpp        = 32;
        SDL_GL_SetAttribute(SDL_GL_RED_SIZE, rs);
        SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, gs);
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, bs);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, configuration().graphics.z_pixel_format);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    } else {
        otherattributes = 5;
        otherbpp        = 16;
        SDL_GL_SetAttribute(SDL_GL_RED_SIZE, rs);
        SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, gs);
        SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, bs);
        SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, configuration().graphics.z_pixel_format);
        SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    }
    if (configuration().graphics.gl_accelerated_visual) {
        SDL_GL_SetAttribute(SDL_GL_ACCELERATED_VISUAL, 1);
    }
}

/**
 * Find the first fullscreen display mode matching the given display_ID and display_bounds, with fallback to the current
 * (native) desktop resolution, so that we never fail to enter fullscreen. (Per Evert: detect available resolutions and
 * only offer those; if not gotten, fall back to native.)
 *
 * @param display_ID        (input) The ID of the display in question
 * @param display_bounds    (input/output) The desired display bounds (input), then the actual display bounds if
 * different (output)
 * @param out_mode          (output) The display mode found
 */
void FindFullscreenDisplayMode(const SDL_DisplayID display_ID, SDL_Rect &display_bounds, SDL_DisplayMode &out_mode) {
    int               num_modes = 0;
    bool              found     = false;
    SDL_DisplayMode **modes     = SDL_GetFullscreenDisplayModes(display_ID, &num_modes);
    if (modes != nullptr) {
        for (int i = 0; i < num_modes; ++i) {
            SDL_DisplayMode const *mode = modes[i];
            SDL_GetDisplayBounds(display_ID, &display_bounds);
            if ((mode->w == display_bounds.w) && (mode->h == display_bounds.h)) {
                found    = true;
                out_mode = *mode;
                break;
            }
        }
    }
    if (!found) {
        // The requested resolution isn't an available fullscreen mode. Fall
        // back to the native/desktop mode rather than aborting, so a stale or
        // unsupported resolution doesn't prevent the game from starting in
        // fullscreen. The settings UI only offers detected modes, so this only
        // trips on a bad/legacy configured resolution.
        VS_LOG_AND_FLUSH(serious_warning, (boost::format("Requested fullscreen resolution %1%x%2% not available; "
                                                         "falling back to the native/desktop mode") %
                                           display_bounds.w % display_bounds.h));
        const SDL_DisplayMode *desktop_mode = SDL_GetDesktopDisplayMode(display_ID);
        if (desktop_mode != nullptr) {
            out_mode = *desktop_mode;
            SDL_GetDisplayBounds(display_ID, &display_bounds);
        } else {
            VS_LOG_FLUSH_EXIT(fatal, "Could not get desktop display mode", 1);
        }
    }
    SDL_free(modes);
}

/*---------------------------------------------------------------------------*/
/*!
 *  Sets up the SDL OpenGL rendering context
 *  \author  jfpatry
 *  \date    Created:  2000-10-20
 */
static bool SetupSDLVideoMode() {
    int const       screen_number = configuration().graphics.screen;
    Uint32          video_flags   = 0;
    SDL_Rect        display_bounds{};
    std::string     screen_name{};
    SDL_DisplayID   display_ID;
    SDL_DisplayMode mode_for_ID{};

    std::string operation_description = "Setting color depth, etc.";
    SetColorDepthEtc();

    int        width       = configuration().graphics.resolution_x;
    int        height      = configuration().graphics.resolution_y;
    bool const full_screen = configuration().graphics.full_screen;

    operation_description = (boost::format("Getting display name by number %1%") % screen_number).str();
    bool result           = GetSDLDisplayNameByNumber(screen_number, screen_name, display_ID);
    if (!result) {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    } else {
        VS_LOG_SDL_SUCCESS(operation_description);
    }

    // width and height are from the config file. We check if this resolution
    // is supported in full screen mode.
    if (full_screen) {
        operation_description  = "FindFullscreenDisplayMode";
        video_flags           |= SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIDDEN;
        FindFullscreenDisplayMode(display_ID, display_bounds, mode_for_ID);
    } else {  // Not full screen
        operation_description                = "Getting desktop display mode";
        video_flags                         |= SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN;
        const SDL_DisplayMode *desktop_mode  = SDL_GetDesktopDisplayMode(display_ID);
        if (desktop_mode != nullptr) {
            mode_for_ID = *desktop_mode;
            SDL_GetDisplayBounds(display_ID, &display_bounds);
            VS_LOG_SDL_SUCCESS(operation_description);
        } else {
            VS_LOG_FLUSH_EXIT(fatal, "Could not get desktop display mode", 1);
        }
    }

    window   = nullptr;
    renderer = nullptr;

    if (configuration().graphics.gl_accelerated_visual) {
        operation_description = "Trying to create window and renderer with hardware acceleration";
        result = TryCreatingWindowAndRenderer("Vega Strike", width, height, "opengl", video_flags, &window, &renderer,
                                              display_ID);
        if (!result) {
            VS_LOG_AND_FLUSH(serious_warning,
                             (boost::format("Creating window and renderer failed with error: %1%") % SDL_GetError()));
            VS_LOG_AND_FLUSH(serious_warning,
                             "Please make sure a graphics card driver is installed and functioning properly.");
            SDL_ClearError();
            configuration().graphics.gl_accelerated_visual = false;

            operation_description = "Trying to create window and renderer with software rendering";
            result = TryCreatingWindowAndRenderer("Vega Strike", width, height, "software", video_flags, &window,
                                                  &renderer, display_ID);
            if (!result) {
                VS_LOG_SDL_ERROR(operation_description);
                return false;
            } else {
                VS_LOG_SDL_SUCCESS(operation_description);
            }
        } else {
            VS_LOG_SDL_SUCCESS(operation_description);
        }
    } else {
        operation_description = "Trying to create window and renderer with software rendering";
        result = TryCreatingWindowAndRenderer("Vega Strike", width, height, "software", video_flags, &window, &renderer,
                                              display_ID);
        if (!result) {
            VS_LOG_SDL_ERROR(operation_description);
            return false;
        } else {
            VS_LOG_SDL_SUCCESS(operation_description);
        }
    }

    operation_description =
            (boost::format("SDL_GetCurrentRenderOutputSize(%1%, &native_resolution_x, &native_resolution_y)") %
             renderer)
                    .str();
    if (SDL_GetCurrentRenderOutputSize(renderer, &native_resolution_x, &native_resolution_y)) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO(
                (boost::format("native resolution: width=%1%, height=%2%") % native_resolution_x % native_resolution_y)
                        .str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
    }

    operation_description = (boost::format("SDL_GetWindowSize(%1%, &width, &height)") % window).str();
    if (SDL_GetWindowSize(window, &width, &height)) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("window size: width=%1%, height=%2%") % width % height).str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
    }

    operation_description = (boost::format("SDL_GL_CreateContext(%1%)") % window).str();
    gl_context            = SDL_GL_CreateContext(window);
    if (gl_context != nullptr) {
        VS_LOG_SDL_SUCCESS(operation_description);
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        VS_LOG_AND_FLUSH(error, "No GL context");
        return false;
    }

    VS_LOG_SDL_INFO((boost::format("GL Vendor: %1%") % glGetString(GL_VENDOR)).str());
    VS_LOG_SDL_INFO((boost::format("GL Renderer: %1%") % glGetString(GL_RENDERER)).str());
    VS_LOG_SDL_INFO((boost::format("GL Version: %1%") % glGetString(GL_VERSION)).str());

    operation_description = "Making window context current";
    if (SDL_GL_MakeCurrent(window, gl_context)) {
        VS_LOG_SDL_SUCCESS(operation_description);
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    // Apply the configured vsync/frame-rate limit now that the context is current.
    operation_description = "Enabling VSync/Applying Frame Limit";
    winsys_apply_frame_limit();

    SDL_ShowWindow(window);
    SDL_SyncWindow(window);

    GetScreenAndWindowMeasurements();

    // Initialize imgui with the configured font. graphics.font is "Roboto" (the
    // embedded engine font) or a .ttf filename in the data fonts/ directory.
    std::string        font_file;
    const std::string &font_name = configuration().graphics.font;
    if (!font_name.empty() && font_name != "Roboto") {
        font_file = VSFileSystem::datadir + "/fonts/" + font_name;
        boost::system::error_code ec;
        if (!boost::filesystem::exists(font_file, ec)) {
            VS_LOG(warning, (boost::format("Font file '%1%' is missing; using the embedded font") % font_file).str());
            font_file.clear();
        }
    }
    InitGui(window, &gl_context, configuration().graphics.font_point_flt,
            font_file.empty() ? nullptr : font_file.c_str());

    return true;
}

/*---------------------------------------------------------------------------*/
/*!
 *  Deallocates resources in preparation for program termination
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
static std::once_flag winsys_cleanup_flag;

static void DoCleanup() {
    if (window != nullptr) {
        // Leave fullscreen and let the compositor settle before the context goes away.
        SDL_SetWindowFullscreen(window, false);
        SDL_SyncWindow(window);
    }
    CleanupGui();  // ImGui backends still need the live context
    freeMouseCursors();
    if (gl_context != nullptr) {
        SDL_GL_DestroyContext(gl_context);
        gl_context = nullptr;
    }
    if (renderer != nullptr) {
        SDL_DestroyRenderer(renderer);
        renderer = nullptr;
    }
    if (window != nullptr) {
        SDL_DestroyWindow(window);
        window = nullptr;
    }
    SDL_Quit();
}

void winsys_cleanup() {
    std::call_once(winsys_cleanup_flag, DoCleanup);
}

/*---------------------------------------------------------------------------*/
/*!
 *  Initializes the OpenGL rendering context, and creates a window (or
 *  sets up fullscreen mode if selected)
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 */

void winsys_init(int *argc, char **argv, char const *window_title, char const *icon_title) {
    keep_running = true;

    std::atexit(winsys_cleanup);

#ifdef NO_SDL_JOYSTICK
    constexpr Uint32 sdl_flags = SDL_INIT_VIDEO | SDL_INIT_AUDIO;
#else
    // Automatically initializes joysticks as well
    constexpr Uint32 sdl_flags = SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD;
#endif

    gl_options.color_depth = configuration().graphics.color_depth;
    /*
     * Initialize SDL
     */
    if (!SDL_Init(sdl_flags)) {
        // Route through VS_LOG_FLUSH_EXIT so cleanup() runs instead of a bare exit() (issue #1944 N5). This is safe
        // even though winsys_init has not finished: winsys_shutdown() -> winsys_cleanup() -> DoCleanup is
        // call_once-guarded and nullptr-checks every cursor, context and window, so it copes with a
        // partially-initialized winsys.
        VS_LOG_FLUSH_EXIT(fatal, (boost::format("Couldn't initialize SDL: %1%") % SDL_GetError()), 1);
    }

    // Init Mouse
    initMouseCursors();
    changeCursor(CursorType::arrow);

    // signal( SIGSEGV, SIG_DFL );
    SDL_Surface *icon = nullptr;
    if (icon_title != nullptr) {
        icon = SDL_LoadBMP(icon_title);
    }
    if (icon != nullptr) {
        SDL_SetSurfaceColorKey(icon, true, static_cast<Uint32 *>(icon->pixels)[0]);
        SDL_DestroySurface(icon);
        icon = nullptr;
    }
    /*
     * Init video
     */
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

#ifdef USE_STENCIL_BUFFER
    /* Not sure if this is sufficient to activate stencil buffer  */
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
#endif

    static constexpr int kMaxVideoModeAttempts = 3;
    for (int attempt = 0; attempt < kMaxVideoModeAttempts; ++attempt) {
        if (SetupSDLVideoMode()) {
            glutInit(argc, argv);  // keep existing GLUT arg handling
            return;
        }
        CleanupGui();              // ImGui backends still need the live context
        freeMouseCursors();
        if (gl_context != nullptr) {
            SDL_GL_DestroyContext(gl_context);
            gl_context = nullptr;
        }
        if (renderer != nullptr) {
            SDL_DestroyRenderer(renderer);
            renderer = nullptr;
        }
        if (window != nullptr) {
            SDL_DestroyWindow(window);
            window = nullptr;
        }
    }
    VS_LOG_FLUSH_EXIT(fatal, "Could not set up a video mode", 1);
}

void winsys_shutdown() {
    keep_running = false;
    winsys_cleanup();
}

/*---------------------------------------------------------------------------*/
/*!
 *  Shows/hides mouse cursor
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 */
void winsys_show_cursor(bool visible) {
    static bool vis = true;
    if (visible != vis) {
        if (visible) {
            SDL_ShowCursor();
        } else {
            SDL_HideCursor();
        }
        vis = visible;
    }
}

// Whether the in-game config overlay is open. While active, winsys suppresses
// forwarding mouse/keyboard to the game handlers (the overlay consumes input) so
// clicks don't pass through to the game behind.
static bool config_overlay_active = false;

void winsys_set_config_overlay_active(bool active) {
    config_overlay_active = active;
}

// Debounce for persisting the window's resolution after a manual resize. A live
// drag fires many SDL_EVENT_WINDOW_RESIZED events; we write the resolution to the
// user config only after the resize has been quiet for kResizeDebounceMS,
// so the config.json overlay isn't rewritten on every intermediate frame.
static int              s_persist_resize_w        = -1;
static int              s_persist_resize_h        = -1;
static Uint64           s_persist_resize_deadline = 0;
static constexpr Uint64 kResizeDebounceMS         = 250;

bool winsys_config_overlay_active() {
    return config_overlay_active;
}

// Re-enumerate joysticks and re-bind the actions/axes when a joystick is
// hotplugged or removed (SDL_EVENT_JOYSTICK_ADDED/REMOVED). DeInit + Init
// recreate the joystick slots from SDL; bindKeys() re-applies the bound
// actions/axes to the (now present or now absent) device. bindKeys() is
// idempotent (it clears then re-binds), so this is safe to call any time.
static void winsys_refresh_joysticks() {
    // Hotplug attach (fake-joystick approach): a real joystick appeared. Find the
    // first physical slot without a real device attached and Attach() the new
    // device to it. Bindings were set up at startup (fake-present slots), so we
    // do NOT re-run InitJoystick/bindKeys — re-binding mid-game is what caused
    // the autofire/input inconsistency. Attaching swaps the SDL handle in place;
    // the slot's bindings stay valid.
    int             n   = 0;
    SDL_JoystickID *ids = SDL_GetJoysticks(&n);
    if (!ids || n <= 0) {
        if (ids) {
            SDL_free(ids);
        }
        return;
    }
    // Attach up to the real devices present, starting from the first slot.
    for (int dev = 0; dev < n; ++dev) {
        for (int i = 0; i < MAX_JOYSTICKS; ++i) {
            if (i == MOUSE_JOYSTICK) {
                continue;
            }
            if (joystick[i] != nullptr && joystick[i]->joy == nullptr) {
                joystick[i]->Attach(ids[dev]);
                VS_LOG(important_info, (boost::format("[hotplug] attached device %1% to slot %2%") % dev % i));
                break;
            }
        }
    }
    SDL_free(ids);
}

// Apply a new resolution/fullscreen to the live window. Reuses the existing
// windowed-mode resize cascade: SDL_SetWindowSize fires SDL_EVENT_WINDOW_RESIZED,
// which triggers GetScreenAndWindowMeasurements() + the reshape callback (Reshape), which
// re-inits the viewport and updates configuration().graphics.resolution_x/y.
// In fullscreen, SDL_SetWindowSize is ignored; instead match and set a fullscreen
// display mode (as the startup path does).
void winsys_apply_resolution(const int width, const int height, const bool fullscreen) {
    auto &g        = configuration().graphics;
    g.resolution_x = width;
    g.resolution_y = height;
    g.full_screen  = fullscreen;

    const int     screen_number = g.screen;
    std::string   screen_name;
    SDL_DisplayID instance_ID = 0;
    GetSDLDisplayNameByNumber(screen_number, screen_name, instance_ID);

    if (fullscreen) {
        SDL_SetWindowFullscreen(window, true);
        int               num_modes = 0;
        SDL_DisplayMode **modes     = SDL_GetFullscreenDisplayModes(instance_ID, &num_modes);
        if (modes) {
            for (int i = 0; i < num_modes; ++i) {
                if (modes[i]->w == width && modes[i]->h == height) {
                    SDL_SetWindowFullscreenMode(window, modes[i]);
                    break;
                }
            }
        }
        if (modes) {
            SDL_free(modes);
        }
    } else {
        SDL_SetWindowFullscreen(window, false);
        SDL_SetWindowSize(window, width, height);
    }

    // Refresh the measurements + reshape callback so native_resolution_x/y and the
    // GL viewport update for the new mode. In windowed this normally fires via
    // SDL_EVENT_WINDOW_RESIZED; fullscreen mode changes may not, so force it here.
    GetScreenAndWindowMeasurements();
    if (reshape_func != nullptr) {
        (*reshape_func)(native_resolution_x, native_resolution_y);
    }
}

/*---------------------------------------------------------------------------*/
/*!
 *  Processes and dispatches events.  This function never returns.
 *  \return  No.
 *  \author  jfpatry
 *  \date    Created:  2000-10-19
 *  \date    Modified: 2000-10-19
 *  \date    Modified: 2005-08-16 - Rogue
 *  \date    Modified: 2005-12-24 - ace123
 */
extern int shiftdown(int);
extern int shiftup(int);

void winsys_process_events() {
    SDL_Event event;
    float     x{};
    float     y{};

    static unsigned int keysym_to_unicode[256];
    static bool         keysym_to_unicode_init = false;
    if (!keysym_to_unicode_init) {
        keysym_to_unicode_init = true;
        memset(keysym_to_unicode, 0, sizeof(keysym_to_unicode));
    }
    while (keep_running) {
        while (SDL_PollEvent(&event)) {
            // Snapshot the overlay state BEFORE ImGui processes the event: ImGui's
            // handling can close the overlay (e.g. a click on the Close button), which
            // sets config_overlay_active=false mid-event. Without the snapshot, the very
            // event that closed the overlay would then pass the !config_overlay_active
            // gate and leak through to the game, firing a bound command (button-press
            // sound / nav-target change). The game must never see input that arrived
            // while the overlay was open.
            const bool overlay_was_active = config_overlay_active;

            // forward all events to ImGUI
            ImGui_ImplSDL3_ProcessEvent(&event);

            // Forward to the config screen (binding capture, joystick hotplug)
            // while it is open.
            if (config_overlay_active) {
                vs_settings_ng::HandleConfigEvent(&event);
            }

            // now the VS processing of events
            switch (event.type) {
                case SDL_EVENT_KEY_UP:
                    // does same thing as KEYDOWN, but with different state.
                case SDL_EVENT_KEY_DOWN:
                    // Global (always-active) actions fire in any context (e.g. ConfigKey/Alt+C).
                    // Handled globally -> skip the context-specific dispatch so it doesn't double-fire.
                    if (HandleGlobalKey(event.key.key, event.key.mod, event.key.down, x, y)) {
                        break;
                    }
                    // While the config overlay is open, consume input (don't forward to the
                    // game) so clicks/keys don't pass through to the game behind.
                    if (!overlay_was_active && keyboard_func) {
                        SDL_GetMouseState(&x, &y);
                        (*keyboard_func)(event.key.key, event.key.mod, event.key.down, x, y);
                    }
                    break;

                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_BUTTON_UP:
                    if (!overlay_was_active && mouse_func) {
                        (*mouse_func)(event.button.button, event.button.down, event.button.x, event.button.y);
                    }
                    break;

                case SDL_EVENT_MOUSE_WHEEL:
                    // SDL3 reports the wheel as its own event (not a button).
                    // Synthesize wheel-up / wheel-down button presses so the
                    // existing mouse-button pipeline (lookupMouseButton maps
                    // WS_WHEEL_UP->3 / WS_WHEEL_DOWN->4) keeps working -- this
                    // is what drives scrolling in the base computer etc.
                    // Gated on overlay_was_active like the other game-forwarding
                    // so scrolling the config screen doesn't leak to the game.
                    if (!overlay_was_active && mouse_func) {
                        const float wheel_y = event.wheel.y;
                        if (wheel_y > 0.0F) {
                            (*mouse_func)(WS_WHEEL_UP, WS_MOUSE_DOWN, event.wheel.mouse_x, event.wheel.mouse_y);
                            (*mouse_func)(WS_WHEEL_UP, WS_MOUSE_UP, event.wheel.mouse_x, event.wheel.mouse_y);
                        } else if (wheel_y < 0.0F) {
                            (*mouse_func)(WS_WHEEL_DOWN, WS_MOUSE_DOWN, event.wheel.mouse_x, event.wheel.mouse_y);
                            (*mouse_func)(WS_WHEEL_DOWN, WS_MOUSE_UP, event.wheel.mouse_x, event.wheel.mouse_y);
                        }
                    }
                    break;

                case SDL_EVENT_MOUSE_MOTION:
                    if (event.motion.state) {
                        /* buttons are down */
                        if (!overlay_was_active && motion_func) {
                            (*motion_func)(event.motion.x, event.motion.y);
                        }
                    } else {
                        /* no buttons are down */
                        if (!overlay_was_active && passive_motion_func) {
                            (*passive_motion_func)(event.motion.x, event.motion.y);
                        }
                    }
                    break;

                case SDL_EVENT_WINDOW_RESIZED:
                    GetScreenAndWindowMeasurements();
                    // SetupSDLVideoMode(argc, argv);
                    {
                        // A manual window resize must also keep the in-game projection
                        // aspect consistent with the actual window size (otherwise the
                        // camera/cockpit renders at a stale aspect into the resized
                        // window). And persist the settled size so a manual resize
                        // survives a restart (debounced below; a live drag fires many
                        // RESIZED events).
                        auto &g = configuration().graphics;
                        if (g.resolution_y > 0) {
                            g.aspect_dbl = static_cast<double>(g.resolution_x) / static_cast<double>(g.resolution_y);
                            g.aspect_flt = static_cast<float>(g.resolution_x) / static_cast<float>(g.resolution_y);
                        }
                        s_persist_resize_w        = g.resolution_x;
                        s_persist_resize_h        = g.resolution_y;
                        s_persist_resize_deadline = SDL_GetTicks() + kResizeDebounceMS;
                    }
                    if (reshape_func != nullptr) {
                        (*reshape_func)(native_resolution_x, native_resolution_y);
                    }
                    break;

                case SDL_EVENT_JOYSTICK_ADDED:
                case SDL_EVENT_GAMEPAD_ADDED:
                    // A joystick appeared: attach the new device to a fake slot
                    // (no re-bind — bindings are set at startup).
                    winsys_refresh_joysticks();
                    break;

                case SDL_EVENT_JOYSTICK_REMOVED:
                case SDL_EVENT_GAMEPAD_REMOVED:
                    // Joystick removed: the fake slot stays; the device simply
                    // detaches. Nothing to re-init.
                    break;

                case SDL_EVENT_QUIT:
                    cleanexit    = true;
                    keep_running = false;
                    break;

                default:
                    break;
            }
        }
        // Apply a pending debounced resolution persistence once the resize events
        // have quieted down (no new event for kResizeDebounceMS). Writes
        // the settled window size to the user config so a manual resize survives a
        // restart.
        if (s_persist_resize_w >= 0 && SDL_GetTicks() >= s_persist_resize_deadline) {
            vs_settings_ng::PersistWindowResolution(s_persist_resize_w, s_persist_resize_h);
            s_persist_resize_w = -1;
            s_persist_resize_h = -1;
        }
        if (redisplay && (display_func != nullptr)) {
            redisplay = false;
            (*display_func)();
        } else if (idle_func != nullptr) {
            (*idle_func)();
            /* Delay for 1 ms.  This allows the other threads to do some
             *  work (otherwise the audio thread gets starved). */
        }
        SDL_Delay(1);
    }
    cleanexit = true;
    VSExit(0);
}

/*---------------------------------------------------------------------------*/
static std::once_flag winsys_atexit_flag;

/*!
 *  Sets the function to be called when program ends.  Note that this
 *  function should only be called once.
 *  \author  jfpatry
 *  \date    Created:  2000-10-20
 */
static void DoAtexit(const winsys_atexit_func_t func) {
    atexit_func = func;
}

void winsys_atexit(winsys_atexit_func_t func) {
    std::call_once(winsys_atexit_flag, DoAtexit, func);
}

/*---------------------------------------------------------------------------*/
/*!
 *  Exits the program
 *  \author  jfpatry
 *  \date    Created:  2000-10-20
 *  \date    Modified: 2000-10-20
 */
void winsys_exit(const int code) {
    winsys_shutdown();
    if (atexit_func != nullptr) {
        (*atexit_func)();
    }
    exit(code);
}

/* EOF */
