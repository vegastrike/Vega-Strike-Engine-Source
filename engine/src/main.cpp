/*
 * main.cpp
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
#include <boost/program_options.hpp>
#include "audio/test.h"
#if defined (HAVE_SDL)
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#endif
#include "cmd/role_bitmask.h"
#if defined (WITH_MACOSX_BUNDLE)
#include <sys/param.h>
#endif
#ifdef _WIN32
#include <direct.h>
#endif
#include <memory>
#include <mutex>
#include "src/gfxlib.h"
#include "src/in_kb.h"
#include "root_generic/lin_time.h"
#include "src/main_loop.h"
#include "src/config_xml.h"
#include "cmd/script/mission.h"
#include "src/audiolib.h"
#include "vegadisk/vsfilesystem.h"
#include "root_generic/vs_globals.h"
#include "gfx/animation.h"
#include "gfx/cockpit.h"
#include "src/python/init.h"
#include "vegadisk/savegame.h"
#include "src/force_feedback.h"
#include "gfx/hud.h"
#include "gldrv/winsys.h"
#include "src/universe_util.h"
#include "src/universe.h"
#include "src/save_util.h"
#include "cmd/music.h"
#include "audio/SceneManager.h"
#include "audio/renderers/OpenAL/BorrowedOpenALRenderer.h"
#include "configuration/configuration.h"
#include "components/player_ship.h"
#include <time.h>
#if !defined(_WIN32) && !defined (__HAIKU__)
#include <signal.h>
#endif

#if defined (_MSC_VER) && defined (_DEBUG)
#include <crtdbg.h>
#endif

#if defined (CG_SUPPORT)
#include "src/cg_global.h"
#endif

#include "src/vs_logging.h"
#include "root_generic/options.h"
#include "version.h"
#include "src/vs_exit.h"

#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include "libraries/gui/gui.h"
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_opengl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"

/*
 * Globals
 */
Universe *_Universe;
std::unique_ptr<TextPlane> bs_tp = nullptr;
char SERVER = 0;

//false if command line option --net is given to start without network
static bool ignore_network = true;
// legacy_data_dir_mode determines whether the application should require the data directory to be specified on the command-line or not
// true - no parameter required, application should start regardless of where it's called from
// false - parameter required, application should only start if specified
// NOTE: This is tied to the executable name. `vegastrike` -> true; `vegastrike-engine` -> false
bool legacy_data_dir_mode;

void EnableNetwork(bool use_network) {
    ignore_network = !use_network;
}

/*
 * Function definitions
 */

void SetupGameData() {
    //pass in config file l8r??
    g_game.audio_frequency_mode = 4;     //22050/16
    g_game.sound_enabled = 1;
    g_game.use_textures = 1;
    g_game.use_ship_textures = 0;
    g_game.use_planet_textures = 0;
    g_game.use_sprites = 1;
    g_game.use_animations = 1;
    g_game.use_videos = 1;
    g_game.use_logos = 1;
    g_game.sound_volume = 1;
    g_game.music_volume = 1;
    g_game.warning_level = 20;
    g_game.capture_mouse = GFXFALSE;
    g_game.MouseSensitivityX = 2;
    g_game.MouseSensitivityY = 4;
}

VegaConfig *CreateVegaConfig(const char *file) {
    return new GameVegaConfig(file);
}

std::pair<std::string, std::string> ParseCommandLine(int argc, char **CmdLine);
/**
 * Returns an exit code >= 0 if the game is supposed to exit right away
 * Returns an exit code < 0 if the game can continue loading.
 */
int ReadCommandLineOptions(int argc, char **argv);

void CloseRenderer() {
    VS_LOG(info, "Shutting down renderer...");
    Audio::SceneManager::getSingleton()->setRenderer(SharedPtr<Audio::Renderer>());
}

static Animation *splash_screen = nullptr;
static bool bootstrap_my_star_system_loading = true;

extern void InitUnitTables();
extern void CleanupUnitTables();
bool is_vista = false;

static std::once_flag game_cleanup_flag;

static void DoGameCleanup(const bool should_be_clean_exit) {
    if (should_be_clean_exit) {
        // Output this message both to the console and to the logs
        std::cout << "Thank you for playing!" << std::endl;
        VS_LOG(info, "Thank you for playing!");
    }
    CloseRenderer();
    VegaStrikeLogging::VegaStrikeLogger::instance().FlushLogsProgramExiting();
    if (should_be_clean_exit && _Universe != nullptr) {
        _Universe->WriteSaveGame(true);
    }
    for (size_t i = 0; i < active_missions.size(); ++i) {
        if (active_missions[i] != nullptr) {
            active_missions[i]->DirectorEnd();
        }
    }
    STATIC_VARS_DESTROYED = true;

#ifdef _WIN32
#if defined (_MSC_VER) && defined (_DEBUG)
    if (should_be_clean_exit && !cleanexit) {
        _RPT0( _CRT_ERROR, "WARNING: Vega Strike exit not clean\n" );
    }
    // return;
#endif
#else
    if (should_be_clean_exit) {
        while (!cleanexit) {
            usleep(10000);
        }
    }
#endif

#ifdef CG_SUPPORT
    if (cloak_cg->vertexProgram) {
        cgDestroyProgram(cloak_cg->vertexProgram);
    }
    if (cloak_cg->shaderContext) {
        cgDestroyContext(cloak_cg->shaderContext);
    }
#endif

    Music::CleanupMuzak();
    AUDDestroy();

    // // Clear cached PyObject pointers before Py_Finalize() to prevent the
    // // global compiled_python hashtable from holding dangling pointers that
    // // corrupt Python's GC during static destruction after exit.
    // // Decrement reference counts for all cached PyCodeObjects first.
    // for (auto &pair : compiled_python) {
    //     Py_XDECREF(pair.second);
    // }
    // compiled_python.clear();
    //
    // Don't call this explicitly -- leads to segfaults on exit
    // if (Py_IsInitialized()) {
    //     Py_Finalize();
    // }
    if (splash_screen != nullptr) {
        delete splash_screen;
        splash_screen = nullptr;
    }
    if (forcefeedback != nullptr) {
        delete forcefeedback;
        forcefeedback = nullptr;
    }

    delete _Universe;
    CleanupUnitTables();
    // Just to be sure -- stephengtuggy 2020-07-27
    VegaStrikeLogging::VegaStrikeLogger::instance().FlushLogsProgramExiting();

    winsys_shutdown();
}

// FIXME: Code should throw exception instead of calling winsys_exit            // Should it really? - stephengtuggy 2020-10-25
void VSExit(const int code) {
    const bool should_be_clean_exit = code == 0;
    cleanup(should_be_clean_exit);
    winsys_exit(code);
}

void cleanup(const bool should_be_clean_exit) {
    std::call_once(game_cleanup_flag, DoGameCleanup, should_be_clean_exit);
}

LeakVector<Mission *> active_missions;

void BootstrapMainLoop();
void BootstrapFirstLoop();
#if defined (WITH_MACOSX_BUNDLE)
//WTF! this causes windowed creation to fail... please justify yourself ;-)  #undef main
#endif

void NothingHappens(unsigned int, unsigned int, bool, int, int) {
}

void InitSceneManager() {
    VS_LOG(info, "Creating scene manager...");
    Audio::SceneManager *sm = Audio::SceneManager::getSingleton();

    if (Audio::SceneManager::getSingleton() == nullptr) {
        throw Audio::Exception("Singleton null after SceneManager instantiation");
    }

    sm->setMaxSources(g_game.max_sound_sources);
}

void InitAlRenderer() {
    VS_LOG(info, "  Initializing renderer...");
    Audio::SceneManager *sm = Audio::SceneManager::getSingleton();

    if (g_game.sound_enabled) {
        SharedPtr<Audio::Renderer> renderer(new Audio::BorrowedOpenALRenderer);
        renderer->setMeterDistance(1.0);
        renderer->setDopplerFactor(0.0);

        sm->setRenderer(renderer);
    }
}

void InitScenes() {
    Audio::SceneManager *sm = Audio::SceneManager::getSingleton();

    sm->createScene("video");
    sm->createScene("music");
    sm->createScene("cockpit");
    sm->createScene("base");
    sm->createScene("space");

    sm->setSceneActive("video", true);
}

// ReSharper disable once CppInconsistentNaming
Unit *TheTopLevelUnit;

constexpr char kVersionMessage[] =
        // (BenjamenMeyer) this will be `major.minor.patch+githash` once all is said and done
        "Vega Strike Engine Version " VEGASTRIKE_VERSION_STR "\n"
        "\n";

static std::string kVersionMessageNoNewlines = "Vega Strike Engine Version " VEGASTRIKE_VERSION_STR;

int main(int argc, char *argv[]) {
    // Change to program directory if not already
    // std::string program_as_called();
    const boost::filesystem::path program_path(argv[0]);
    // const boost::filesystem::path canonical_program_path = boost::filesystem::canonical(program_path);

    // set standard C locale (avoids side effects when the default locale is different)
    std::locale::global(GetGlobalLocale());

    const boost::filesystem::path program_name{program_path.filename()};  //canonical_program_path.filename();
    const boost::filesystem::path program_directory_path{program_path.parent_path()};

    VSFileSystem::programdir = program_directory_path.generic_string();

    // This will be set later
    boost::filesystem::path home_subdir_path{};

    // when the program name is `vegastrike-engine` then enforce that the data directory must be specified
    // if the program name is `vegastrike` then enable legacy mode where the current path is assumed.
    legacy_data_dir_mode = (program_name == "vegastrike") || (program_name == "vegastrike.exe");
    std::cerr << "Legacy Mode: " << (legacy_data_dir_mode ? "TRUE" : "FALSE") << std::endl;

    if (legacy_data_dir_mode) {
        VSFileSystem::datadir = boost::filesystem::current_path().generic_string();
        std::cerr << "Saving current directory (" << VSFileSystem::datadir << ") as DATA_DIR" << std::endl;
    }

    if (!program_directory_path.empty())                  // Changing to an empty path does bad things
    {
        boost::filesystem::current_path(program_directory_path);
    }

    config_file = "";
    {
        char pwd[8192] = "";
        if (nullptr != getcwd(pwd, 8191)) {
            pwd[8191] = '\0';
            VS_LOG(info, (boost::format(" In path %1%") % pwd));
        } else {
            VS_LOG(info, " In path <<path too long>>");
        }
    }
#ifdef _WIN32
    OSVERSIONINFO osvi;
    ZeroMemory( &osvi, sizeof (OSVERSIONINFO) );
    osvi.dwOSVersionInfoSize = sizeof (OSVERSIONINFO);

    GetVersionEx( &osvi );
    is_vista = (osvi.dwMajorVersion == 6);
    VS_LOG(info, (boost::format("Windows version %1% %2%") % osvi.dwMajorVersion % osvi.dwMinorVersion));
#endif
    /* Print copyright notice */
    printf("Vega Strike "  " \n"
           "See http://www.gnu.org/copyleft/gpl.html for license details.\n\n");
    /* Seed the random number generator */
    if (benchmark < 0.0) {
        srand(time(nullptr));
    } else {
        //in benchmark mode, always use the same seed
        srand(171070);
    }

    // Initial mission name. Can be loaded from command line arguments.
    // Usually loaded from config.json
    std::string mission_name;

    SetupGameData();  // TODO: Combine with vega_config::config settings object
    {
        std::pair<std::string, std::string> pair = ParseCommandLine(argc, argv);
        std::string subdir = pair.first;
        mission_name = pair.second;

        VS_LOG(info, (boost::format("GOT SUBDIR ARG = %1%") % subdir));
        if (config_file.empty()) {
            // The engine reads the merged JSON config (config.json in the
            // assets); vegastrike.config is no longer parsed.
            config_file = "config.json";
        }
        //Specify the config file and the possible mod subdir to play
        VSFileSystem::InitPaths(config_file, subdir);
        // home_subdir_path = boost::filesystem::canonical(boost::filesystem::path(subdir));
    }

    // If no debug argument is supplied, set to what the config file has.
    if (g_game.vsdebug == '0') {
        g_game.vsdebug = configuration().logging.vsdebug;
    }

    // Ugly hack until we can find a way to redo all the directory initialization stuff properly.
    // Use the subdirectory "logs" under the Vega Strike home directory. Make sure we don't duplicate the ".vegastrike/" or ".pu/", etc. part.
    const boost::filesystem::path home_path{boost::filesystem::absolute(VSFileSystem::homedir)};
    if (home_path.generic_string().find(VSFileSystem::HOMESUBDIR) == std::string::npos) {
        const boost::filesystem::path home_subdir(VSFileSystem::HOMESUBDIR);
        home_subdir_path = boost::filesystem::absolute(home_subdir, home_path);
    } else {
        home_subdir_path = home_path;
    }

    VegaStrikeLogging::VegaStrikeLogger::instance().InitLoggingPart2(g_game.vsdebug, home_subdir_path);

    VS_LOG(important_info, kVersionMessageNoNewlines);

    // can use the vegastrike config variable to read in the default mission
    if (configuration().network.force_client_connect) {
        ignore_network = false;
    }

    // Override config with command line argument
    if (!mission_name.empty()) {
        (configuration()).game_start.default_mission = mission_name;
        VS_LOG(info, (boost::format("MISSION_NAME is empty using : %1%") % mission_name));
    }

    const int exit_code = ReadCommandLineOptions(argc, argv);
    if (exit_code >= 0) {
        VSExit(exit_code);
    }

    //might overwrite the default mission with the command line
    InitUnitTables();

    // Initialise the master parts list before first use.
    Manifest::MPL();

    Python::init();

    Python::test();

    std::vector<std::vector<char> > temp = ROLES::getAllRolePriorities();

    InitTime();
    UpdateTime();

    AUDInit();
    AUDListenerGain(configuration().audio.sound_gain_flt);
    Music::InitMuzak();

    InitSceneManager();
    InitAlRenderer();
    InitScenes();

    _Universe = new Universe(argc, argv, configuration().game_start.galaxy.c_str());
    TheTopLevelUnit = new Unit(0);
    _Universe->Loop(BootstrapFirstLoop);

    cleanexit = true;
    VSExit(0);
}

void SetStarSystemLoading(const bool value) {
    bootstrap_my_star_system_loading = value;
}

bool GetStarSystemLoading() {
    return bootstrap_my_star_system_loading;
}

void SetSplashScreen(Animation *ss) {
    splash_screen = ss;
}

Animation *GetSplashScreen() {
    return splash_screen;
}

void bootstrap_draw(const std::string &message, Animation *new_splash_screen) {
    static Animation *ani = nullptr;
    static bool reentry_watchdog = false;
    if (!bootstrap_my_star_system_loading || reentry_watchdog) {
        return;
    }
    Music::MuzakCycle();     //Allow for loading music...
    if (splash_screen == nullptr && new_splash_screen == nullptr) {
        //if there's no splashscreen, we don't draw on it
        //this happens, when the splash screens texture is loaded
        return;
    }

    reentry_watchdog = true;
    if (new_splash_screen != nullptr) {
        ani = new_splash_screen;
    }
    UpdateTime();

    Matrix tmp;
    Identity(tmp);
    bootstrap_my_star_system_loading = false;
    static Texture dummy("white.bmp", 0, MIPMAP, TEXTURE2D, TEXTURE_2D, 1);
    bootstrap_my_star_system_loading = true;
    dummy.MakeActive();
    GFXDisable(LIGHTING);
    GFXDisable(DEPTHTEST);
    GFXBlendMode(ONE, ZERO);
    GFXEnable(TEXTURE0);
    GFXDisable(TEXTURE1);
    GFXColor4f(1, 1, 1, 1);
    GFXClear(GFXTRUE);
    GFXLoadIdentity(PROJECTION);
    GFXLoadIdentity(VIEW);
    GFXLoadMatrixModel(tmp);
    GFXBeginScene();

    bs_tp->SetPos(-.99, -.97);     //Leave a little bit of room for the bottoms of characters.
    bs_tp->SetCharSize(.4, .8);
    ScaleMatrix(tmp, Vector(6500, 6500, 0));
    GFXLoadMatrixModel(tmp);
    GFXHudMode(GFXTRUE);
    if (ani) {
        if (GetElapsedTime() < 10) {
            ani->UpdateAllFrame();
        }
        {
            ani->DrawNow(tmp);
        }
    }

    // Automatically detect if ImGui is currently between NewFrame() and Render()
    ImGuiContext* g = ImGui::GetCurrentContext();
    const bool owns_frame = (g == nullptr || !g->WithinFrameScope);

    static constexpr ImGuiWindowFlags window_flags =
            ImGuiWindowFlags_NoTitleBar |
            ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove |
            ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoBackground |
            ImGuiWindowFlags_NoDecoration;   // makes it transparent

    // create new frame if none is active
    if(owns_frame) {
        // ImGui Init
        ImGui_ApplyPendingFontSize();   // apply a pending font-size change before laying out
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        // End ImGui Init
    }

    ImGui::SetNextWindowPos(ImVec2(0,0), ImGuiCond_Always);
    const ImVec2 window_size(configuration().graphics.resolution_x,
                             configuration().graphics.resolution_y);
    ImGui::SetNextWindowSize(window_size, ImGuiCond_Always);
    ImGui::Begin("main_window", nullptr, window_flags);


    bs_tp->Draw(!configuration().graphics.default_boot_message.empty() ?
            configuration().graphics.default_boot_message : !message.empty() ?
                    message : configuration().graphics.initial_boot_message);

    // ImGui End Frame
    ImGui::End();

    // Always render the frame
    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    SDL_Window* current_window = SDL_GL_GetCurrentWindow();
    SDL_GL_SwapWindow(current_window);
    // End ImGui

    // open a new frame if there was an active one
    if(!owns_frame) {
        // ImGui Init
        ImGui_ApplyPendingFontSize();   // apply a pending font-size change before laying out
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        // End ImGui Init
    }

    GFXHudMode(GFXFALSE);
    GFXEndScene();

    reentry_watchdog = false;
}

extern Unit **fighters;

bool SetPlayerLoc(QVector &sys, bool set) {
    static QVector my_sys;
    static bool isset = false;
    if (set) {
        isset = true;
        my_sys = sys;
        return true;
    } else {
        if (isset) {
            sys = my_sys;
        }
        return isset;
    }
}

bool SetPlayerSystem(std::string &sys, bool set) {
    static std::string my_sys;
    static bool isset = false;
    if (set) {
        isset = true;
        my_sys = sys;
        return true;
    } else {
        if (isset) {
            sys = my_sys;
        }
        return isset;
    }
}

vector<string> parse_space_string(std::string s) {
    vector<string> ret;
    string::size_type index = 0;
    while ((index = s.find(" ")) != string::npos) {
        ret.push_back(s.substr(0, index));
        s = s.substr(index + 1);
    }
    ret.push_back(s);
    return ret;
}

void BootstrapFirstLoop() {
    static int i = 0;
    if (i == 0) {
        vector<string> s = parse_space_string(configuration().graphics.splash_screen);
        vector<string> sa = parse_space_string(configuration().graphics.splash_audio);
        int snum = time(nullptr) % s.size();
        splash_screen = new Animation(s[snum].c_str(), false);
        if (!sa.empty() && sa[0].length()) {
            Muzak::GotoSong(sa[snum % sa.size()]);
        }
        bs_tp = std::make_unique<TextPlane>();
    }
    bootstrap_draw("Vegastrike Loading...", splash_screen);
    if (i++ > 4) {
        if (_Universe) {
            _Universe->Loop(BootstrapMainLoop);
        }
    }
}

void SetStartupView(Cockpit *cp) {
    VS_LOG(debug, (boost::format("%1%: Setting cockpit startup view to: %2%") % __FUNCTION__ % configuration().graphics.startup_cockpit_view));
    cp->SetView(configuration().graphics.startup_cockpit_view
            == "view_target" ? CP_TARGET : (configuration().graphics.startup_cockpit_view
            == "back" ? CP_BACK : (configuration().graphics.startup_cockpit_view
            == "chase" ? CP_CHASE
            : CP_FRONT)));
}

void BootstrapMainLoop() {
    static bool LoadMission = true;
    // InitTime();

    // TODO: refactor this.
    // This code runs once but is called from above 4 times.
    if (LoadMission) {
        LoadMission = false;

        // Load main menu
        active_missions.push_back(mission = new Mission(configuration().game_start.default_mission.c_str()));

        mission->initMission();

        UniverseUtil::showSplashScreen("");         //Twice for double or triple-buffering
        UniverseUtil::showSplashScreen("");

        QVector pos;
        std::string planet_name;

        mission->GetOrigin(pos, planet_name);
        std::string my_system = mission->getVariable("system", "sol.system");

        int num_players;
        num_players = XMLSupport::parse_int(mission->getVariable("num_players", "1"));
        vector<std::string> player_name;
        vector<std::string> player_password;
        string pname, ppasswd;
        for (int p = 0; p < num_players; p++) {
            pname = game_options()->getPlayer(p);
            ppasswd = game_options()->getPassword(p);

            if (!ignore_network) {
                //In network mode, test if all player sections are present
                if (pname.empty()) {
                    VS_LOG_AND_FLUSH(fatal, (boost::format("Missing or incomplete section for player %1%") % p));
                    cleanexit = true;
                    VSExit(1);
                }
            }
            player_name.push_back(pname);
            player_password.push_back(ppasswd);
        }
        g_game.difficulty = XMLSupport::parse_float(mission->getVariable("difficulty", "1"));
        std::string save_game_file = mission->getVariable("savegame", "");
        std::vector<SavedUnits> saved_units;
        std::vector<string> player_saved_units;
        std::vector<StarSystem *> ss;
        std::vector<string> star_sys_name;
        std::vector<QVector> player_n_loc;

        std::vector<std::vector<std::string>> save_files;

        _Universe->SetupCockpits(player_name);

        unsigned int k = 0;

        Cockpit *cp = _Universe->AccessCockpit(k);
        SetStartupView(cp);
        bool set_player_x_loc = false;
        std::string psu;
        if (k == 0) {
            QVector myVec;
            if (SetPlayerLoc(myVec, false)) {
                _Universe->AccessCockpit(0)->savegame->SetPlayerLocation(myVec);
            }
            std::string st;
            if (SetPlayerSystem(st, false)) {
                _Universe->AccessCockpit(0)->savegame->SetStarSystem(st);
            }
        }
        vector<SavedUnits> saved;


        if (configuration().general.load_last_savegame) {
            vector<string> packedInfo;
            ComponentsManager::credits = _Universe->AccessCockpit(k)->savegame->ParseSaveGame(save_game_file,
                    my_system,
                    my_system,
                    pos,
                    set_player_x_loc,
                    packedInfo,
                    k);
            _Universe->AccessCockpit(k)->UnpackUnitInfo(packedInfo);
        } else {
            _Universe->AccessCockpit(k)->savegame->SetOutputFileName(save_game_file);
        }

        // Pushes the dummy ship unless loading something from the command line
        std::string ship_name = "Dummy";
        try {
            ship_name = PlayerShip::GetActiveShip().GetName();
        } catch(const std::runtime_error& e) {
            // Do nothing. This is the default behavior.
        }
        player_saved_units.push_back(ship_name);
        ss.push_back(_Universe->Init(my_system, Vector(0, 0, 0), planet_name));
        if (set_player_x_loc) {
            player_n_loc.push_back(pos);
        } else {
            player_n_loc.push_back(QVector(FLT_MAX, FLT_MAX, FLT_MAX));
        }
        for (unsigned int j = 0; j < saved.size(); j++) {
            saved_units.push_back(saved[j]);
        }

        SetStarSystemLoading(true);
        InitializeInput();

        vs_config->bindKeys();         //gotta do this before we do AI

        createObjects(player_saved_units, ss, player_n_loc, save_files);
        while (!saved_units.empty()) {
            AddUnitToSystem(&saved_units.back());
            saved_units.pop_back();
        }
        forcefeedback = new ForceFeedback();

        UpdateTime();
        FactionUtil::LoadContrabandLists();
        {
            const std::string intro_text = boost::algorithm::replace_all_copy(
                configuration().game_start.introduction, "\\n", "\n");
            std::vector<std::string> intro_lines;

            boost::split(intro_lines, intro_text, [](char c){
                return c == '\n';
            });

            for(const std::string& line : intro_lines) {
                UniverseUtil::IOmessage(0, "game", "all", line);
            }
        }

        if (mission->getVariable("savegame",
                "").length() != 0
                && configuration().ai.dock_on_load) {
            for (size_t i = 0; i < _Universe->numPlayers(); i++) {
                QVector vec;
                DockToSavedBases(i, vec);
            }
        }

        cur_check = getNewTime();
        for (unsigned int i = 0; i < _Universe->numPlayers(); ++i) {
            _Universe->AccessCockpit(i)->savegame->LoadSavedMissions();
        }
        _Universe->Loop(main_loop);
        ///return to idle func which now should call main_loop mohahahah
        if (configuration().splash.auto_hide) {
            UniverseUtil::hideSplashScreen();
        }
    }
    ///Draw Texture
}

std::pair<std::string, std::string> ParseCommandLine(int argc, char **lpCmdLine) {
    std::string return_string;
    std::string mission_name;
    g_game.vsdebug = '0';

    boost::program_options::options_description vs_switches("Command line options for vegastrike; short options are case insensitive");
    vs_switches.add_options()
        ("target,D", boost::program_options::value<std::string>(), "Specify data directory, full path expected")
        ("num-players,n", boost::program_options::value<int>(), "Number of players")
        ("mod,m", boost::program_options::value<std::string>(), "Specify a mod to play")
        ("start-in-system,j", boost::program_options::value<std::string>(), "Start in a specific system")
        ("location,l", boost::program_options::value<std::string>(), "Specify player location")
        ("h", "Medium-low resolution (1024x768)")
        ("v", "Medium resolution (1280x1024)")
        ("help,h", "Show this help")
        ("version", "Print the version and exit")
        ("debug", boost::program_options::value<char>()->default_value('0'), "Enable debugging output, 1 major warnings, 2 medium, 3 developer notes")
        ("benchmark", boost::program_options::value<double>(), "Benchmark")
        ("test-audio", "Run audio tests")  // is handled in readCommandLineOptions, here is serves only for help message
        ("r", "No-op")
        ("f", "No-op")
        ("p", "No-op")
        ("g", "No-op")
        ("u", "No-op")
        ;

    boost::program_options::options_description vs_modules;
    vs_modules.add_options()
        ("mission_name", boost::program_options::value<std::string>(), "Mission name")
        ;

    boost::program_options::options_description vs_options;
    vs_options.add(vs_switches).add(vs_modules);

    boost::program_options::positional_options_description vs_positionals;
    vs_positionals.add("mission_name", 1);

    auto style = static_cast<boost::program_options::command_line_style::style_t>(boost::program_options::command_line_style::unix_style
                                                                                | boost::program_options::command_line_style::case_insensitive);
    boost::program_options::variables_map cmd_args;
    try {
        boost::program_options::store(
            boost::program_options::command_line_parser(argc, lpCmdLine).options(vs_options).positional(vs_positionals).style(style).run(),
            cmd_args
        );
        boost::program_options::notify(cmd_args);
    } catch (const boost::program_options::error& e) {
        VS_LOG(fatal, (boost::format("Failed to parse arguments: %1%") % e.what()));
        VS_LOG_FLUSH_EXIT(fatal, (boost::format("%1%") % vs_switches), EXIT_FAILURE);
    }

    if (cmd_args.count("help")) {
        std::cout << vs_switches << std::endl;
        // cleanexit must be set before VSExit(0): DoGameCleanup(true) spins
        // on non-Win32 platforms until it is true, and a bare exit() would
        // skip cleanup() entirely (issue #1944 N5).
        cleanexit = true;
        VSExit(0);
    }

    if (cmd_args.count("version")) {
        std::cout << kVersionMessage << std::endl;
        // cleanexit must be set before VSExit(0) — see the --help path above.
        cleanexit = true;
        VSExit(0);
    }

    if (cmd_args.count("target")) {
        std::string datatmp;
        datatmp = cmd_args["target"].as<std::string>();
        if (datatmp.empty()) {
            VS_LOG_FLUSH_EXIT(fatal, "Target-data-directory option requires an argument", EXIT_FAILURE);
        } else if (VSFileSystem::DirectoryExists(datatmp)) {
            VSFileSystem::datadir = datatmp;
            VS_LOG(important_info, (boost::format("Using target data directory specified on command line: '%1%'") % datatmp));
        } else {
            VS_LOG_FLUSH_EXIT(fatal, (boost::format("Specified target data directory '%1%' not found... exiting") % datatmp), EXIT_FAILURE);
        }
    }

    if (cmd_args.count("num-players")) {
        int num_players = cmd_args["num-players"].as<int>();
        if (num_players > 1 && num_players <= 9) {
            config_file = (boost::format("config.json.%1%player") % num_players).str();
        } else if (num_players != 1) {
            VS_LOG(warning, "Specified number of players out of range (1-9)");
        }
    }

    if (cmd_args.count("mod")) {
        return_string = cmd_args["mod"].as<std::string>();
    }

    if (cmd_args.count("start-in-system")) {
        std::string st;
        st = cmd_args["start-in-system"].as<std::string>();
        SetPlayerSystem(st, true);
    }

    if (cmd_args.count("location")) {
        QVector PlayerLocation;
        try {
            std::string input = cmd_args["location"].as<std::string>();
            std::istringstream iStringStream(input);
            iStringStream.ignore(2);
            iStringStream >> PlayerLocation.i;
            iStringStream.ignore(1, ',');
            iStringStream >> PlayerLocation.j;
            iStringStream.ignore(1, ',');
            iStringStream >> PlayerLocation.k;
        } catch (std::ios_base::failure &inputFailure) {
            std::cout << "Error reading coordinates for player location: " << inputFailure.what()
                    << std::endl;
            VSExit(EXIT_FAILURE);
        }
        SetPlayerLoc(PlayerLocation, true);
    }

    if (cmd_args.count("debug")) {
        char vs_debug_level_temp = cmd_args["debug"].as<char>();
        if (vs_debug_level_temp >= '0' && vs_debug_level_temp <= '3') {
            g_game.vsdebug = vs_debug_level_temp - '0';
        } else {
            VS_LOG_FLUSH_EXIT(fatal, "Invalid debug level specified", EXIT_FAILURE);
        }
    }

    if (cmd_args.count("net")) {
        //don't ignore the network section of the config file
        ignore_network = false;
    }

    if (cmd_args.count("benchmark")) {
        benchmark = cmd_args["benchmark"].as<double>();
    }

    if (cmd_args.count("test-audio")) {
        // This is handled separately, since we have to undefine main first
        // return Audio::Test::main(argc, argv);
    }

    if (cmd_args.count("h")) {
        (configuration()).graphics.resolution_x = 1024;
        (configuration()).graphics.resolution_y = 768;
    }
    if (cmd_args.count("v")) {
        (configuration()).graphics.resolution_x = 1280;
        (configuration()).graphics.resolution_y = 1024;
    }

    if (cmd_args.count("mission_name")) {
        mission_name = cmd_args["mission_name"].as<std::string>();
    }

    if (false == legacy_data_dir_mode) {
        if (true == VSFileSystem::datadir.empty()) {
            VS_LOG_FLUSH_EXIT(fatal, "Data directory not specified.", EXIT_FAILURE);
        }
    }

    return std::pair<std::string, std::string>(return_string, mission_name);
}

#undef main

int ReadCommandLineOptions(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] == '-') {
            if (strcmp("--test-audio", argv[i]) == 0) {
                return Audio::Test::main(argc, argv);
            }
        }
    }
    return -1;
}
