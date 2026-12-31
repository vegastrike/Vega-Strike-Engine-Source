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

#include <algorithm>
#include <assert.h>
#include <string>

#include "configuration/configuration.h"
#include "gl_globals.h"
#include "gl_init.h"
#include "gldrv/mouse_cursor.h"
#include "gui/config_screen.h"
#include "imgui_impl_sdl2.h"
#include "in_joystick.h"
#include "in_kb.h"
#include "libraries/gui/gui.h"
#include "root_generic/options.h"
#include "root_generic/vs_globals.h"
#include "root_generic/xml_support.h"
#include "SDL2/SDL_video.h"
#include "src/config_xml.h"
#include "src/vs_exit.h"
#include "src/vs_logging.h"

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
static SDL_Renderer *renderer   = nullptr;  // created at bootstrap; reused to re-issue logical size on resize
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

// Store real resolution
int native_resolution_x;
int native_resolution_y;

SDL_Rect total_display_bounds{};
SDL_Rect usable_display_bounds{};
SDL_Rect total_window_size_in_pixels{};
SDL_Rect usable_window_size_in_pixels{};
SDL_Rect total_logical_window_size{};
SDL_Rect usable_logical_window_size{};
SDL_Rect drawable_window_size{};

bool GetSDLDisplayNameByNumber(int screen_number, std::string &screen_name, int &id) {
    const int num_displays = SDL_GetNumVideoDisplays();
    if (screen_number < 0 || screen_number >= num_displays) {
        return false;
    }

    const char *name = SDL_GetDisplayName(screen_number);
    screen_name      = name ? name : "Unknown";
    id               = screen_number;
    return true;
}

static bool TryCreatingWindowAndRenderer(const char *title, const int width, const int height,
                                         const char *render_driver_hint, const Uint32 video_flags, SDL_Window **window,
                                         SDL_Renderer **renderer, const int display_ID) {
    *window   = nullptr;
    *renderer = nullptr;

    std::string operation_description =
            (boost::format("SDL_SetHint(SDL_HINT_RENDER_DRIVER, %1%)") % render_driver_hint).str();
    if (SDL_SetHint(SDL_HINT_RENDER_DRIVER, render_driver_hint) != SDL_FALSE) {
        VS_LOG_SDL_SUCCESS(operation_description);
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description =
            (boost::format("SDL_CreateWindowAndRenderer(%1%, %2%, %3%, ..., ...)") % width % height % video_flags)
                    .str();
    int const window_and_renderer = SDL_CreateWindowAndRenderer(width, height, video_flags, window, renderer);
    if (window_and_renderer < 0) {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    } else {
        VS_LOG_SDL_SUCCESS(operation_description);
    }

    operation_description = (boost::format("Setting window title to '%1%'") % title).str();
    SDL_SetWindowTitle(*window, title);

    // Always mark the window resizable (SDL_SetWindowResizable works dynamically,
    // independent of the creation flags). On a fullscreen launch the window was
    // created without SDL_WINDOW_RESIZABLE, so switching to windowed would lose
    // the resize handles/maximize button. Setting it explicitly here ensures a
    // windowed resize is possible whether we started fullscreen or windowed.
    operation_description = "SDL_SetWindowResizable(..., true)";
    SDL_SetWindowResizable(*window, SDL_TRUE);

    const int x           = SDL_WINDOWPOS_CENTERED_DISPLAY(display_ID);
    const int y           = SDL_WINDOWPOS_CENTERED_DISPLAY(display_ID);
    operation_description = (boost::format("SDL_SetWindowPosition(..., %1%, %2%)") % x % y).str();
    SDL_SetWindowPosition(*window, x, y);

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
    drawable_window_size.x         = 0;
    drawable_window_size.y         = 0;
    drawable_window_size.w         = 0;
    drawable_window_size.h         = 0;

    std::string     screen_name;
    int             display_id;
    int             configured_width  = configuration().graphics.resolution_x;
    int             configured_height = configuration().graphics.resolution_y;
    int             screen_number     = configuration().graphics.screen;
    bool            full_screen       = configuration().graphics.full_screen;
    float           ddpi;
    float           hdpi;
    float           vdpi;
    SDL_DisplayMode mode;

    std::string operation_description =
            (boost::format("GetSDLDisplayNameByNumber(%1%, screen_name, instance_ID)") % screen_number).str();
    if (GetSDLDisplayNameByNumber(screen_number, screen_name, display_id)) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("Display name: %1%") % screen_name).str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    {
        VS_LOG_SDL_INFO((boost::format("configured width: %1%; configured height: %2%; full screen configured: %3%") %
                         configured_width % configured_height % full_screen)
                                .str());
    }

    operation_description = (boost::format("SDL_GetDisplayBounds(%1%, &total_display_bounds)") % display_id).str();
    if (SDL_GetDisplayBounds(display_id, &total_display_bounds) == 0) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("total display bounds: x=%1%, y=%2%, w=%3%, h=%4%") % total_display_bounds.x %
                         total_display_bounds.y % total_display_bounds.w % total_display_bounds.h)
                                .str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description =
            (boost::format("SDL_GetDisplayUsableBounds(%1%, &usable_display_bounds)") % display_id).str();
    if (SDL_GetDisplayUsableBounds(display_id, &usable_display_bounds) == 0) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("usable display bounds: x=%1%, y=%2%, w=%3%, h=%4%") % usable_display_bounds.x %
                         usable_display_bounds.y % usable_display_bounds.w % usable_display_bounds.h)
                                .str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description = (boost::format("SDL_GetDisplayDPI(%1%, &ddpi, &hdpi, &vdpi)") % display_id).str();
    if (SDL_GetDisplayDPI(display_id, &ddpi, &hdpi, &vdpi) == 0) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("diagonal DPI: %1%") % ddpi).str());
        VS_LOG_SDL_INFO((boost::format("horizontal DPI: %1%") % hdpi).str());
        VS_LOG_SDL_INFO((boost::format("Vertical DPI: %1%") % vdpi).str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description = (boost::format("SDL_GetCurrentDisplayMode(%1%, &mode)") % display_id).str();
    if (SDL_GetCurrentDisplayMode(display_id, &mode) == 0) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("fmt=%1% w=%2% h=%3% refresh=%4%") % SDL_GetPixelFormatName(mode.format) %
                         mode.w % mode.h % mode.refresh_rate)
                                .str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    operation_description = (boost::format("SDL_GetDesktopDisplayMode(%1%, &mode)") % display_id).str();
    if (SDL_GetDesktopDisplayMode(display_id, &mode) == 0) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO((boost::format("fmt=%1% w=%2% h=%3% refresh=%4%") % SDL_GetPixelFormatName(mode.format) %
                         mode.w % mode.h % mode.refresh_rate)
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
    SDL_GetWindowSizeInPixels(window, &total_window_size_in_pixels.w, &total_window_size_in_pixels.h);
    VS_LOG_SDL_INFO((boost::format("window size in pixels: w=%1%, h=%2%") % total_window_size_in_pixels.w %
                     total_window_size_in_pixels.h)
                            .str());

    operation_description =
            (boost::format("SDL_GetWindowSize(%1%, &total_logical_window_size.w, &total_logical_window_size.h)") %
             window)
                    .str();
    SDL_GetWindowSize(window, &total_logical_window_size.w, &total_logical_window_size.h);
    VS_LOG_SDL_INFO((boost::format("total logical window size: w=%1%, h=%2%") % total_logical_window_size.w %
                     total_logical_window_size.h)
                            .str());

    operation_description = "Getting drawable size";
    SDL_GL_GetDrawableSize(window, &drawable_window_size.w, &drawable_window_size.h);
    VS_LOG_SDL_INFO(
            (boost::format("drawable size: w=%1%, h=%2%") % drawable_window_size.w % drawable_window_size.h).str());
    configuration().graphics.resolution_x = drawable_window_size.w;
    configuration().graphics.resolution_y = drawable_window_size.h;

    if (renderer) {
        operation_description = (boost::format("SDL_GetRendererOutputSize(%1%, &usable_window_size_in_pixels.w, "
                                               "&usable_window_size_in_pixels.h)") %
                                 renderer)
                                        .str();
        if (SDL_GetRendererOutputSize(renderer, &usable_window_size_in_pixels.w, &usable_window_size_in_pixels.h) ==
            0) {
            VS_LOG_SDL_SUCCESS(operation_description);
            VS_LOG_SDL_INFO((boost::format("usable window size in pixels: w=%1%, h=%2%") %
                             usable_window_size_in_pixels.w % usable_window_size_in_pixels.h)
                                    .str());
            native_resolution_x = usable_window_size_in_pixels.w;
            native_resolution_y = usable_window_size_in_pixels.h;
        } else {
            VS_LOG_SDL_ERROR(operation_description);
            return false;
        }

        operation_description = (boost::format("SDL_RenderSetLogicalSize(..., w=%1%, h=%2%") %
                                 configuration().graphics.resolution_x % configuration().graphics.resolution_y)
                                        .str();
        if (SDL_RenderSetLogicalSize(renderer, configuration().graphics.resolution_x,
                                     configuration().graphics.resolution_y) == 0) {
            VS_LOG_SDL_SUCCESS(operation_description);
        } else {
            VS_LOG_SDL_ERROR(operation_description);
            return false;
        }

        operation_description = (boost::format("SDL_RenderGetLogicalSize(%1%, &usable_logical_window_size.w, "
                                               "&usable_logical_window_size.h)") %
                                 renderer)
                                        .str();
        SDL_RenderGetLogicalSize(renderer, &usable_logical_window_size.w, &usable_logical_window_size.h);
        VS_LOG_SDL_INFO((boost::format("usable logical window size: w=%1%, h=%2%") % usable_logical_window_size.w %
                         usable_logical_window_size.h)
                                .str());
    } else {
        VS_LOG_SDL_INFO("No renderer");
        return false;
    }

    operation_description = "Calculating aspect ratios";
    if (configuration().graphics.resolution_y == 0) {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }
    configuration().graphics.aspect_dbl =
            static_cast<double>(usable_logical_window_size.w) / static_cast<double>(usable_logical_window_size.h);
    configuration().graphics.aspect_flt = static_cast<float>(configuration().graphics.aspect_dbl);

    constexpr double kDefaultAspectRatio = 4.0 / 3.0;
    double           bases_aspect_ratio  = kDefaultAspectRatio;
    if (configuration().graphics.bases.max_height > 0) {
        bases_aspect_ratio = static_cast<double>(configuration().graphics.bases.max_width) /
                             static_cast<double>(configuration().graphics.bases.max_height);
    }
    if (bases_aspect_ratio < configuration().graphics.aspect_dbl) {
        configuration().graphics.bases.max_height = configuration().graphics.resolution_y;
        configuration().graphics.bases.max_width =
                static_cast<int>(static_cast<double>(configuration().graphics.bases.max_height) * bases_aspect_ratio);
    } else if (bases_aspect_ratio == configuration().graphics.aspect_dbl) {
        configuration().graphics.bases.max_width  = configuration().graphics.resolution_x;
        configuration().graphics.bases.max_height = configuration().graphics.resolution_y;
    } else {
        configuration().graphics.bases.max_width = configuration().graphics.resolution_x;
        configuration().graphics.bases.max_height =
                static_cast<int>(static_cast<double>(configuration().graphics.bases.max_width) / bases_aspect_ratio);
    }
    VS_LOG_SDL_INFO(boost::format("main aspect ratio: %1%; bases aspect ratio: %2%; bases width and height: %3%x%4%") %
                    configuration().graphics.aspect_dbl % bases_aspect_ratio %
                    configuration().graphics.bases.max_width % configuration().graphics.bases.max_height);

    return true;
}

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

// Whether the in-game config overlay is open. While active, winsys suppresses
// forwarding mouse/keyboard to the game handlers (the overlay consumes input) so
// clicks don't pass through to the game behind.
static bool config_overlay_active = false;

void winsys_set_config_overlay_active(bool active) {
    config_overlay_active = active;
}

bool winsys_config_overlay_active() {
    return config_overlay_active;
}

// Re-attach joysticks when a device is hotplugged (SDL_JOYDEVICEADDED). We use
// fake-present slots set up at startup (bindings are bound there), so a new
// device is Attach()ed to the first free physical slot without re-binding
// (which would cause input inconsistency). On removal the slot just stays; the
// device detaches. bindings stay valid because they are keyed by slot index.
static void winsys_refresh_joysticks() {
    int n = SDL_NumJoysticks();
    n     = std::min(n, MAX_JOYSTICKS);
    // Attach each present device index to the matching free physical slot.
    for (int dev = 0; dev < n; ++dev) {
        for (int i = 0; i < MAX_JOYSTICKS; ++i) {
            if (i == MOUSE_JOYSTICK) {
                continue;
            }
            if (joystick[i] != nullptr && joystick[i]->joy == nullptr) {
                joystick[i]->Attach(dev);
                VS_LOG(important_info, (boost::format("[hotplug] attached device %1% to slot %2%") % dev % i));
                break;
            }
        }
    }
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

/*---------------------------------------------------------------------------*/
/*!
 *  Find the SDL display mode matching the requested resolution on the given
 *  display. Falls back to the desktop (native) mode when the requested resolution
 *  isn't an available fullscreen mode, so we never fail to enter fullscreen.
 *  (Per Evert: detect available resolutions and only offer those; if not gotten,
 *  fall back to native.)
 *
 *  @param display_ID       (input) The ID of the display in question
 *  @param display_bounds   (input/output) The desired display bounds (input), then
 *  the actual display bounds if different (output)
 *  @param out_mode         (output) The display mode found
 */
void FindFullscreenDisplayMode(const int display_ID, SDL_Rect &display_bounds, SDL_DisplayMode *out_mode) {
    int const num_modes = SDL_GetNumDisplayModes(display_ID);
    for (int i = 0; i < num_modes; ++i) {
        SDL_DisplayMode mode;
        if (SDL_GetDisplayMode(display_ID, i, &mode) != 0) {
            continue;
        }
        if (mode.w == display_bounds.w && mode.h == display_bounds.h) {
            *out_mode = mode;
            return;
        }
    }
    // Not an available fullscreen mode -> fall back to the desktop (native) mode.
    VS_LOG_AND_FLUSH(
            serious_warning,
            (boost::format(
                     "Requested fullscreen resolution %1%x%2% not available; falling back to the native/desktop mode") %
             display_bounds.w % display_bounds.h));
    if (SDL_GetDesktopDisplayMode(display_ID, out_mode) == 0) {
        display_bounds.w = out_mode->w;
        display_bounds.h = out_mode->h;
        return;
    }
    VS_LOG_FLUSH_EXIT(fatal, "Could not get desktop display mode", 1);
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

/*!
 *  Sets up the SDL OpenGL rendering context
 *  \author  jfpatry
 *  \date    Created:  2000-10-20
 */
static bool SetupSDLVideoMode() {
    const int       screen_number = configuration().graphics.screen;
    Uint32          video_flags   = 0;
    std::string     screen_name{};
    int             display_ID;
    SDL_DisplayMode mode_for_ID{};
    SDL_Rect        display_bounds{};

    std::string operation_description = "Setting color depth, etc.";
    SetColorDepthEtc();

    int        width       = configuration().graphics.resolution_x;
    int        height      = configuration().graphics.resolution_y;
    const bool full_screen = configuration().graphics.full_screen;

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
        operation_description = "FindFullscreenDisplayMode";
        video_flags |= SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIDDEN | SDL_WINDOW_ALLOW_HIGHDPI;
        FindFullscreenDisplayMode(display_ID, display_bounds, &mode_for_ID);
    } else {  // Not full screen
        operation_description = "Getting desktop display mode";
        video_flags |= SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_ALLOW_HIGHDPI;
        if (SDL_GetDesktopDisplayMode(display_ID, &mode_for_ID) == 0) {
            display_bounds.w = mode_for_ID.w;
            display_bounds.h = mode_for_ID.h;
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

    // Measure the ACTUAL window size after creation. In windowed mode the WM /
    // compositor may clamp a requested size down to fit the screen, so the game
    // must adopt the window it actually got rather than assume it got the
    // requested size (otherwise the viewport/layout render at the oversized
    // request while the window is smaller -> cut off). The GL drawable size is
    // the render target (native_resolution -> glViewport); the logical window
    // size is what the layout/HUD/ImGui/config-screen read (graphics.resolution).
    // On a non-scaling display these are equal; on a scaled display they differ
    // (points vs pixels) and we keep them distinct.
    operation_description = "SDL_GetRendererOutputSize(..., &native_resolution_x, &native_resolution_y)";
    if (SDL_GetRendererOutputSize(renderer, &native_resolution_x, &native_resolution_y) == 0) {
        VS_LOG_SDL_SUCCESS(operation_description);
        VS_LOG_SDL_INFO(
                (boost::format("native resolution: width=%1%, height=%2%") % native_resolution_x % native_resolution_y)
                        .str());
    } else {
        VS_LOG_SDL_ERROR(operation_description);
    }

    operation_description = "SDL_GetWindowSize(..., &width, &height)";
    SDL_GetWindowSize(window, &width, &height);
    VS_LOG_SDL_INFO((boost::format("window size: width=%1%, height=%2%") % width % height).str());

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
    if (SDL_GL_MakeCurrent(window, gl_context) == 0) {
        VS_LOG_SDL_SUCCESS(operation_description);
    } else {
        VS_LOG_SDL_ERROR(operation_description);
        return false;
    }

    // This makes our buffer swap synchronized with the monitor's vertical refresh
    if (SDL_GL_SetSwapInterval(1) < 0) {
        VS_LOG_AND_FLUSH(error, "SDL_GL_SetSwapInterval(1) failed");
        SDL_ClearError();
    }

    SDL_ShowWindow(window);

    GetScreenAndWindowMeasurements();

    // Initialize imgui
    InitGui(window, &gl_context);
    // Apply the persisted font size (config was loaded before this). Without
    // this the ImGui UI resets to the 18.0f hardcoded default in InitGui()
    // regardless of the saved graphics.font_point; the pending request is
    // applied at the next frame start via ImGui_ApplyPendingFontSize().
    RequestImGuiFontSize(configuration().graphics.font_point_flt);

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
        // Leave fullscreen
        SDL_SetWindowFullscreen(window, 0);
    }
    CleanupGui();  // ImGui backends still need the live context
    freeMouseCursors();
    if (gl_context != nullptr) {
        SDL_GL_DeleteContext(gl_context);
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
 *  \date    Modified: 2020-07-27 stephengtuggy
 */

void winsys_init(int *argc, char **argv, char const *window_title, char const *icon_title) {
    keep_running = true;

    std::atexit(winsys_cleanup);

    if (SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2")) {
        VS_LOG_AND_FLUSH(important_info, "SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, ...) succeeded");
    } else {
        VS_LOG_AND_FLUSH(warning, "SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, ...) failed");
        SDL_ClearError();
    }

#ifdef NO_SDL_JOYSTICK
    constexpr Uint32 sdl_flags = SDL_INIT_VIDEO | SDL_INIT_AUDIO;
#else
    // Automatically initializes joysticks as well
    constexpr Uint32 sdl_flags = SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER;
#endif

    gl_options.color_depth = configuration().graphics.color_depth;
    /*
     * Initialize SDL
     */
    if (SDL_Init(sdl_flags) < 0) {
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
        SDL_SetColorKey(icon, SDL_TRUE, static_cast<Uint32 *>(icon->pixels)[0]);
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
        // Release the partial window before trying again, so a persistently
        // failing mode doesn't stack windows, contexts or atexit handlers.
        if (window != nullptr) {
            // Leave fullscreen
            SDL_SetWindowFullscreen(window, 0);
        }
        CleanupGui();  // ImGui backends still need the live context
        freeMouseCursors();
        if (gl_context != nullptr) {
            SDL_GL_DeleteContext(gl_context);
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
        SDL_ShowCursor(visible ? SDL_ENABLE : SDL_DISABLE);
        vis = visible;
    }
}

// Apply a new resolution/fullscreen to the live window (from the in-game config
// screen). Sets configuration(), then applies windowed/fullscreen + size via
// SDL2, and forces the reshape so the viewport/measurements update immediately.
void winsys_apply_resolution(int width, int height, const bool full_screen) {
    auto &g       = configuration().graphics;
    g.full_screen = full_screen;

    if (window == nullptr) {
        g.resolution_x = width;
        g.resolution_y = height;
        return;
    }

    if (full_screen) {
        SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN);
        // Request a real fullscreen display mode so the selected resolution is
        // honored (not always desktop-res). If the exact size isn't an available
        // fullscreen mode, fall back to native. Update width/height to the mode
        // actually used so the measurements below track the real render size.
        SDL_DisplayMode fs_mode;
        SDL_Rect        display_bounds{};
        const int       screen_number = g.screen;
        FindFullscreenDisplayMode(screen_number, display_bounds, &fs_mode);
        SDL_SetWindowDisplayMode(window, &fs_mode);
    } else {
        SDL_SetWindowFullscreen(window, 0);
        SDL_SetWindowSize(window, width, height);
    }

    GetScreenAndWindowMeasurements();

    // Force the reshape so native_resolution_x/y and the GL viewport update; in
    // windowed this normally fires via SDL_WINDOWEVENT_RESIZED, but fullscreen
    // mode changes may not, so apply it directly here.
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

// Debounce state for window resizes. A live drag fires many SIZE_CHANGED/RESIZED
// events in quick succession; we re-init only after the resize has been quiet for
// kResizeDebounceMS, so we don't thrash the re-init on every intermediate frame.
static int              pending_resize_w  = -1;
static int              pending_resize_h  = -1;
static Uint32           resize_deadline   = 0;
static constexpr Uint32 kResizeDebounceMS = 250;

// Handle a window size change (resize or size-changed). Re-binds the game to the
// new actual window size and requests a redraw so the game re-renders at the new
// size. This is the actual re-init; callers debounce it via the resize_request below.
static void handle_window_resize(int new_w, int new_h) {
    GetScreenAndWindowMeasurements();

    GFXReinitConfig();
    if (reshape_func != nullptr) {
        (*reshape_func)(configuration().graphics.resolution_x, configuration().graphics.resolution_y);
    }
    // A resize must trigger a redraw (the event loop only redraws on redisplay,
    // otherwise it relies on idle_func which can be paused, e.g. in the overlay).
    redisplay = true;
}

void winsys_process_events() {
    SDL_Event event;
    int       x{};
    int       y{};
    bool      state;

    static unsigned int keysym_to_unicode[256];
    static bool         keysym_to_unicode_init = false;
    if (!keysym_to_unicode_init) {
        keysym_to_unicode_init = true;
        memset(keysym_to_unicode, 0, sizeof(keysym_to_unicode));
    }
    while (keep_running) {
        SDL_LockAudio();
        SDL_UnlockAudio();
        while (SDL_PollEvent(&event) != 0) {
            // forward all events to ImGui (drives the config screen, and any
            // other ImGui UI) without altering the game's own dispatch below.
            ImGui_ImplSDL2_ProcessEvent(&event);
            // Forward to the config screen (binding capture, joystick hotplug)
            // while it is open.
            vs_settings_ng::HandleConfigEvent(&event);

            state = false;
            switch (event.type) {
                case SDL_KEYUP:
                    state = true;
                    // does same thing as KEYDOWN, but with different state.
                case SDL_KEYDOWN:

                    // Global (always-active) actions fire in any context (in-flight,
                    // docked, nav, text) -- e.g. Alt+C (ConfigKey) opens the settings
                    // screen regardless of where the player is. Handled globally so it
                    // is not double-fired by the context-specific dispatch below.
                    SDL_GetMouseState(&x, &y);
                    if (HandleGlobalKey(event.key.keysym.sym, event.key.keysym.mod, !state, x, y)) {
                        break;
                    }

                    if (!config_overlay_active && (keyboard_func != nullptr)) {
                        // Send the event
                        (*keyboard_func)(event.key.keysym.sym, event.key.keysym.mod, state, x, y);
                    }
                    break;

                case SDL_MOUSEBUTTONDOWN:
                case SDL_MOUSEBUTTONUP:
                    if (!config_overlay_active && (mouse_func != nullptr)) {
                        (*mouse_func)(event.button.button, event.button.state, event.button.x, event.button.y);
                    }
                    break;

                case SDL_MOUSEWHEEL:
                    // SDL2 reports the wheel as its own event (SDL_MOUSEWHEEL,
                    // not a button press). Synthesize wheel-up / wheel-down
                    // button presses so the existing mouse-button pipeline
                    // (WS_WHEEL_UP->3 / WS_WHEEL_DOWN->4 in lookupMouseButton)
                    // keeps working -- this drives scrolling in the base
                    // computer, navscreen, pickers, etc.
                    if (mouse_func != nullptr) {
                        int mx = 0;
                        int my = 0;
                        SDL_GetMouseState(&mx, &my);
                        if (event.wheel.y > 0) {
                            (*mouse_func)(WS_WHEEL_UP, WS_MOUSE_DOWN, mx, my);
                            (*mouse_func)(WS_WHEEL_UP, WS_MOUSE_UP, mx, my);
                        } else if (event.wheel.y < 0) {
                            (*mouse_func)(WS_WHEEL_DOWN, WS_MOUSE_DOWN, mx, my);
                            (*mouse_func)(WS_WHEEL_DOWN, WS_MOUSE_UP, mx, my);
                        }
                    }
                    break;

                case SDL_MOUSEMOTION:
                    if (!config_overlay_active) {
                        if (event.motion.state != 0U) {
                            /* buttons are down */
                            if (motion_func != nullptr) {
                                (*motion_func)(event.motion.x, event.motion.y);
                            }
                        } else if (passive_motion_func != nullptr) {
                            /* no buttons are down */
                            (*passive_motion_func)(event.motion.x, event.motion.y);
                        }
                    }
                    break;

                case SDL_WINDOWEVENT:
                    // event.type == SDL_WINDOWEVENT (0x200); the actual sub-type is
                    // event.window.event (RESIZED=5, SIZE_CHANGED=6, MOVED=3, ...).
                    // Record the latest resize; the actual re-init is performed once
                    // the resize has been quiet for kResizeDebounceMS (debounced,
                    // checked after the event pump), so a live drag doesn't thrash it.
                    switch (event.window.event) {
                        case SDL_WINDOWEVENT_RESIZED:
                        case SDL_WINDOWEVENT_SIZE_CHANGED:
                            GetScreenAndWindowMeasurements();
                            {
                                auto &g = configuration().graphics;
                                if (g.resolution_y > 0) {
                                    g.aspect_dbl =
                                            static_cast<double>(g.resolution_x) / static_cast<double>(g.resolution_y);
                                    g.aspect_flt =
                                            static_cast<float>(g.resolution_x) / static_cast<float>(g.resolution_y);
                                }
                                pending_resize_w = g.resolution_x;
                                pending_resize_h = g.resolution_y;
                                resize_deadline  = SDL_GetTicks() + kResizeDebounceMS;
                            }
                            if (reshape_func != nullptr) {
                                (*reshape_func)(native_resolution_x, native_resolution_y);
                            }
                            break;
                        default:
                            // Other window events (moved, exposed, shown, ...)
                            // need no re-init; ignore.
                            break;
                    }
                    break;

                case SDL_JOYDEVICEADDED:
                    // A joystick appeared: attach the new device to a free slot
                    // (no re-bind — bindings are set at startup).
                    winsys_refresh_joysticks();
                    break;

                case SDL_JOYDEVICEREMOVED:
                    // Joystick removed: the fake slot stays; the device simply
                    // detaches. Nothing to re-init.
                    break;

                case SDL_QUIT:
                    cleanexit    = true;
                    keep_running = false;
                    break;
                default:
                    break;
            }
            SDL_LockAudio();
            SDL_UnlockAudio();
        }
        // Apply a pending debounced resize now that the resize events have quieted
        // down (no new event for kResizeDebounceMS). This re-binds the viewport /
        // config to the final size and requests a redraw.
        if (pending_resize_w >= 0 && SDL_GetTicks() >= resize_deadline) {
            handle_window_resize(pending_resize_w, pending_resize_h);
            pending_resize_w = -1;
            pending_resize_h = -1;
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
/*!
 *  Sets the function to be called when program ends.  Note that this
 *  function should only be called once.
 *  \author  jfpatry
 *  \date    Created:  2000-10-20
 */
void winsys_atexit(winsys_atexit_func_t func) {
    static bool called = false;
    if (called) {
        VS_LOG_AND_FLUSH(error, "winsys_atexit called twice");
    }
    called = true;
}

/*---------------------------------------------------------------------------*/
/*!
 *  Exits the program
 *  \author  jfpatry
 *  \date    Created:  2000-10-20
 *  \date    Modified: 2000-10-20
 */
void winsys_exit(int code) {
    // Reverting resolution by exiting fullscreen
    SDL_SetWindowFullscreen(window, 0);

    winsys_shutdown();
    if (atexit_func != nullptr) {
        (*atexit_func)();
    }
    exit(code);
}

/* EOF */
