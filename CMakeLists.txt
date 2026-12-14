
cmake_minimum_required(VERSION 3.12)
project(smokinguns C CXX)

# The engine: the daemon submodule (Dæmon 0.56.2 with the Smokin' Guns
# patches, branch engine/daemon-0.56.2) unless another tree is given.
set(DAEMON_DIR "" CACHE STRING "Daemon engine source dir (default: the daemon submodule)")
if (NOT DAEMON_DIR)
    set(DAEMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/daemon")
endif()
if (NOT EXISTS "${DAEMON_DIR}/CMakeLists.txt")
    message(FATAL_ERROR "No Dæmon engine in ${DAEMON_DIR}: run git submodule update --init --recursive, or set DAEMON_DIR")
endif()

set(Daemon_OUT ${CMAKE_CURRENT_BINARY_DIR})
add_subdirectory("${DAEMON_DIR}" daemon_build)
include(DaemonGame)

option(BUILD_CGAME "Build client-side gamelogic" 1)
option(BUILD_SGAME "Build server-side gamelogic" 1)

# Smokin' Guns menus use RmlUi (Dæmon's menu library) with Lua scripting,
# built the way Unvanquished builds them (rmlui.cmake and lua.cmake come
# from Unvanquished 0.56.2).
set(LIB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/libs)
include_directories(${CMAKE_CURRENT_SOURCE_DIR}/code)
if (BUILD_CGAME AND (BUILD_GAME_NATIVE_DLL OR BUILD_GAME_NATIVE_EXE OR NACL))
    prefer_package(Freetype ${DAEMON_DIR}/freetype.cmake)
    include_directories(${FREETYPE_INCLUDE_DIRS})
    if (NOT ZLIB_FOUND AND NOT "${FREETYPE_INTERNAL_ZLIB}")
        find_package(ZLIB REQUIRED)
        set(FREETYPE_LIBRARIES ${FREETYPE_LIBRARIES} ${ZLIB_LIBRARIES})
    endif()
    include(${CMAKE_CURRENT_SOURCE_DIR}/rmlui.cmake)
    prefer_package(Lua ${CMAKE_CURRENT_SOURCE_DIR}/lua.cmake)
    include_directories(${LUA_INCLUDE_DIR})
endif()

if (MSVC)
    set(WARNINGS
        /wd4127 # conditional expression is constant
        /wd4201 # nameless struct
        /wd4244 # loss of precision conversion
        /wd4267 # more loss of precision
        /wd4100 # unreferenced argument
        /we4700 # use of definitely uninitialized var
    )
else()
    set(WARNINGS
        -Wno-deprecated-declarations
        -Werror=class-memaccess
    )
endif()

#####################
# Gamelogic modules #
#####################

set(BGLIST
    code/botlib/l_memory.cpp
    code/botlib/l_memory.h
    code/botlib/l_precomp.cpp
    code/botlib/l_precomp.h
    code/botlib/l_script.cpp
    code/botlib/l_script.h
    code/game/bg_local.h
    code/game/bg_misc.cpp
    code/game/bg_pmove.cpp
    code/game/bg_public.h
    code/game/bg_qsharedcompat.h
    code/game/bg_slidemove.cpp
    code/game/vmcvar.cpp
)

set(BGDEFS
    SMOKINGUNS
    Q3_VM # do we really want it?
    BOTLIB
    ENGINE_QCOMMON_SURFACEFLAGS_H_ # disable Daemon's surface flag definitions
    CONTENTS_SOLID=0x1 # surface flag needed by CM
    CONTENTS_BODY=0x2000000 # surface flag needed by CM
)

if (BUILD_SGAME)
    set(SGAMELIST
        code/botlib/aasfile.h
        code/botlib/be_aas.h
        code/botlib/be_aas_bsp.h
        code/botlib/be_aas_bspq3.cpp
        code/botlib/be_aas_cluster.cpp
        code/botlib/be_aas_cluster.h
        code/botlib/be_aas_debug.cpp
        code/botlib/be_aas_debug.h
        code/botlib/be_aas_def.h
        code/botlib/be_aas_entity.cpp
        code/botlib/be_aas_entity.h
        code/botlib/be_aas_file.cpp
        code/botlib/be_aas_file.h
        code/botlib/be_aas_funcs.h
        code/botlib/be_aas_main.cpp
        code/botlib/be_aas_main.h
        code/botlib/be_aas_move.cpp
        code/botlib/be_aas_move.h
        code/botlib/be_aas_optimize.cpp
        code/botlib/be_aas_optimize.h
        code/botlib/be_aas_reach.cpp
        code/botlib/be_aas_reach.h
        code/botlib/be_aas_route.cpp
        code/botlib/be_aas_route.h
        code/botlib/be_aas_routealt.cpp
        code/botlib/be_aas_routealt.h
        code/botlib/be_aas_sample.cpp
        code/botlib/be_aas_sample.h
        code/botlib/be_ai_char.cpp
        code/botlib/be_ai_char.h
        code/botlib/be_ai_chat.cpp
        code/botlib/be_ai_chat.h
        code/botlib/be_ai_gen.cpp
        code/botlib/be_ai_gen.h
        code/botlib/be_ai_goal.cpp
        code/botlib/be_ai_goal.h
        code/botlib/be_ai_move.cpp
        code/botlib/be_ai_move.h
        code/botlib/be_ai_weap.cpp
        code/botlib/be_ai_weap.h
        code/botlib/be_ai_weight.cpp
        code/botlib/be_ai_weight.h
        code/botlib/be_ea.cpp
        code/botlib/be_ea.h
        code/botlib/be_interface.cpp
        code/botlib/be_interface.h
        code/botlib/botlib.h
        code/botlib/l_crc.cpp
        code/botlib/l_crc.h
        code/botlib/l_libvar.cpp
        code/botlib/l_libvar.h
        code/botlib/l_log.cpp
        code/botlib/l_log.h
        code/botlib/l_struct.cpp
        code/botlib/l_struct.h
        code/botlib/l_utils.h
        code/game/ai_chat.cpp
        code/game/ai_chat.h
        code/game/ai_cmd.cpp
        code/game/ai_cmd.h
        code/game/ai_dmnet.cpp
        code/game/ai_dmnet.h
        code/game/ai_dmq3.cpp
        code/game/ai_dmq3.h
        code/game/ai_main.cpp
        code/game/ai_main.h
        code/game/ai_team.cpp
        code/game/ai_team.h
        code/game/ai_vcmd.cpp
        code/game/ai_vcmd.h
        code/game/chars.h
        code/game/g_active.cpp
        code/game/g_bot.cpp
        code/game/g_client.cpp
        code/game/g_cmds.cpp
        code/game/g_combat.cpp
        code/game/g_hit.cpp
        code/game/g_items.cpp
        code/game/g_local.h
        code/game/g_main.cpp
        code/game/g_mem.cpp
        code/game/g_misc.cpp
        code/game/g_missile.cpp
        code/game/g_mover.cpp
        code/game/g_session.cpp
        code/game/g_sg_utils.cpp
        code/game/g_spawn.cpp
        code/game/g_svcmds.cpp
        code/game/g_target.cpp
        code/game/g_team.cpp
        code/game/g_team.h
        code/game/g_trigger.cpp
        code/game/g_unlagged.cpp
        code/game/g_cvarrange.cpp
        code/game/g_utils.cpp
        code/game/g_weapon.cpp
        code/game/inv.h
        code/game/match.h
        code/game/sv_world.cpp
        code/game/syn.h
    )

    GAMEMODULE(NAME sgame
        DEFINITIONS
            ${BGDEFS}
            QAGAME
        FLAGS
            ${WARNINGS}
        FILES
            ${BGLIST}
            ${SGAMELIST}
    )

endif()

if (BUILD_CGAME)
    set(CGAMELIST
        code/cgame/cg_consolecmds.cpp
        code/cgame/cg_crosshair.cpp
        code/cgame/cg_draw.cpp
        code/cgame/cg_drawtools.cpp
        code/cgame/cg_effects.cpp
        code/cgame/cg_ents.cpp
        code/cgame/cg_event.cpp
        code/cgame/cg_fx.cpp
        code/cgame/cg_info.cpp
        code/cgame/cg_local.h
        code/cgame/cg_localents.cpp
        code/cgame/cg_main.cpp
        code/cgame/cg_marks.cpp
        code/cgame/cg_newdraw.cpp
        code/cgame/cg_players.cpp
        code/cgame/cg_playerstate.cpp
        code/cgame/cg_predict.cpp
        code/cgame/cg_servercmds.cpp
        code/cgame/cg_sg_utils.cpp
        code/cgame/cg_snapshot.cpp
        code/cgame/cg_unlagged.cpp
        code/cgame/cg_cvarrange.cpp
        code/cgame/cg_ui_shared.cpp
        code/cgame/cg_view.cpp
        code/cgame/cg_hud.cpp
        code/cgame/cg_weapons.cpp
        code/cgame/cg_key_name.cpp
        code/cgame/cg_rocket.cpp
        code/cgame/cg_rocket_dataformatter.cpp
        code/cgame/cg_rocket_datasource.cpp
        code/cgame/cg_rocket_draw.cpp
        code/cgame/cg_rocket_events.cpp
        code/cgame/cg_rocket_progressbar.cpp
        code/cgame/rocket/rocket.cpp
        code/cgame/rocket/rocket_dataformatter.cpp
        code/cgame/rocket/rocket_datagrid.cpp
        code/cgame/rocket/rocket_documents.cpp
        code/cgame/rocket/rocket_element.cpp
        code/cgame/rocket/rocket_events.cpp
        code/cgame/rocket/rocket_hud.cpp
        code/cgame/rocket/rocket_keys.cpp
        code/cgame/rocket/lua/CDataSource.cpp
        code/cgame/rocket/lua/Events.cpp
        code/shared/bg_lua.cpp
        code/shared/lua/Cmd.cpp
        code/shared/lua/Cvar.cpp
        code/shared/lua/Timer.cpp
        code/shared/lua/Utils.cpp
        code/ui/ui_atoms.cpp
        code/ui/ui_gameinfo.cpp
        code/ui/ui_local.h
        code/ui/ui_main.cpp
        code/ui/ui_players.cpp
        code/ui/ui_public.h
        #code/ui/ui_shared.cpp
        code/ui/ui_shared.h
        code/ui/ui_ui_shared.cpp

    )
    GAMEMODULE(NAME cgame
        DEFINITIONS
            ${BGDEFS}
            CGAME=CGAME # avoid conflict in Daemon
            RMLUI_STATIC_LIB
        FLAGS
            ${WARNINGS}
        FILES
            ${BGLIST}
            ${CGAMELIST}
        LIBS
            srclibs-rmlui
            ${FREETYPE_LIBRARIES}
            ${LUA_LIBRARY}
    )
endif()
