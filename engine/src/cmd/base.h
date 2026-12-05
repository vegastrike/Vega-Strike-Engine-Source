/*
 * base.h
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
#ifndef VEGA_STRIKE_ENGINE_CMD_BASE_H
#define VEGA_STRIKE_ENGINE_CMD_BASE_H

#include <vector>
#include <string>
#include "cmd/basecomputer.h"
#include "gfx/hud.h"
#include "gfx/sprite.h"
#include <cstdio>
#include "gui/glut_support.h"

#include "audio/Types.h"
#include "audio/Source.h"

// #define BASE_MAKER
// #define BASE_XML //in case you want to write out XML instead...

#define BASE_EXTENSION ".py"

void RunPython(const char *filnam);

class BaseInterface {
    int index_of_link_mouse_currently_over_;
    int index_of_link_mouse_over_last_;
    MousePointerStyle mouse_pointer_style_{MOUSE_POINTER_NORMAL};
    bool enable_dj_;
    bool terminate_scheduled_;
    bool mid_loop_;
    TextPlane cur_text_;
public:
    class Room {
    public:
        class Link {
        public:
            enum {
                ClickEvent = (1U << 0U),
                DownEvent  = (1U << 1U),
                UpEvent    = (1U << 2U),
                MoveEvent  = (1U << 3U),
                EnterEvent = (1U << 4U),
                LeaveEvent = (1U << 5U),
            };

            std::string       pythonfile;
            float             x{0};
            float             y{0};
            float             wid{0};
            float             hei{0};
            float             alpha{1.0F};
            std::string       text;
            const std::string index;
            unsigned int      eventMask{ClickEvent};
            int               clickbtn{-1};

            virtual void Click(::BaseInterface *base, float x, float y, int button, int state);
            virtual void MouseMove(::BaseInterface *base, float x, float y, int button_mask);
            virtual void MouseEnter(::BaseInterface *base, float x, float y, int button_mask);
            virtual void MouseLeave(::BaseInterface *base, float x, float y, int button_mask);

            void setEventMask(unsigned int mask) {
                eventMask = mask;
            }

            explicit Link(const std::string &ind, const std::string &pfile)
                : pythonfile(pfile), index(ind) {
            }

            virtual ~Link() {
            }

#ifdef BASE_MAKER
            virtual void EndXML( FILE *fp );
#endif
            virtual void Relink(const std::string &pfile);
        };
        class Goto : public Link {
        public:
            int index{0};

            void Click(::BaseInterface *base, float x, float y, int button, int state) override;

            ~Goto() override = default;

            explicit Goto(const std::string &ind, const std::string &pythonfile) : Link(ind, pythonfile) {
            }

#ifdef BASE_MAKER
            void EndXML( FILE *fp ) override;
#endif
        };
        class Comp : public Link {
        public:
            vector<DisplayMode> modes;

            void Click(::BaseInterface *base, float x, float y, int button, int state) override;

            ~Comp() override = default;

            explicit Comp(const std::string &ind, const std::string &pythonfile) : Link(ind, pythonfile) {
            }

#ifdef BASE_MAKER
            void EndXML( FILE *fp ) override;
#endif
        };
        class Launch : public Link {
        public:
            void Click(::BaseInterface *base, float x, float y, int button, int state) override;

            ~Launch() override = default;

            explicit Launch(const std::string &ind, const std::string &pythonfile) : Link(ind, pythonfile) {
            }

#ifdef BASE_MAKER
            void EndXML( FILE *fp ) override;
#endif
        };
        class Eject : public Link {
        public:
            void Click(::BaseInterface *base, float x, float y, int button, int state) override;

            ~Eject() override = default;

            explicit Eject(const std::string &ind, const std::string &pythonfile) : Link(ind, pythonfile) {
            }

#ifdef BASE_MAKER
            void EndXML( FILE *fp ) override;
#endif
        };
        class Talk : public Link {
        public:
            //At the moment, the BaseInterface::Room::Talk class is unused... but I may find a use for it later...
            std::vector<std::string> say;
            std::vector<std::string> soundfiles;
            int index;
            int curroom;
            void Click(::BaseInterface *base, float x, float y, int button, int state) override;
            explicit Talk(const std::string &ind, const std::string &pythonfile);

            ~Talk() override {
            }

#ifdef BASE_MAKER
            void EndXML( FILE *fp ) override;
#endif
        };
        class Python : public Link {
        public:
            Python(const std::string &ind, const std::string &pythonfile) : Link(ind, pythonfile) {
            }

            ~Python() override {
            }

#ifdef BASE_MAKER
            void EndXML( FILE *fp ) override;
#endif
        };
        class BaseObj {
        public:
            const std::string index;
            virtual void Draw(::BaseInterface *base);
#ifdef BASE_MAKER
            virtual void EndXML( FILE *fp );
#endif

            virtual ~BaseObj() = default;

            explicit BaseObj(const std::string &ind) : index(ind) {
            }
        };
        class BasePython : public BaseObj {
        public:
            std::string pythonfile;
            float timeleft{0.0F};
            float maxtime;

            void Draw(::BaseInterface *base) override;
#ifdef BASE_MAKER
            void EndXML( FILE *fp ) override;
#endif

            ~BasePython() override = default;

            BasePython(const std::string &ind, const std::string &python, float time)
                    : BaseObj(ind), pythonfile(python), maxtime(time) {
            }

            virtual void Relink(const std::string &python);
        };
        class BaseText : public BaseObj {
        public:
            TextPlane text;

            void Draw(::BaseInterface *base) override;
#ifdef BASE_MAKER
            void EndXML( FILE *fp ) override;
#endif

            ~BaseText() override = default;

            BaseText(const std::string &texts,
                    float posx,
                    float posy,
                    float wid,
                    float hei,
                    float charsizemult,
                    GFXColor backcol,
                    GFXColor forecol,
                    const std::string &ind) : BaseObj(ind), text(forecol, backcol) {
                text.SetPos(posx, posy);
                text.SetSize(wid, hei);
                float cx = 0;
                float cy = 0;
                text.GetCharSize(cx, cy);
                cx *= charsizemult;
                cy *= charsizemult;
                text.SetCharSize(cx, cy);
                text.SetText(texts);
            }

            void SetText(const std::string &newtext) {
                text.SetText(newtext);
            }

            void SetPos(float posx, float posy) {
                text.SetPos(posx, posy);
            }

            void SetSize(float wid, float hei) {
                text.SetSize(wid, hei);
            }
        };
        class BaseShip : public BaseObj {
        public:
            void Draw(::BaseInterface *base) override;
            Matrix mat;

            ~BaseShip() override {
            }

#ifdef BASE_MAKER
            void EndXML( FILE *fp ) override;
#endif

            explicit BaseShip(const std::string &ind) : BaseObj(ind) {
            }

            BaseShip(float r0,
                    float r1,
                    float r2,
                    float r3,
                    float r4,
                    float r5,
                    float r6,
                    float r7,
                    float r8,
                    QVector pos,
                    const std::string &ind) :
                    BaseObj(ind), mat(r0, r1, r2, r3, r4, r5, r6, r7, r8, QVector(pos.i / 2, pos.j / 2, pos.k)) {
            }
        };
        class BaseVSSprite : public BaseObj {
        public:
            void Draw(::BaseInterface *base) override;
            VSSprite spr;
            SharedPtr<Audio::Source> soundsource;
            std::string soundscene;

#ifdef BASE_MAKER
            std::string  texfile;

            void EndXML( FILE *fp ) override;
#endif
            ~BaseVSSprite() override;
            BaseVSSprite(const std::string &spritefile, const std::string &ind);
            void SetSprite(const std::string &spritefile);

            void SetPos(float posx, float posy) {
                spr.SetPosition(posx, posy);
            }

            void SetSize(float wid, float hei) {
                spr.SetSize(wid, hei);
            }

            void SetTime(float t) {
                spr.SetTime(t);
            }

            bool isPlaying() const;

        protected:
            BaseVSSprite(const std::string &ind, const VSSprite &sprite) : BaseObj(ind), spr(sprite) {
            }
        };

        class BaseVSMovie : public BaseVSSprite {
            std::string callback;
            bool playing;
            bool hidePointer{};
            double hidePointerTime{};

        public:
            ~BaseVSMovie() override = default;

            BaseVSMovie(const std::string &moviefile, const std::string &ind);
            void SetMovie(const std::string &moviefile);

            float GetTime() const;
            void SetTime(float t);

            bool GetHidePointer() const {
                return hidePointer;
            };
            void SetHidePointer(bool hide);

            const std::string &getCallback() const {
                return callback;
            }

            void setCallback(const std::string &callback) {
                this->callback = callback;
            }

            void Draw(::BaseInterface *base) override;
        };

        class BaseTalk : public BaseObj {
        public:
            static bool hastalked;

            void Draw(::BaseInterface *base) override;
//Talk * caller;
            unsigned int curchar;
            double curtime;

            ~BaseTalk() override = default;

            std::string message;
            BaseTalk(const std::string &msg, const std::string &ind, bool only_one_talk);
#ifdef BASE_MAKER
            void EndXML( FILE *fp ) override {}
#endif
        };
        std::string soundfile;
        std::string deftext;
        std::vector<Link *> links;
        std::vector<BaseObj *> objs;
#ifdef BASE_MAKER
        void EndXML( FILE *fp ) const;
#endif
        void Draw(::BaseInterface *base) const;
        void Click(::BaseInterface *base, float x, float y, int button, int state);
        int MouseOver(::BaseInterface *base, float x, float y) const;
        Room();
        ~Room();
    };
    friend class Room;
    friend class Room::BaseTalk;
private:
    int cur_room_;
    std::vector<Room *> rooms_;
    TextPlane other_text_;
public:
    static BaseInterface *current_base_;
    bool CallComp;
    UnitContainer caller;
    UnitContainer baseun;

    std::string python_kbhandler;

public:
    int CurRoom() const {
        return cur_room_;
    }

    std::vector<Room *> &Rooms() {
        return rooms_;
    }

    static BaseInterface *CurrentBase() {
        return current_base_;
    }

#ifdef BASE_MAKER
    void EndXML( FILE *fp ) const;
#endif
    void Terminate();
    void GotoLink(int linknum);
    void InitCallbacks();
    void CallCommonLinks(const std::string &name, const std::string &value);
    void Load(const char *filename, const char *time_of_day, const char *faction);
    static void ClickWin(int x, int y, int button, int state);
    void Click(int x, int y, int button, int state);
    void Key(unsigned int ch, unsigned int mod, bool release, int x, int y) const;
    static void PassiveMouseOverWin(int x, int y);
    static void ActiveMouseOverWin(int x, int y);
    static void ProcessKeyboardBuffer();
    void MouseOver(int x, int y);
    BaseInterface(const char *basefile, Unit *base, Unit *un);
    ~BaseInterface();
    void Draw();

    void setDJEnabled(bool enabled);

    bool isDJEnabled() const {
        return enable_dj_;
    }
};

#endif //VEGA_STRIKE_ENGINE_CMD_BASE_H
