# elfbowl: ten-pin bowling where the pins are elves, for one to four players taking turns on one lane.
#   elfbowl                    the game
#   elfbowl_auto               plays itself (computer bowlers in every seat), for cart-smoke
#   elfbowl_rules_check        the scoring and the order of bowlers against tests/elfbowl-rules.mjs's own scorer (native)
#   elfbowl_rules_check_broken its control: a strike's bonus forgets its second ball (must fail)
#   elfbowl_simcheck           the pin action, the hook and the pinsetter without a window (native only)
#   elfbowl_simcheck_nopins    its control: pins pass through each other (must fail the pin-action rule)
#   elfbowl_simcheck_oldpins   the scatter check's control: the pin action the game first shipped (must fail the scatter rule)
set(EB_SIM src/rules.c src/shot.c src/sim.c)
set(EB_SRC src/main.c src/project.c src/view.c src/elves.c src/dress.c src/geo.c src/tex.c src/sound.c src/hud.c src/cpu.c ${EB_SIM})
set(EB_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/elfbowl.txt)
set(EB_DESC "Bowl a shiny ornament at ten wobbly elves who tumble, giggle and hop back up. Aim, power and a curve meter for grown-ups, bumpers and an easy roll for little ones. One to four players take turns, with computer bowlers for empty seats. Short or full games.")
cw_add_app(elfbowl SOURCES ${EB_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt PROGRAMS ${EB_PROGRAMS}
  ART ${CMAKE_CURRENT_SOURCE_DIR}/art TITLE "Jingle Pins" DESCRIPTION "${EB_DESC}" AUTHOR "Luis Montes")
cw_add_app(elfbowl_auto SOURCES ${EB_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt PROGRAMS ${EB_PROGRAMS}
  ART ${CMAKE_CURRENT_SOURCE_DIR}/art TITLE "Jingle Pins" DESCRIPTION "${EB_DESC}" AUTHOR "Luis Montes")
target_compile_definitions(elfbowl_auto PRIVATE ELFBOWL_AUTOPILOT=1)
add_dependencies(elfbowl_auto_pack elfbowl_pack)
# elfbowl_noprog: tests/elfbowl-programs.mjs's control, the game with one line of its program table left out (only when
# ELFBOWL_CONTROL_PROGRAMS names that table: tests/elfbowl-programs-control.sh makes it and builds the cart)
if(ELFBOWL_CONTROL_PROGRAMS)
  cw_add_app(elfbowl_noprog SOURCES ${EB_SRC} PACK ${CMAKE_CURRENT_SOURCE_DIR}/assets/roots.txt PROGRAMS ${ELFBOWL_CONTROL_PROGRAMS}
    ART ${CMAKE_CURRENT_SOURCE_DIR}/art TITLE "Jingle Pins" DESCRIPTION "${EB_DESC}" AUTHOR "Luis Montes")
  add_dependencies(elfbowl_noprog_pack elfbowl_pack)
endif()
if(NOT CW_CART)
  add_executable(elfbowl_rules_check tools/rules_check.c src/rules.c)
  add_executable(elfbowl_rules_check_broken tools/rules_check.c src/rules.c)
  target_compile_definitions(elfbowl_rules_check_broken PRIVATE ELFBOWL_RULES_BROKEN=1)
  add_executable(elfbowl_simcheck tools/simcheck.c ${EB_SIM})
  target_link_libraries(elfbowl_simcheck PRIVATE cartwheel m)
  add_executable(elfbowl_simcheck_nopins tools/simcheck.c ${EB_SIM})
  target_link_libraries(elfbowl_simcheck_nopins PRIVATE cartwheel m)
  target_compile_definitions(elfbowl_simcheck_nopins PRIVATE ELFBOWL_NO_PIN_ACTION=1)
  add_executable(elfbowl_simcheck_oldpins tools/simcheck.c ${EB_SIM})
  target_link_libraries(elfbowl_simcheck_oldpins PRIVATE cartwheel m)
  target_compile_definitions(elfbowl_simcheck_oldpins PRIVATE ELFBOWL_OLD_PIN_ACTION=1)
endif()
