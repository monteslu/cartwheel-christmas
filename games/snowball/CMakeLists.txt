# snowball (codename): an up to four player snowball fight between snowmen on one shared screen.
#   snowball        the game
#   snowball_auto   computer snowmen in every seat, started from the title (cart-smoke, the gates)
#   snowball_test   the rules headless (native only; tests/snowball-rules.mjs runs it)
set(SB_RULES src/sim.c src/cpu.c)
set(SB_SRC src/main.c src/world.c src/models.c src/mesh.c src/fx.c src/hud.c ${SB_RULES})
set(SB_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/snowball.txt)
set(SB_DESC "Up to four snowmen in a snowy yard: throw snowballs, hold to roll a big one, slide out of the way, catch falling stars and open gifts. Nobody is ever out. Play with friends or against computer snowmen.")
cw_add_app(snowball PLAYERS 4 SOURCES ${SB_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets PROGRAMS ${SB_PROGRAMS}
  ART ${CMAKE_CURRENT_SOURCE_DIR}/art TITLE "Snowpal Scramble" DESCRIPTION "${SB_DESC}" AUTHOR "Luis Montes")
cw_add_app(snowball_auto SOURCES ${SB_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets PROGRAMS ${SB_PROGRAMS}
  TITLE "Snowpal Scramble self-playing" DESCRIPTION "Snowpal Scramble played by computer snowmen in every seat." AUTHOR "Luis Montes")
target_compile_definitions(snowball_auto PRIVATE SNOWBALL_AUTOPILOT=1)
# the rules are deterministic only without fused multiply-adds (the same bits on every host)
foreach(t snowball snowball_auto)
  target_compile_options(${t} PRIVATE -ffp-contract=off)
endforeach()
if(NOT CW_CART)
  add_executable(snowball_test tools/snowball_test.c ${SB_RULES})
  target_compile_options(snowball_test PRIVATE -ffp-contract=off)
  target_link_libraries(snowball_test PRIVATE cartwheel m)
endif()
