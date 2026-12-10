/*
 * base_interface.cpp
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


#define PY_SSIZE_T_CLEAN
#include <boost/python.hpp>

#include <Python.h>
#include <algorithm>
#include <string>

#include <boost/range/algorithm/find.hpp>

#include "root_generic/vega_random.h"
#include "src/vega_cast_utils.h"
#include "cmd/vega_py_run.h"
#include "cmd/base.h"
#include "gldrv/winsys.h"
#include "vegadisk/vsfilesystem.h"
#include "src/vs_logging.h"
#include "root_generic/lin_time.h"
#include "src/audiolib.h"
#include "gfx/camera.h"
#include "gfx_generic/cockpit_generic.h"
#include "src/python/init.h"
#include "src/python/python_compile.h"
#include "cmd/planet.h"
#include "cmd/base_util.h"
#include "src/config_xml.h"
#include "src/save_util.h"
#include "cmd/unit_util.h"
#include "gfx/cockpit.h"
#include "gfx/ani_texture.h"
#include "cmd/music.h"
#include "src/universe_util.h"
#ifdef RENDER_FROM_TEXTURE
#include "gfx/stream_texture.h"
#endif
#include "src/main_loop.h"
#include "src/in_kb.h"
#include "src/universe.h"

#include "cmd/ai/communication.h"
#include "audio/SceneManager.h"
#include "gldrv/mouse_cursor.h"

#include "imgui/imgui.h"
#include "gui/vega_text.h"
#include "libraries/gui/gui.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_opengl3.h"

VegaRandom base_interface_random{};

// shows the offset on the lower edge of the screen (for the text line there)
constexpr double kYLower = -0.9;

static unsigned int &getMouseButtonMask() {
    static unsigned int mask = 0;
    return mask;
}

static void biModifyMouseSensitivity(int &x, int &y, bool invert) {
    int xrez = configuration().graphics.resolution_x;
    const int whentodouble = configuration().joystick.double_mouse_position;
    const float factor = configuration().joystick.double_mouse_factor_flt;
    if (xrez >= whentodouble) {
        x -= configuration().graphics.resolution_x / 2;
        y -= configuration().graphics.resolution_y / 2;
        if (invert) {
            x = static_cast<int>(x / factor);
            y = static_cast<int>(y / factor);
        } else {
            x = static_cast<int>(x * factor);
            y = static_cast<int>(y * factor);
        }
        x += configuration().graphics.resolution_x / 2;
        y += configuration().graphics.resolution_y / 2;
        if (x > configuration().graphics.resolution_x) {
            x = configuration().graphics.resolution_x;
        }
        if (y > configuration().graphics.resolution_y) {
            y = configuration().graphics.resolution_y;
        }
        if (x < 0) {
            x = 0;
        }
        if (y < 0) {
            y = 0;
        }
    }
}

static bool created_base = false;
static int created_music = -1;

void ModifyMouseSensitivity(int &x, int &y) {
    // FIXME enabling this breaks mouse over events in the main menu
    // biModifyMouseSensitivity(x, y, false);
}

#ifdef BASE_MAKER
#include <stdio.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif //tells VCC not to generate min/max macros
#include <windows.h>
#endif
static char makingstate = 0;
#endif
extern const char *mission_key; //defined in main.cpp
bool BaseInterface::Room::BaseTalk::hastalked = false;

#define NEW_GUI

#ifdef NEW_GUI
#include "cmd/basecomputer.h"
#include "../gui/eventmanager.h"
#endif

using namespace VSFileSystem;
std::vector<unsigned int> base_keyboard_queue;


#define mymin(a, b) ( ( (a) < (b) ) ? (a) : (b) )

// Letterboxed base viewport rect (in configured-resolution space), centered, from
// graphics.bases.max_width/height. Returns false if no letterbox applies (the base
// should fill the whole screen). This is the base-aspect viewport the imgui bases
// render into; the GL viewport maps it onto native pixels.
static bool base_viewport_rect(int &x, int &y, int &w, int &h) {
    const int sw = configuration().graphics.resolution_x;
    const int sh = configuration().graphics.resolution_y;
    const int mw = configuration().graphics.bases.max_width;
    const int mh = configuration().graphics.bases.max_height;
    if (mw <= 0 || mh <= 0) {
        return false;
    }
    int const rw = std::min(sw, mw);
    int const rh = std::min(sh, mh);
    if (rw >= sw && rh >= sh) {
        return false;      // base fills the screen
    }
    x = (sw - rw) / 2;
    y = (sh - rh) / 2;
    w = rw; h = rh;
    return true;
}

static void SetupViewport() {
    int vx = 0;
    int vy = 0;
    int vw = 0;
    int vh = 0;
    if (base_viewport_rect(vx, vy, vw, vh)) {
        // Map the configured-resolution letterbox onto native (actual) pixels.
        const int sw = configuration().graphics.resolution_x;
        const int sh = configuration().graphics.resolution_y;
        float const sx = sw > 0 ? static_cast<float>(native_resolution_x) / static_cast<float>(sw) : 1.0F;
        float const sy = sh > 0 ? static_cast<float>(native_resolution_y) / static_cast<float>(sh) : 1.0F;
        glViewport(static_cast<int>(vx * sx), static_cast<int>(vy * sy), static_cast<int>(vw * sx), static_cast<int>(vh * sy));
    } else {
        glViewport(0, 0, native_resolution_x, native_resolution_y);
    }
}

// Convert a mouse position (SDL logical window points, i.e. io.DisplaySize space)
// to base normalized -1..1 coordinates, mapping through the base letterbox window.
// Returns false if the mouse is outside the base letterbox (in the letterbox bars),
// in which case the base normalized coords are left untouched.
static bool mouseToBaseNormalized(int mx, int my, float &nx, float &ny) {
    // The base letterbox is expressed in configured/logical resolution space, which
    // is the same space the mouse arrives in (SDL logical points == io.DisplaySize).
    const int sw = configuration().graphics.resolution_x;
    const int sh = configuration().graphics.resolution_y;
    if (sw <= 0 || sh <= 0) return false;
    int vx = 0, vy = 0, vw = 0, vh = 0;
    bool letterboxed = base_viewport_rect(vx, vy, vw, vh);
    if (!letterboxed) {
        vx = 0; vy = 0; vw = sw; vh = sh;
    }
    if (mx < vx || mx >= vx + vw || my < vy || my >= vy + vh) {
        return false;   // mouse is in the letterbox bars, not over the base
    }
    // Map into the letterbox window -> [0,1] -> normalized -1..1 (Y-inverted).
    nx = 2.0f * static_cast<float>(mx - vx) / static_cast<float>(vw) - 1.0f;
    ny = 1.0f - 2.0f * static_cast<float>(my - vy) / static_cast<float>(vh);
    return true;
}

// The base letterbox window offset (in configured-resolution space). 0,0 if the
// base fills the whole screen. Used to offset base text so it lands inside the
// letterboxed base window instead of at the screen edge.
static void baseLetterboxOffset(int &ox, int &oy) {
    int vx = 0, vy = 0, vw = 0, vh = 0;
    if (base_viewport_rect(vx, vy, vw, vh)) {
        ox = vx; oy = vy;
    } else {
        ox = 0; oy = 0;
    }
}

#undef mymin

BaseInterface::Room::~Room() {
    for (auto & link : links) {
        if (link != nullptr) {
            delete link;
            link = nullptr;
        }
    }
    for (auto & obj : objs) {
        if (obj != nullptr) {
            delete obj;
            obj = nullptr;
        }
    }
}

BaseInterface::Room::Room() = default;

void BaseInterface::Room::BaseObj::Draw(BaseInterface *base) {
//Do nothing...
}

static FILTER BlurBases() {
    const bool blur_bases = configuration().graphics.bases.blur_bases;
    return blur_bases ? BILINEAR : NEAREST;
}

BaseInterface::Room::BaseVSSprite::BaseVSSprite(const std::string &spritefile, const std::string &ind) :
        BaseObj(ind), spr(spritefile.c_str(), BlurBases(), GFXTRUE) {
}

BaseInterface::Room::BaseVSSprite::~BaseVSSprite() {
    if (soundsource) {
        BaseUtil::DestroyVideoSoundStream(soundsource, soundscene);
    }
    spr.ClearTimeSource();
}

BaseInterface::Room::BaseVSMovie::BaseVSMovie(const std::string &moviefile, const std::string &ind) :
        BaseVSSprite(ind, VSSprite(AnimatedTexture::CreateVideoTexture(moviefile), 0, 0, 2, 2, 0, 0, true)) {
    playing = false;
    soundscene = "video";
    if (g_game.sound_enabled && spr.LoadSuccess()) {
        soundsource = BaseUtil::CreateVideoSoundStream(moviefile, soundscene);
        spr.SetTimeSource(soundsource);
    } else {
        spr.Reset();
    }
    SetHidePointer(true);
}

void BaseInterface::Room::BaseVSMovie::SetHidePointer(bool hide) {
    hidePointer = hide;
    hidePointerTime = realTime();
}

void BaseInterface::Room::BaseVSSprite::SetSprite(const std::string &spritefile) {
    //Destroy SPR
    spr.~VSSprite();
    //Re-create it (in case you don't know the following syntax,
    //which is a weird but standard syntax,
    //it initializes spr instead of allocating memory for it)
    //PS: I hope it doesn't break many compilers ;)
    //(if it does, spr will have to become a pointer)
    new(&spr)VSSprite(spritefile.c_str(), BlurBases(), GFXTRUE);
}

void BaseInterface::Room::BaseVSMovie::SetMovie(const std::string &moviefile) {
    //Get sprite position and size so that we can preserve them
    float x, y, w, h, rot;
    spr.GetPosition(x, y);
    spr.GetSize(w, h);
    spr.GetRotation(rot);

    //See notes above
    spr.~VSSprite();
    new(&spr)VSSprite(AnimatedTexture::CreateVideoTexture(moviefile), x, y, w, h, 0, 0, true);
    spr.SetRotation(rot);

    if (soundsource) {
        BaseUtil::DestroyVideoSoundStream(soundsource, soundscene);
    }
    soundscene = "video";
    playing = false;
    if (g_game.sound_enabled) {
        soundsource = BaseUtil::CreateVideoSoundStream(moviefile, soundscene);
        spr.SetTimeSource(soundsource);
    } else {
        spr.Reset();
    }
}

float BaseInterface::Room::BaseVSMovie::GetTime() const {
    return spr.getTexture()->curTime();
}

void BaseInterface::Room::BaseVSMovie::SetTime(float t) {
    spr.getTexture()->setTime(t);
}

void BaseInterface::Room::BaseVSSprite::Draw(BaseInterface *base) {
    const float AlphaTestingCutoff = configuration().graphics.bases.alpha_test_cutoff_flt;
    GFXAlphaTest(GREATER, AlphaTestingCutoff);
    GFXBlendMode(SRCALPHA, INVSRCALPHA);
    GFXEnable(TEXTURE0);
    // The colour is global, and the location-marker block and the text backgrounds both leave
    // their own alpha in it. A base sprite is unmodulated, so set it here rather than inherit it.
    GFXColor4f(1, 1, 1, 1);
    spr.Draw();
    GFXAlphaTest(ALWAYS, 0);

    // Play the associated source if it isn't playing
    if (soundsource) {
        if (!soundsource->isPlaying()) {
            soundsource->startPlaying();
        }
    }
}

void BaseInterface::Room::BaseVSMovie::Draw(BaseInterface *base) {
    if (!soundsource) {
        // If it's not playing, mark as playing, and reset the sprite's animation
        // (it's not automatic without a time source)
        if (!playing) {
            playing = true;
            spr.Reset();
        }
    }

    // Hide mouse pointer
    if (base && hidePointer && base->mouse_pointer_style_ != MOUSE_POINTER_NONE) {
        double time = realTime();
        if (hidePointerTime < 0.0) {
            hidePointerTime = time + 1.0;
        } else if (time > hidePointerTime) {
            base->mouse_pointer_style_ = MOUSE_POINTER_NONE;
            hidePointerTime = -1.0;
        }
    }

    BaseInterface::Room::BaseVSSprite::Draw(base);

    if (!soundsource) {
        // If there is no sound source, and the sprite is an animated sprite, and
        // it's finished, then we must invoke the callback
        if (!getCallback().empty() && spr.Done()) {
            RunPython(getCallback().c_str());
            playing = false;
        }
    }
}

bool BaseInterface::Room::BaseVSSprite::isPlaying() const {
    return soundsource && soundsource->isPlaying();
}

void BaseInterface::Room::BaseShip::Draw(BaseInterface *base) {
    Unit *un = base->caller.GetUnit();
    if (un) {
        GFXHudMode(GFXFALSE);
        float tmp = configuration().graphics.fov_flt;
        const float standard_fov = configuration().graphics.bases.fov_flt;
        (configuration()).graphics.fov_flt = standard_fov;
        float tmp1 = _Universe->AccessCamera()->GetFov();
        _Universe->AccessCamera()->SetFov(standard_fov);
        Vector p, q, r;
        _Universe->AccessCamera()->GetOrientation(p, q, r);
        float co = _Universe->AccessCamera()->getCockpitOffset();
        _Universe->AccessCamera()->setCockpitOffset(0);
        _Universe->AccessCamera()->UpdateGFX();
        QVector pos = _Universe->AccessCamera()->GetPosition();
        Matrix cam(p.i, p.j, p.k, q.i, q.j, q.k, r.i, r.j, r.k, pos);
        Matrix final;
        Matrix newmat = mat;
        newmat.p.k *= un->rSize();
        newmat.p += QVector(0, 0, configuration().graphics.znear_dbl);
        newmat.p.i *= newmat.p.k;
        newmat.p.j *= newmat.p.k;
        MultMatrix(final, cam, newmat);
        SetupViewport();
        GFXClear(GFXFALSE);         //clear the zbuf

        GFXEnable(DEPTHTEST);
        GFXEnable(DEPTHWRITE);
        GFXEnable(LIGHTING);
        int light = 0;
        GFXCreateLight(light,
                GFXLight(true,
                        GFXColor(1, 1, 1, 1),
                        GFXColor(1, 1, 1, 1),
                        GFXColor(1, 1, 1, 1),
                        GFXColor(0.1, 0.1, 0.1, 1),
                        GFXColor(1, 0, 0),
                        GFXColor(1, 1, 1, 0),
                        24),
                true);

        (un)->DrawNow(final, FLT_MAX, false);
        GFXDeleteLight(light);
        GFXDisable(DEPTHTEST);
        GFXDisable(DEPTHWRITE);
        GFXDisable(LIGHTING);
        GFXDisable(TEXTURE1);
        GFXEnable(TEXTURE0);
        _Universe->AccessCamera()->setCockpitOffset(co);
        _Universe->AccessCamera()->UpdateGFX();
        SetupViewport();
        GFXHudMode(GFXTRUE);
        (configuration()).graphics.fov_flt = tmp;
        _Universe->AccessCamera()->SetFov(tmp1);
    }
}

void BaseInterface::Room::Draw(BaseInterface *base) const {
    for (auto *obj : objs) {
        if (obj != nullptr) {
            GFXBlendMode(SRCALPHA, INVSRCALPHA);
            obj->Draw(base);
        }
    }
    GFXBlendMode(SRCALPHA, INVSRCALPHA);
    //draw location markers
    //<!-- config options in the "graphics" section -->
    //<var name="base_enable_locationmarkers" value="true"/>
    //<var name="base_locationmarker_sprite" value="base_locationmarker.spr"/>
    //<var name="base_draw_locationtext" value="true"/>
    //<var name="base_locationmarker_textoffset_x" value="0.025"/>
    //<var name="base_locationmarker_textoffset_y" value="0.025"/>
    //<var name="base_locationmarker_drawalways" value="false"/>
    //<var name="base_locationmarker_distance" value="0.5"/>
    //<var name="base_locationmarker_textcolor_r" value="1.0"/>
    //<var name="base_locationmarker_textcolor_g" value="1.0"/>
    //<var name="base_locationmarker_textcolor_b" value="1.0"/>
    //<var name="base_drawlocationborders" value="false"/>
    const bool enable_markers = configuration().graphics.bases.enable_location_markers;
    const bool draw_text = configuration().graphics.bases.draw_location_text;
    const bool draw_always = configuration().graphics.bases.location_marker_draw_always;
    const float base_text_background_alpha = configuration().graphics.bases.text_background_alpha_flt;
    if (enable_markers) {
        float x;
        float y;
        float text_wid;
        float text_hei;
        //get offset from config;
        const float text_offset_x = configuration().graphics.bases.location_marker_text_offset_x_flt;
        const float text_offset_y = configuration().graphics.bases.location_marker_text_offset_y_flt;
        const float text_color_r = configuration().graphics.bases.location_marker_text_color_r_flt;
        const float text_color_g = configuration().graphics.bases.location_marker_text_color_g_flt;
        const float text_color_b = configuration().graphics.bases.location_marker_text_color_b_flt;
        // loop through all links and draw a marker for each
        for (auto *link : links) {
            if (link && ((link->alpha < 1) || draw_always)) {
                if (draw_always) {
                    link->alpha = 1;
                }                          //set all alphas to visible
                x = (link->x + (link->wid / 2));                         //get the center of the location
                y = (link->y + (link->hei / 2));                         //get the center of the location

                /* draw marker */
                const std::string spritefile_marker = configuration().graphics.bases.location_marker_sprite;
                if (!spritefile_marker.empty() && link->text.find("XXX") != 0) {
                    static VSSprite *spr_marker = new VSSprite(spritefile_marker.c_str());
                    float wid;
                    float hei;
                    spr_marker->GetSize(wid, hei);
                    //check if the sprite is near a screenedge and correct its position if necessary
                    if ((x + (wid / 2)) >= 1) {
                        x = (1 - (wid / 2));
                    }
                    if ((y + (hei / 2)) >= 1) {
                        y = (1 - (hei / 2));
                    }
                    if ((x - (wid / 2)) <= -1) {
                        x = (-1 + (wid / 2));
                    }
                    if ((y - (hei / 2)) <= kYLower) {
                        y = static_cast<float>(kYLower + (hei / 2));
                    }
                    spr_marker->SetPosition(x, y);
                    GFXDisable(TEXTURE1);
                    GFXEnable(TEXTURE0);
                    GFXColor4f(1, 1, 1, link->alpha);
                    spr_marker->Draw();
                    // The marker fades with the cursor distance; nothing else on the base
                    // screen is meant to.
                    GFXColor4f(1, 1, 1, 1);
                }                     //if spritefile
                if (draw_text) {
                    GFXDisable(TEXTURE0);
                    TextPlane text_marker;
                    text_marker.SetText(link->text);
                    text_marker.setResolution(
                            static_cast<float>(configuration().graphics.bases.max_width),
                            static_cast<float>(configuration().graphics.bases.max_height));
                    int marker_ox = 0;
                    int marker_oy = 0;
                    baseLetterboxOffset(marker_ox, marker_oy);
                    text_marker.setOffset(static_cast<float>(marker_ox), static_cast<float>(marker_oy));
                    text_marker.GetCharSize(text_wid,
                            text_hei);                           //get average charactersize
                    float text_pos_x = x + text_offset_x;                                  //align right ...
                    float text_pos_y = y + text_offset_y + text_hei;                         //...and on top
                    // calc ~width of text (=multiply the average characterwidth with the number of characters)
                    text_wid = static_cast<float>(static_cast<double>(text_wid)
                            * static_cast<double>(link->text.length()) * 0.25);
                    if ((text_pos_x + text_offset_x + text_wid)
                            >= 1) {                                   //check right screenborder
                        text_pos_x =
                                (x - fabs(text_offset_x) - text_wid);
                    }                                   //align left
                    if ((text_pos_y + text_offset_y)
                            >= 1) {                                            //check upper screenborder
                        text_pos_y = (y
                                - fabs(text_offset_y));
                    }                                          //align on bottom
                    if ((text_pos_y + text_offset_y - text_hei)
                            <= kYLower) {                             //check lower screenborder
                        text_pos_y = (y + fabs(text_offset_y)
                                + text_hei);
                    }   //align on top
                    GFXColor const temp_marker_color(text_color_r, text_color_g, text_color_b, link->alpha);
                    text_marker.color = static_cast<ImU32>(temp_marker_color);
                    text_marker.SetPos(text_pos_x, text_pos_y);
                    if (link->pythonfile != "#" && text_marker.GetText().find("XXX") != 0) {
                        GFXColor const tmpbg(text_marker.background_color);
                        bool const transparent = (0 == tmpbg.a);
                        if (transparent) {
                            GFXColor const temp_background_color( 0, 0, 0, base_text_background_alpha );
                            text_marker.background_color = static_cast<ImU32>(temp_background_color);
                        }
                        text_marker.Draw(text_marker.GetText(), 0, true, false, transparent);
                        text_marker.background_color = static_cast<ImU32>(tmpbg);
                    }
                    GFXEnable(TEXTURE0);
                }                     //if draw_text
            }
        }
    }     //enable_markers

    const bool draw_borders = configuration().graphics.bases.draw_location_borders;
    const bool debug_markers = configuration().graphics.bases.enable_debug_markers;
    if (draw_borders || debug_markers) {
        float x;
        float y;
        float text_wid;
        float text_hei;
        //get offset from config;
        const float text_offset_x = configuration().graphics.bases.location_marker_text_offset_x_flt;
        const float text_offset_y = configuration().graphics.bases.location_marker_text_offset_y_flt;
        for (auto const *link : links) {          //loop through all links and draw a marker for each
            if (link != nullptr) {
                //Debug marker
                if (debug_markers) {
                    //compute label position
                    x = (link->x + (link->wid / 2));                         //get the center of the location
                    y = (link->y + (link->hei / 2));                         //get the center of the location
                    TextPlane text_marker;
                    text_marker.SetText(link->index);
                    text_marker.setResolution(
                            static_cast<float>(configuration().graphics.bases.max_width),
                            static_cast<float>(configuration().graphics.bases.max_height));
                    int marker_ox = 0;
                    int marker_oy = 0;
                    baseLetterboxOffset(marker_ox, marker_oy);
                    text_marker.setOffset(static_cast<float>(marker_ox), static_cast<float>(marker_oy));
                    text_marker.GetCharSize(text_wid, text_hei);                       //get average charactersize
                    float text_pos_x = x + text_offset_x;                              //align right ...
                    float text_pos_y = y + text_offset_y + text_hei;                     //...and on top
                    // calc ~width of text (=multiply the average characterwidth with the number of characters)
                    text_wid = static_cast<float>(text_wid * static_cast<double>(link->text.length()) * 0.25);
                    if ((text_pos_x + text_offset_x + text_wid)
                            >= 1) {                               //check right screenborder
                        text_pos_x = (x - fabs(text_offset_x) - text_wid);
                    }                               //align left
                    if ((text_pos_y + text_offset_y)
                            >= 1) {                                        //check upper screenborder
                        text_pos_y = (y - fabs(text_offset_y));
                    }                                      //align on bottom
                    if ((text_pos_y + text_offset_y - text_hei)
                            <= kYLower) {                         //check lower screenborder
                        text_pos_y = (y + fabs(text_offset_y) + text_hei);
                    }                               //align on top
                    if (enable_markers) {
                        text_pos_y += text_hei;
                    }
                    GFXColor const white_color(1, 1, 1, 1);
                    text_marker.color = static_cast<ImU32>(white_color);
                    text_marker.SetPos(text_pos_x, text_pos_y);

                    GFXDisable(TEXTURE0);
                    GFXColor const tmpbg(text_marker.background_color);
                    bool const transparent = (0 == tmpbg.a);
                    if (transparent) {
                        GFXColor const temp_background_color( 0, 0, 0, base_text_background_alpha );
                        text_marker.background_color = static_cast<ImU32>(temp_background_color);
                    }
                    text_marker.Draw(text_marker.GetText(), 0, true, false, transparent);
                    text_marker.background_color = static_cast<ImU32>(tmpbg);
                    GFXEnable(TEXTURE0);
                }
                //link border
                GFXColor4f(1, 1, 1, 1);
                Vector const c1(link->x, link->y, 0);
                Vector const c3(link->wid + c1.i, link->hei + c1.j, 0);
                Vector const c2(c1.i, c3.j, 0);
                Vector const c4(c3.i, c1.j, 0);
                GFXDisable(TEXTURE0);
                const float verts[5 * 3] = {
                        c1.x, c1.y, c1.z,
                        c2.x, c2.y, c2.z,
                        c3.x, c3.y, c3.z,
                        c4.x, c4.y, c4.z,
                        c1.x, c1.y, c1.z,
                };
                GFXDraw(GFXLINESTRIP, verts, 5);
                GFXEnable(TEXTURE0);
            }
        }
    }     //if draw_borders
}

static std::vector<BaseInterface::Room::BaseTalk *> active_talks;

BaseInterface::Room::BaseTalk::BaseTalk(const std::string &msg, const std::string &ind, bool only_one)
        : BaseObj(ind), curchar(0), curtime(0.0), message(msg) {
    if (only_one) {
        active_talks.clear();
    }
    active_talks.push_back(this);
}

void BaseInterface::Room::BaseText::Draw(BaseInterface *base) {
    const int base_max_width = configuration().graphics.bases.max_width;
    const int base_max_height = configuration().graphics.bases.max_height;
    if (base_max_width > 0 && base_max_height > 0) {
        text.setResolution(static_cast<float>(base_max_width), static_cast<float>(base_max_height));
        int ox = 0;
        int oy = 0;
        baseLetterboxOffset(ox, oy);
        text.setOffset(static_cast<float>(ox), static_cast<float>(oy));
    }
    const float base_text_background_alpha = configuration().graphics.bases.text_background_alpha_flt;
    GFXColor const tmpbg(text.background_color);
    bool const transparent = (0 == tmpbg.a);
    if (transparent) {
        GFXColor const temp_background_color( 0, 0, 0, base_text_background_alpha );
        text.background_color = static_cast<ImU32>(temp_background_color);
    }
    if (!transparent && text.GetText().empty()) {
        float posx;
        float posy;
        float wid;
        float hei;
        text.GetPos(posy, posx);
        text.GetSize(wid, hei);

        GFXColor const tmp_color(text.background_color);
        GFXColorf(tmp_color);
        const float verts[4 * 3] = {
                posx, hei, 0.0F,
                wid, hei, 0.0F,
                wid, posy, 0.0F,
                posx, posy, 0.0F,
        };
        GFXDraw(GFXQUAD, verts, 4);
        GFXColor4f(1, 1, 1, 1);
    } else {
        vega_text::DrawTextPlane(text, text.GetText(), transparent);
    }
    text.background_color= static_cast<ImU32>(tmpbg);
}

void RunPython(const char *filnam) {
#ifdef DEBUG_RUN_PYTHON
    VS_LOG(trace, "Run python:\n");
    VS_LOG(trace, (boost::format("%1%\n") % filnam));
#endif
    if (filnam[0] != 0) {
        if (filnam[0] == '#' && filnam[1] != '\0') {
            ::Python::reseterrors();
            VegaPyRunString(filnam);
//            ::Python::reseterrors();
        } else {
            CompileRunPython(filnam);
        }
    }
}

void BaseInterface::Room::BasePython::Draw(BaseInterface *base) {
    timeleft += static_cast<float>(GetElapsedTime() / getTimeCompression());
    if (timeleft >= maxtime) {
        timeleft = 0;
        VS_LOG(debug, "Running python script...");
        RunPython(this->pythonfile.c_str());
        return;         //do not do ANYTHING with 'this' after the previous statement...
    }
}

#ifdef BASE_MAKER
void BaseInterface::Room::BasePython::EndXML(FILE *fp) {
    BaseObj::EndXML(fp);
}
#endif

void BaseInterface::Room::BasePython::Relink(const std::string &python) {
    pythonfile = python;
}

void BaseInterface::Room::BaseTalk::Draw(BaseInterface *base) {
    //FIXME: should be called from draw()
    if (hastalked) {
        return;
    }
    curtime += GetElapsedTime() / getTimeCompression();
    const double delay = configuration().graphics.text_delay_dbl;
    if ((boost::range::find(active_talks, this) == active_talks.end())
            || (curchar >= message.size() && curtime > ((delay * static_cast<double>(message.size())) + 2))) {
        curtime = 0.0;
        const auto ind = boost::range::find(base->rooms_[base->cur_room_]->objs, this);
        if (ind != base->rooms_[base->cur_room_]->objs.end()) {
            *ind = nullptr;
        }
        const auto ind2 = boost::range::find(active_talks, this);
        if (ind2 != active_talks.end()) {
            *ind2 = nullptr;
        }
        base->other_text_.SetText("");
        delete this;
        return;         //do not do ANYTHING with 'this' after the previous statement...
    }
    if (curchar < message.size()) {
        const double inbetween = configuration().graphics.text_speed_dbl;
        if (curtime > inbetween) {
            base->other_text_.SetText(message.substr(0, ++curchar));
            curtime = 0.0;
        }
    }
    hastalked = true;
}

/// Finds which link the mouse is hovering over, if any. Returns the index of that link, or -1 if none
int BaseInterface::Room::MouseOver(BaseInterface *base, float x, float y) const {
    for (size_t i = 0; i < links.size(); ++i) {
        if ((links[i] != nullptr) && (x >= links[i]->x
                    && x <= (links[i]->x + links[i]->wid)
                    && y >= links[i]->y
                    && y <= (links[i]->y + links[i]->hei))) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

static constexpr ImGuiWindowFlags window_flags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoDecoration;   // makes it transparent

BaseInterface *BaseInterface::CurrentBase = nullptr;

bool RefreshGUI() {
    bool retval = false;
    if ((_Universe->AccessCockpit() != nullptr) && (BaseInterface::CurrentBase != nullptr) &&
            (_Universe->AccessCockpit()->GetParent() == BaseInterface::CurrentBase->caller.GetUnit())) {
        if (BaseInterface::CurrentBase->CallComp) {
#ifdef NEW_GUI
            globalWindowManager().draw();
            return true;

#else
            return RefreshInterface();
#endif
        } else {
            BaseInterface::CurrentBase->Draw();
        }
        retval = true;
    }

    return retval;
}

void base_main_loop() {
    UpdateTime();
    Music::MuzakCycle();

    GFXBeginScene();
    if (created_base) {
        created_base = false;
        AUDStopAllSounds(created_music);
    }

    // ImGui Init
    ImGui_ApplyPendingFontSize();   // apply a pending font-size change before laying out
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    // End ImGui Init

    // The base screen is a letterboxed viewport (base-aspect). Size/position the
    // main window to that rect; fall back to fullscreen when no letterbox applies.
    int vx = 0;
    int vy = 0;
    int vw = 0;
    int vh = 0;
    if (base_viewport_rect(vx, vy, vw, vh)) {
        ImGui::SetNextWindowPos(ImVec2(static_cast<float>(vx), static_cast<float>(vy)), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(static_cast<float>(vw), static_cast<float>(vh)), ImGuiCond_Always);
    } else {
        ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(static_cast<float>(configuration().graphics.resolution_x),
                                       static_cast<float>(configuration().graphics.resolution_y)), ImGuiCond_Always);
    }
    ImGui::Begin("main_window", nullptr, window_flags);

    // hide the mouse cursor, we got a cooler one!
    ImGui::SetMouseCursor(ImGuiMouseCursor_None);
    
    bool const refresh_result = RefreshGUI();

    // ImGui End Frame
    ImGui::End();
    DrawConfigOverlay();  // config overlay on top (no-op unless optionsActive)
    // Rendering
    ImGui::Render();

    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_GL_SwapWindow(current_window);
    // End ImGui

    if (!refresh_result) {
        restore_main_loop();
    } else {
        GFXEndScene();
        micro_sleep(1000);
    }
    BaseComputer::dirty = false;
}

void BaseInterface::Room::Click(BaseInterface *base, float x, float y, int button, int state) {
    if (button == WS_LEFT_BUTTON) {
        int const link_num = MouseOver(base, x, y);
        if (link_num >= 0) {
            Link *link = links[link_num];
            if (link) {
                link->Click(base, x, y, button, state);
            }
        }
    } else {
#ifdef BASE_MAKER
        if (state == WS_MOUSE_UP) {
            char  input[201];
            std::string input_prompt;
            if (button == WS_RIGHT_BUTTON) {
                input_prompt = "Please create a file named stdin.txt and type\nin the sprite file that you wish to use.";
            } else if (button == WS_MIDDLE_BUTTON) {
                input_prompt =
                    "Please create a file named stdin.txt and type\nin the type of room followed by arguments for the room followed by text in quotations:\n1 ROOM# \"TEXT\"\n2 \"TEXT\"\n3 vector<MODES>.size vector<MODES> \"TEXT\"";
            } else {
                return;
            }
#ifdef _WIN32
            int ret = MessageBox( NULL, input_prompt.c_str(), "Input", MB_OKCANCEL );
#else
            // 2020-10-29 stephengtuggy: Leaving this here, since it is obviously intended for real-time user interaction when in BASE_MAKER mode
            printf( "\n%s\n", input_prompt.c_str() );
            int ret = 1;
#endif
            int index;
            int rmtyp;
            if (ret == 1) {
                if (button == WS_RIGHT_BUTTON) {
#ifdef _WIN32
                    FILE *fp = VSFileSystem::vs_open( "stdin.txt", "rt" );
#else
                    FILE *fp = stdin;
#endif
                    VSFileSystem::vs_fscanf( fp, "%200s", input );
#ifdef _WIN32
                    VSFileSystem::vs_close( fp );
#endif
                } else if (button == WS_MIDDLE_BUTTON && makingstate == 0) {
                    int   i;
#ifdef _WIN32
                    FILE *fp = VSFileSystem::vs_open( "stdin.txt", "rt" );
#else
                    FILE *fp = stdin;
#endif
                    VSFileSystem::vs_fscanf( fp, "%d", &rmtyp );
                    switch (rmtyp)
                    {
                    case 1:
                        links.push_back( new Goto( "linkind", "link" ) );
                        VSFileSystem::vs_fscanf( fp, "%d", &vega_dynamic_cast_ptr<Goto>(links.back())->index );
                        break;
                    case 2:
                        links.push_back( new Launch( "launchind", "launch" ) );
                        break;
                    case 3:
                        links.push_back( new Comp( "compind", "comp" ) );
                        VSFileSystem::vs_fscanf( fp, "%d", &index );
                        for (i = 0; i < index && ( !VSFileSystem::vs_feof( fp ) ); i++) {
                            VSFileSystem::vs_fscanf( fp, "%d", &ret );
                            vega_dynamic_cast_ptr<Comp>(links.back())->modes.push_back( static_cast<DisplayMode>(ret) );
                        }
                        break;
                    default:
#ifdef _WIN32
                        VSFileSystem::vs_close( fp );
                        MessageBox( NULL, "warning: invalid basemaker option", "Error", MB_OK );
#endif
                        // 2020-10-29 stephengtuggy: Leaving this here, since it is obviously intended for real-time user interaction when in BASE_MAKER mode
                        printf( "warning: invalid basemaker option: %d", rmtyp );
                        return;
                    }
                    VSFileSystem::vs_fscanf( fp, "%200s", input );
                    input[200] = input[199] = '\0';
                    links.back()->text = string( input );
#ifdef _WIN32
                    VSFileSystem::vs_close( fp );
#endif
                }
                if (button == WS_RIGHT_BUTTON) {
                    input[200] = input[199] = '\0';
                    const std::string input_string = input;
                    const std::string kTex = "tex";
                    objs.push_back( new BaseVSSprite( input_string, kTex ) );
                    vega_dynamic_cast_ptr<BaseVSSprite>(objs.back())->texfile = string( input );
                    vega_dynamic_cast_ptr<BaseVSSprite>(objs.back())->spr.SetPosition( x, y );
                } else if (button == WS_MIDDLE_BUTTON && makingstate == 0) {
                    links.back()->x   = x;
                    links.back()->y   = y;
                    links.back()->wid = 0;
                    links.back()->hei = 0;
                    makingstate = 1;
                } else if (button == WS_MIDDLE_BUTTON && makingstate == 1) {
                    links.back()->wid = x-links.back()->x;
                    if (links.back()->wid < 0) {
                        links.back()->wid = -links.back()->wid;
                    }
                    links.back()->hei = y-links.back()->y;
                    if (links.back()->hei < 0) {
                        links.back()->hei = -links.back()->hei;
                    }
                    makingstate = 0;
                }
            }
        }
#else
        if (state == WS_MOUSE_UP && !links.empty()) {
            size_t count = 0;
            while (count++ < links.size()) {
                Link const *cur_link = links[base->index_of_link_mouse_currently_over_++ % links.size()];
                if (cur_link) {
                    const std::pair<int,int> pair = CalculateAbsoluteXY(cur_link->x + (cur_link->wid/2), cur_link->y + (cur_link->hei/2));
                    const int x = pair.first;
                    const int y = pair.second;                    
                    winsys_warp_pointer(x, y);
                    PassiveMouseOverWin(x, y);
                    break;
                }
            }
        }
#endif
    }
}

void BaseInterface::MouseOver(const int x_before_calc, const int y_before_calc) {
    // Base-room hitboxes lay out against the base resolution (like the base text), so
    // map the logical mouse position through the base letterbox into base normalized
    // -1..1 coordinates. A mouse in the letterbox bars is not over the base.
    float x = 0.0F;
    float y = 0.0F;
    if (!mouseToBaseNormalized(x_before_calc, y_before_calc, x, y)) {
        x = 2.0F; y = 2.0F;   // far outside [-1,1] -> MouseOver finds no link
    }

    int new_link_index = rooms_[cur_room_]->MouseOver(this, x, y);
    Room::Link *new_link = nullptr;
    Room::Link *old_link = nullptr;
    if (new_link_index >= 0 && new_link_index < static_cast<int>(rooms_[cur_room_]->links.size())) {
        new_link = rooms_[cur_room_]->links[new_link_index];
    }
    if (index_of_link_mouse_over_last_ >= 0 && index_of_link_mouse_over_last_ < static_cast<int>(rooms_[cur_room_]->links.size())) {
        old_link = rooms_[cur_room_]->links[index_of_link_mouse_over_last_];
    }
    if (old_link && (index_of_link_mouse_over_last_ != new_link_index)) {
        old_link->MouseLeave(this, x, y, getMouseButtonMask());
    }
    if (new_link && (index_of_link_mouse_over_last_ != new_link_index)) {
        new_link->MouseEnter(this, x, y, getMouseButtonMask());
    }
    if (new_link) {
        new_link->MouseMove(this, x, y, getMouseButtonMask());
    }
    index_of_link_mouse_over_last_ = new_link_index;
    static constexpr float overcolor[4] = {1, .666666667, 0, 1};
    static constexpr float inactive_color[4] = {0, 1, 0, 1};
    if (new_link) {
        cur_text_.SetText(new_link->text);
    } else {
        cur_text_.SetText(rooms_[cur_room_]->deftext);
    }
    if (new_link && new_link->pythonfile != "#") {
        const GFXColor temp_link_color(overcolor[0], overcolor[1], overcolor[2], overcolor[3]);
        cur_text_.color = static_cast<ImU32>(temp_link_color);
        mouse_pointer_style_ = MOUSE_POINTER_HOVER;
    } else {
        const GFXColor temp_inactive_color(inactive_color[0], inactive_color[1], inactive_color[2], inactive_color[3]);
        cur_text_.color = static_cast<ImU32>(temp_inactive_color);
        mouse_pointer_style_ = MOUSE_POINTER_NORMAL;
    }
    const bool draw_always = configuration().graphics.bases.location_marker_draw_always;
    const double defined_distance = configuration().graphics.bases.location_marker_distance_dbl;
    if (!draw_always) {
        for (new_link_index = 0; new_link_index < static_cast<int>(rooms_[cur_room_]->links.size()); new_link_index++) {
            const float cx = (rooms_[cur_room_]->links[new_link_index]->x + (rooms_[cur_room_]->links[new_link_index]->wid / 2)); //get the x center of the location
            const float cy = (rooms_[cur_room_]->links[new_link_index]->y + (rooms_[cur_room_]->links[new_link_index]->hei / 2)); //get the y center of the location
            const double dist_cur2link = std::sqrt(std::pow((cx - x), 2) + std::pow((cy - y), 2));
            if (dist_cur2link < defined_distance) {
                rooms_[cur_room_]->links[new_link_index]->alpha = static_cast<float>(1.0 - (dist_cur2link / defined_distance));
            } else {
                rooms_[cur_room_]->links[new_link_index]->alpha = 1.0F;
            }
        }
    }
}

void BaseInterface::Click(int xint, int yint, int button, int state) {
    float nx = 0.0F;
    float ny = 0.0F;
    if (mouseToBaseNormalized(xint, yint, nx, ny)) {
        rooms_[cur_room_]->Click(this, nx, ny, button, state);
    }
}

void BaseInterface::ClickWin(int button, int state, int x, int y) {
    ModifyMouseSensitivity(x, y);
    SetSoftwareMousePosition(x, y);
    if (state == WS_MOUSE_DOWN) {
        getMouseButtonMask() |= (1 << (button - 1));
    } else if (state == WS_MOUSE_UP) {
        getMouseButtonMask() &= ~(1 << (button - 1));
    }
    if (CurrentBase) {
        if (CurrentBase->CallComp) {
#ifdef NEW_GUI
            EventManager::
#else
            UpgradingInfo::
#endif
            ProcessMouseClick(button, state, x, y);
        } else {
            CurrentBase->Click(x, y, button, state);
        }
    } else {
        NavigationSystem::mouseClick(button, state, x, y);
    }
}

void BaseInterface::PassiveMouseOverWin(int x, int y) {
    // Do NOT apply ModifyMouseSensitivity here. It doubles the mouse position
    // (a low-res workaround) and clamps at the screen edges, which corrupts
    // coordinates near the border. The click path (ClickWin) uses raw pixels,
    // and the computer path applies its own sensitivity handling in
    // EventManager. Passing raw pixels keeps hover consistent with clicks.
    SetSoftwareMousePosition(x, y);
    if (CurrentBase) {
        if (CurrentBase->CallComp) {
#ifdef NEW_GUI
            EventManager::
#else
            UpgradingInfo::
#endif
            ProcessMousePassive(x, y);
        } else {
            CurrentBase->MouseOver(x, y);
        }
    } else {
        NavigationSystem::mouseMotion(x, y);
    }
}

void BaseInterface::ActiveMouseOverWin(int x, int y) {
    // See PassiveMouseOverWin: do NOT apply ModifyMouseSensitivity here.
    SetSoftwareMousePosition(x, y);
    if (CurrentBase) {
        if (CurrentBase->CallComp) {
#ifdef NEW_GUI
            EventManager::
#else
            UpgradingInfo::
#endif
            ProcessMouseActive(x, y);
        } else {
            CurrentBase->MouseOver(x, y);
        }
    } else {
        NavigationSystem::mouseDrag(x, y);
    }
}

void BaseInterface::Key(unsigned int ch, unsigned int mod, bool release, int x, int y) const {
    if (!python_kbhandler.empty()) {
        const std::string *evtype;
        if (release) {
            static const std::string release_evtype("keyup");
            evtype = &release_evtype;
        } else {
            static const std::string press_evtype("keydown");
            evtype = &press_evtype;
        }
        BaseUtil::SetKeyEventData(*evtype, ch);
        RunPython(python_kbhandler.c_str());
    }
}

void BaseInterface::GotoLink(int linknum) {
    other_text_.SetText("");
    if (static_cast<int>(rooms_.size()) > linknum && linknum >= 0) {
        index_of_link_mouse_currently_over_ = 0;
        cur_room_ = linknum;
        cur_text_.SetText(rooms_[cur_room_]->deftext);
        mouse_pointer_style_ = MOUSE_POINTER_NORMAL;
    } else {
#ifndef BASE_MAKER
        VS_LOG_AND_FLUSH(fatal,
                (boost::format("\nWARNING: base room #%d tried to go to an invalid index: #%d") % cur_room_
                        % linknum));
        assert(0);
#else
        while (rooms_.size() <= linknum) {
            rooms_.push_back( new Room() );
            char roomnum[50];
            sprintf( roomnum, "Room #%d", linknum );
            rooms_.back()->deftext = roomnum;
        }
        GotoLink( linknum );
#endif
    }
}

BaseInterface::~BaseInterface() {
#ifdef BASE_MAKER
    FILE *fp = VSFileSystem::vs_open( "bases/NEW_BASE" BASE_EXTENSION, "wt" );
    if (fp) {
        EndXML( fp );
        VSFileSystem::vs_close( fp );
    }
#endif
    CurrentBase = nullptr;
    restore_main_loop();
    for (auto & room : rooms_) {
        delete room;
    }
}

void base_main_loop();
int shiftup(int);

static void base_keyboard_cb(unsigned int ch, unsigned int mod, bool release, int x, int y) {
    //Set modifiers
    unsigned int amods = 0;
    amods |= (mod & (WSK_MOD_LSHIFT | WSK_MOD_RSHIFT)) ? KB_MOD_SHIFT : 0;
    amods |= (mod & (WSK_MOD_LCTRL | WSK_MOD_RCTRL)) ? KB_MOD_CTRL : 0;
    amods |= (mod & (WSK_MOD_LALT | WSK_MOD_RALT)) ? KB_MOD_ALT : 0;
    setActiveModifiers(amods);
    unsigned int const shiftedch =
            ((WSK_MOD_LSHIFT == (mod & WSK_MOD_LSHIFT)) || (WSK_MOD_RSHIFT == (mod & WSK_MOD_RSHIFT))) ? shiftup(ch)
                    : ch;
    if (BaseInterface::CurrentBase && !BaseInterface::CurrentBase->CallComp) {
        //Flush buffer
        if (!base_keyboard_queue.empty()) {
            BaseInterface::ProcessKeyboardBuffer();
        }
        //Send directly to base interface handlers
        BaseInterface::CurrentBase->Key(shiftedch, amods, release, x, y);
    } else
        //Queue keystroke
    if (!release) {
        base_keyboard_queue.push_back(shiftedch);
    }
}

void BaseInterface::InitCallbacks() {
    winsys_set_keyboard_func(base_keyboard_cb);
    winsys_set_mouse_func(ClickWin);
    winsys_set_motion_func(ActiveMouseOverWin);
    winsys_set_passive_motion_func(PassiveMouseOverWin);
    CurrentBase = this;
    CallComp = false;
    const bool simulate_while_at_base = configuration().physics.simulate_while_docked;
    if (!simulate_while_at_base && _Universe->numPlayers() <= 1) {
        GFXLoop(base_main_loop);
    }
}

BaseInterface::Room::Talk::Talk(const std::string &ind, const std::string &pythonfile) : BaseInterface::Room::Link(
    ind, pythonfile), index(-1), curroom{-1} {
#ifndef BASE_MAKER
    gameMessage last;
    int i = 0;
    vector<std::string> who;
    who.emplace_back("bar");
    while (Mission::msgcenter->last(i++, last, who)) {
        std::string newmsg   = last.message;
        std::string newsound = "";
        {
            std::string::size_type const first_char = newmsg.find_first_of('[');
            std::string::size_type const last_char  = newmsg.find_first_of(']');
            if (first_char != string::npos && (first_char + 1) < newmsg.size()) {
                newsound = newmsg.substr(first_char + 1, last_char - first_char - 1);
                newmsg   = newmsg.substr(0, first_char);
            }
        }
        this->say.push_back(newmsg);
        this->soundfiles.push_back(newsound);
    }
#endif
}

double compute_light_dot(Unit *base, Unit *un) {
    StarSystem *ss = base->getStarSystem();
    double ret = -1;
    Unit *base_owner = nullptr;
    if (ss) {
        Unit *st;
        _Universe->pushActiveStarSystem(ss);
        for (un_iter ui = ss->getUnitList().createIterator(); (st = *ui) != nullptr; ++ui) {
            if (st->isPlanet()) {
                if (vega_dynamic_cast_ptr<Planet>(st)->hasLights()) {
#ifdef VS_DEBUG
                    QVector v1  = ( un->Position()-base->Position() ).Normalize();
                    QVector v2  = ( st->Position()-base->Position() ).Normalize();

                    double  dot = v1.Dot( v2 );
                    if (dot > ret) {
                        VS_LOG(debug, (boost::format("dot %1%") % dot));
                        ret = dot;
                    }
#endif
                } else {
                    un_iter ui2 = vega_dynamic_cast_ptr<Planet>(st)->satellites.createIterator();
                    for (Unit  const*ownz = nullptr; (ownz = *ui2) != nullptr; ++ui2) {
                        if (ownz == base) {
                            base_owner = st;
                        }
                    }
                }
            }
        }
        _Universe->popActiveStarSystem();
    } else {
        return 1;
    }
    if (base_owner == nullptr || base->getUnitType() == Vega_UnitType::planet) {
        return ret;
    } else {
        return compute_light_dot(base_owner, un);
    }
}

const char *compute_time_of_day(Unit *base, Unit *un) {
    if ((base == nullptr) || (un == nullptr)) {
        return "day";
    }
    float const rez = static_cast<float>(compute_light_dot(base, un));
    if (rez > .2) {
        return "day";
    }
    if (rez < -.1) {
        return "night";
    }
    return "sunset";
}

extern void ExecuteDirector();

BaseInterface::BaseInterface(const char *basefile, Unit *base, Unit *un) :
        cur_text_(vs_config->getColor("Base_Text_Color_Foreground", GFXColor(0, 1, 0, 1)),
                vs_config->getColor("Base_Text_Color_Background", GFXColor(0, 0, 0, 1))),
        other_text_(vs_config->getColor("Fixer_Text_Color_Foreground", GFXColor(1, 1, .5, 1)),
                vs_config->getColor("FixerTextColor_Background", GFXColor(0, 0, 0, 1))) {
    CurrentBase = this;
    CallComp = false;
    index_of_link_mouse_over_last_ = 0;
    enable_dj_ = true;
    created_base = true;
    mid_loop_ = false;
    terminate_scheduled_ = false;
    created_music = -1;
    caller = un;
    cur_room_ = 0;
    index_of_link_mouse_currently_over_ = 0;
    this->baseun = base;
    float x;
    float y;
    cur_text_.GetCharSize(x, y);
    cur_text_.SetCharSize(x * 2, y * 2);
    cur_text_.SetSize(1 - .01, -2);
    other_text_.GetCharSize(x, y);
    other_text_.SetCharSize(x * 2, y * 2);
    other_text_.SetSize(1 - .01, -.75);

    std::string fac = (base != nullptr) ? FactionUtil::GetFaction(base->faction) : "neutral";
    if (base && fac == "neutral") {
        fac = UniverseUtil::GetGalaxyFaction(UnitUtil::getUnitSystemFile(base));
    }
    Load(basefile, compute_time_of_day(base, un), fac.c_str());
    created_music = AUDHighestSoundPlaying();
    if (base && un) {
        vector<string> vec;
        vec.push_back(base->name);
        int const cpt = _Universe->whichPlayerStarship(un);
        if (un->IsPlayerShip()) {
            saveStringList(cpt, mission_key, vec);
        }
    }
    if (rooms_.empty()) {
        VS_LOG(error, (boost::format("ERROR: there are no rooms in basefile \"%1%%2%%3%\" ...\n")
                % basefile
                % compute_time_of_day(base, un)
                % BASE_EXTENSION));
        rooms_.push_back(new Room());
        rooms_.back()->deftext = "ERROR: No rooms specified...";
#ifndef BASE_MAKER
        rooms_.back()->objs.push_back(new Room::BaseShip(-1, 0, 0, 0, 0, -1, 0, 1, 0, QVector(0, 0, 2), "default room"));
        BaseUtil::Launch(0, "default room", -1, -1, 1, 2, "ERROR: No rooms specified... - Launch");
        BaseUtil::Comp(0, "default room", 0, -1, 1, 2, "ERROR: No rooms specified... - Computer",
                "Cargo Upgrade Info ShipDealer News Missions");
#endif
    }
    GotoLink(0);
    {
        for (unsigned int i = 0; i < 16; ++i) {
            ExecuteDirector();
        }
    }
}

//Need this for NEW_GUI.  Can't ifdef it out because it needs to link.
void InitCallbacks(void) {
    if (BaseInterface::CurrentBase) {
        BaseInterface::CurrentBase->InitCallbacks();
    }
}

void TerminateCurrentBase(void) {
    if (BaseInterface::CurrentBase) {
        BaseInterface::CurrentBase->Terminate();
        BaseInterface::CurrentBase = nullptr;
    }
}

void CurrentBaseUnitSet(Unit *un) {
    if (BaseInterface::CurrentBase) {
        BaseInterface::CurrentBase->caller.SetUnit(un);
    }
}
//end NEW_GUI.

void BaseInterface::Room::Comp::Click(BaseInterface *base, float x, float y, int button, int state) {
    if (state == WS_MOUSE_UP) {
        Link::Click(base, x, y, button, state);
        Unit *un = base->caller.GetUnit();
        Unit *baseun = base->baseun.GetUnit();
        if (un && baseun) {
            base->CallComp = true;
#ifdef NEW_GUI
            BaseComputer *bc = new BaseComputer(un, baseun, modes);
            bc->init();
            bc->run();
#else
            UpgradeCompInterface( un, baseun, modes );
#endif //NEW_GUI
        }
    }
}

void BaseInterface::Terminate() {
    if (mid_loop_) {
        terminate_scheduled_ = true;
    } else {
        Unit  const*un = caller.GetUnit();
        int const cpt = _Universe->whichPlayerStarship(un);
        if (un && cpt >= 0) {
            vector<string> vec;
            vec.push_back(string());
            saveStringList(cpt, mission_key, vec);
        }
        BaseInterface::CurrentBase = nullptr;
        restore_main_loop();
        delete this;
    }
}

extern void PlayDockingSound(int dock);

void BaseInterface::Room::Launch::Click(BaseInterface *base, float x, float y, int button, int state) {
    if (state == WS_MOUSE_UP) {
        Link::Click(base, x, y, button, state);
        const bool auto_undock_var = configuration().physics.automatic_undock;
        bool const auto_undock = auto_undock_var;
        Unit *bas = base->baseun.GetUnit();
        Unit *playa = base->caller.GetUnit();

        if ((playa && bas) && (((playa->name == "eject") || (playa->name == "ejecting") || (playa->name == "pilot")
                || (playa->name == "Pilot") || (playa->name == "Eject")) && (bas->faction == playa->faction))) {
            playa->name = "return_to_cockpit";
        }

        if ((playa && bas) && (auto_undock || (playa->name == "return_to_cockpit"))) {
            playa->UnDock(bas);
            CommunicationMessage c(bas, playa, nullptr, 0);
            c.SetCurrentState(c.fsm->GetUnDockNode(), nullptr, 0);
            if (playa->getAIState()) {
                playa->getAIState()->Communicate(c);
            }
            PlayDockingSound(5);
            if (playa->name == "return_to_cockpit") {
                if (playa->faction == bas->faction) {
                    playa->owner = bas;
                }
            }
        }
        base->Terminate();
    }
}

float aynrand(const float min, const float max) {
    return base_interface_random.RandomFloatInRange(min, max);
}

QVector randyVector(const float min, const float max) {
    return QVector(aynrand(min, max),
            aynrand(min, max),
            aynrand(min, max));
}

void BaseInterface::Room::Eject::Click(BaseInterface *base, float x, float y, int button, int state) {
    if (state == WS_MOUSE_UP) {
        Link::Click(base, x, y, button, state);
        Unit *bas = base->baseun.GetUnit();
        Unit *playa = base->caller.GetUnit();
        if (playa && bas) {
            if (playa->name == "return_to_cockpit") {
                playa->name = "ejecting";
                Vector tmpvel = bas->Velocity * -1;
                if (tmpvel.MagnitudeSquared() < .00001) {
                    tmpvel = randyVector(-(bas->rSize()), bas->rSize()).Cast();
                    if (tmpvel.MagnitudeSquared() < .00001) {
                        tmpvel = Vector(1, 1, 1);
                    }
                }
                tmpvel.Normalize();
                playa->SetPosAndCumPos(bas->Position() + tmpvel * 1.5 * bas->rSize()
                        + randyVector(-.5 * bas->rSize(), .5 * bas->rSize()));
                playa->SetAngularVelocity(bas->AngularVelocity);
                playa->SetOwner(bas);
                const float velmul = configuration().physics.eject_cargo_speed_flt;
                playa->SetVelocity(bas->Velocity * velmul + randyVector(-.25, .25).Cast());
            }
            playa->UnDock(bas);
            CommunicationMessage c(bas, playa, nullptr, 0);
            c.SetCurrentState(c.fsm->GetUnDockNode(), nullptr, 0);
            if (playa->getAIState()) {
                playa->getAIState()->Communicate(c);
            }
            PlayDockingSound(5);
            playa->EjectCargo(static_cast<unsigned int>(-1));
            if ((playa->name == "return_to_cockpit") || (playa->name == "ejecting") || (playa->name == "eject")
                    || (playa->name == "Eject") || (playa->name == "Pilot") || (playa->name == "pilot")) {
                playa->Kill();
            }
        }
        base->Terminate();
    }
}

void BaseInterface::Room::Goto::Click(BaseInterface *base, float x, float y, int button, int state) {
    if (state == WS_MOUSE_UP) {
        Link::Click(base, x, y, button, state);
        base->GotoLink(index);
    }
}

void BaseInterface::Room::Talk::Click(BaseInterface *base, float x, float y, int button, int state) {
    if (state == WS_MOUSE_UP) {
        Link::Click(base, x, y, button, state);
        if (index >= 0) {
            delete base->rooms_[curroom]->objs[index];
            base->rooms_[curroom]->objs[index] = nullptr;
            index = -1;
            base->other_text_.SetText("");
        } else if (!say.empty()) {
            curroom = base->cur_room_;
            const size_t sayindex = VegaRandom::Instance().RandomSizeTLessThan(say.size());
            base->rooms_[curroom]->objs.push_back(new Room::BaseTalk(say[sayindex], "currentmsg", true));
            if (!soundfiles[sayindex].empty()) {
                int sound = AUDCreateSoundWAV(soundfiles[sayindex], false);
                if (sound == -1) {
                    VS_LOG(error, (boost::format("\nCan't find the sound file %1%\n") % soundfiles[sayindex].c_str()));
                } else {
                    AUDStartPlaying(sound);
                    AUDDeleteSound(sound);                     //won't actually toast it until it stops
                }
            }
        } else {
            VS_LOG_AND_FLUSH(fatal, "\nThere are no things to say...\n");
            assert(0);
        }
    }
}

void BaseInterface::Room::Link::Click(BaseInterface *base, float x, float y, int button, int state) {
    unsigned int const button_mask = getMouseButtonMask();
    if ((state == WS_MOUSE_UP) && ((eventMask & UpEvent) != 0U)) {
        static std::string const evtype("up");
        BaseUtil::SetMouseEventData(evtype, x, y, button_mask);
        RunPython(this->pythonfile.c_str());
    }

    // For now, the same. Eventually, we'll want click & double-click
    if ((state == WS_MOUSE_UP) && ((eventMask & ClickEvent) != 0U)) {
        static std::string const evtype("click");
        BaseUtil::SetMouseEventData(evtype, x, y, button_mask);
        RunPython(this->pythonfile.c_str());
    }

    if ((state == WS_MOUSE_DOWN) && ((eventMask & DownEvent) != 0U)) {
        static std::string const evtype("down");
        BaseUtil::SetMouseEventData(evtype, x, y, button_mask);
        RunPython(this->pythonfile.c_str());
    }
}

void BaseInterface::Room::Link::MouseMove(::BaseInterface *base, float x, float y, const int button_mask) {
    //Compiling Python code each mouse movement == Bad idea!!!
    //If this support is needed we will need to use Python-C++ inheritance.
    //Like the Execute() method of AI and Mission classes.
    //Even better idea: Rewrite the entire BaseInterface python interface.
    if ((eventMask & MoveEvent) != 0U) {
        static std::string const evtype("move");
        BaseUtil::SetMouseEventData(evtype, x, y, button_mask);
        RunPython(this->pythonfile.c_str());
    }
}

void BaseInterface::Room::Link::MouseEnter(::BaseInterface *base, float x, float y, const int button_mask) {
    if ((eventMask & EnterEvent) != 0U) {
        static std::string const evtype("enter");
        BaseUtil::SetMouseEventData(evtype, x, y, button_mask);
        RunPython(this->pythonfile.c_str());
    }
}

void BaseInterface::Room::Link::MouseLeave(::BaseInterface *base, float x, float y, const int button_mask) {
    if ((eventMask & LeaveEvent) != 0U) {
        static std::string const evtype("leave");
        BaseUtil::SetMouseEventData(evtype, x, y, button_mask);
        RunPython(this->pythonfile.c_str());
    }
    clickbtn = -1;
}

void BaseInterface::Room::Link::Relink(const std::string &pfile) {
    pythonfile = pfile;
}

struct BaseColor {
    unsigned char r, g, b, a;
};

static void AnimationDraw() {
#ifdef RENDER_FROM_TEXTURE
    static StreamTexture T( 512, 256, NEAREST, NULL );
    BaseColor( *data )[512] = reinterpret_cast< BaseColor(*)[512] > ( T.Map() );
    bool counter = false;
    for (int i = 0; i < 256; ++i)
        for (int j = 0; j < 512; ++j) {
            data[i][j].r = VegaRandom::Instance().RandomUChar();
            data[i][j].g = VegaRandom::Instance().RandomUChar();
            data[i][j].b = VegaRandom::Instance().RandomUChar();
            data[i][j].a = VegaRandom::Instance().RandomUChar();
        }
    T.UnMap();
    T.MakeActive();
    GFXTextureEnv( 0, GFXREPLACETEXTURE );
    GFXEnable( TEXTURE0 );
    GFXDisable( TEXTURE1 );
    GFXDisable( CULLFACE );
    const float verts[4 * (3 + 2)] = {
        -1, -1, 0, 0, 0,
         1, -1, 0, 1, 0,
         1,  1, 0, 1, 1,
        -1,  1, 0, 0, 1,
    };
    GFXDraw( GFXQUAD, verts, 4, 3, 0, 2 );
#endif
}

void BaseInterface::Draw() {
    // Some operations cannot be performed in the middle of a Draw() loop
    mid_loop_ = true;

    GFXColor(0, 0, 0, 0);
    SetupViewport();
    StartGUIFrame();
    if (GetElapsedTime() < 1) {
        AnimatedTexture::UpdateAllFrame();
    }
    Room::BaseTalk::hastalked = false;
    rooms_[cur_room_]->Draw(this);
    AnimationDraw();

    // Base room text lays out against the base resolution, matching the base art,
    // and is offset by the letterbox window position so it lands inside the window.
    const float base_max_w = static_cast<float>(configuration().graphics.bases.max_width);
    const float base_max_h = static_cast<float>(configuration().graphics.bases.max_height);
    if (base_max_w > 0.0F && base_max_h > 0.0F) {
        int lb_ox = 0;
        int lb_oy = 0;
        baseLetterboxOffset(lb_ox, lb_oy);
        cur_text_.setResolution(base_max_w, base_max_h);
        cur_text_.setOffset(static_cast<float>(lb_ox), static_cast<float>(lb_oy));
        other_text_.setResolution(base_max_w, base_max_h);
        other_text_.setOffset(static_cast<float>(lb_ox), static_cast<float>(lb_oy));
    }

    glViewport(0, 0, native_resolution_x, native_resolution_y);
    const float base_text_background_alpha = configuration().graphics.bases.text_background_alpha_flt;

    // The plane's char size is only set once, when the base is created, and nothing recomputes it
    // in the ImGui path -- so reading it here gives a stale value and the text lands well up the
    // screen. Work the line height out from the font the text is drawn at instead, and sit the
    // mirrored label one and a half lines above the bottom of the base window.
    const float base_height = std::max(1.0F, base_max_h);
    const float line_height = 1.5F * configuration().graphics.font_point_flt / (0.5F * base_height);
    cur_text_.SetPos(-.99, -1 + line_height);

    if (cur_text_.GetText().find("XXX") != 0) {
        GFXColor const tmpbg(cur_text_.background_color);
        bool const transparent = (0 == tmpbg.a);
        if (transparent) {
            GFXColor const temp_background_color( 0, 0, 0, base_text_background_alpha );
            cur_text_.background_color = static_cast<ImU32>(temp_background_color);
        }
        vega_text::DrawTextPlane(cur_text_, cur_text_.GetText(), transparent);
        cur_text_.background_color = static_cast<ImU32>(tmpbg);
    }
    other_text_.SetPos(-.99, 1);

    if (!other_text_.GetText().empty()) {
        GFXColor const tmpbg(other_text_.background_color);
        bool const transparent = (0 == tmpbg.a);
        if (transparent) {
            GFXColor const temp_background_color( 0, 0, 0, base_text_background_alpha );
            other_text_.background_color = static_cast<ImU32>(temp_background_color);
        }
        vega_text::DrawTextPlane(other_text_, other_text_.GetText(), transparent);
        other_text_.background_color= static_cast<ImU32>(tmpbg);
    }
    SetupViewport();
    EndGUIFrame(mouse_pointer_style_);

    glViewport(0, 0, native_resolution_x, native_resolution_y);

    Unit *un = caller.GetUnit();
    Unit  const*base = baseun.GetUnit();
    if (un && (!base)) {
        VS_LOG(error, "Error: Base NULL");
        Mission::msgcenter->add("game", "all", "[Computer] Docking unit destroyed. Emergency launch initiated.");
        for (size_t i = 0; i < un->pImage->dockedunits.size(); i++) {
            if (un->pImage->dockedunits[i]->uc.GetUnit() == base) {
                un->FreeDockingPort(i);
            }
        }
        Terminate();
    }

    //Commit audio scene status to renderer
    if (g_game.sound_enabled) {
        Audio::SceneManager::getSingleton()->commit();
    }

    // Some operations cannot be performed in the middle of a Draw() loop
    // If any of them are scheduled for deferred execution, do so now
    mid_loop_ = false;
    if (terminate_scheduled_) {
        Terminate();
    }
}

void BaseInterface::ProcessKeyboardBuffer() {
    if (CurrentBase && (!CurrentBase->CallComp)) {
        for (unsigned int  const& it : base_keyboard_queue) {
            CurrentBase->Key(it, 0, false, 0, 0);
            CurrentBase->Key(it, 0, true, 0, 0);
        }
        base_keyboard_queue.clear();
    }
}

void BaseInterface::setDJEnabled(const bool enabled) {
    enable_dj_ = enabled;
}
