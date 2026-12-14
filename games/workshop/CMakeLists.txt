# workshop (codename), "Elf Toyworks": a toy workshop rush for one to four elves on one screen, computer elves in empty
# seats (README.md).
#   workshop         the game
#   workshop_auto    computer elves in every seat, started from the title (cart-smoke, the gates)
#   workshop_test    the rules tests, headless (native only; tests/workshop-rules.mjs runs it)
set(WS_SIM src/sim.c src/cpu.c)
set(WS_SRC src/main.c src/world.c src/elves.c src/models.c src/mesh.c src/geo.c src/tex.c src/hud.c src/fx.c src/warm.c src/builds.c ${WS_SIM})
set(WS_PROGRAMS ${CMAKE_CURRENT_SOURCE_DIR}/programs/workshop.txt)
set(WS_DESC "Elves build toys for Santa's sleigh: grab the parts off the belts, hammer them together, paint them, wrap them and load the sleigh before it leaves. One to four friends on one screen with computer elves, three busy nights.")
cw_add_app(workshop PLAYERS 4 SOURCES ${WS_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets PROGRAMS ${WS_PROGRAMS}
  ART ${CMAKE_CURRENT_SOURCE_DIR}/art TITLE "Elf Toyworks" DESCRIPTION "${WS_DESC}" AUTHOR "Luis Montes")
cw_add_app(workshop_auto SOURCES ${WS_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets PROGRAMS ${WS_PROGRAMS}
  TITLE "Elf Toyworks self-playing" DESCRIPTION "Elf Toyworks worked by computer elves in every seat." AUTHOR "Luis Montes")
target_compile_definitions(workshop_auto PRIVATE WORKSHOP_AUTOPILOT=1)
# the program gate's control (tests/workshop-programs.mjs --control): the game built from a table with a line taken out
if(WS_PROGRAMS_CONTROL)
  cw_add_app(workshop_progctl SOURCES ${WS_SRC} ASSETS ${CMAKE_CURRENT_SOURCE_DIR}/assets PROGRAMS ${WS_PROGRAMS_CONTROL}
    TITLE "Elf Toyworks program control" DESCRIPTION "Elf Toyworks with a program left out." AUTHOR "Luis Montes")
endif()
# every program and pipeline the cart asks its host for is counted where the call is made (src/builds.c)
foreach(t workshop workshop_auto workshop_progctl)
  if(TARGET ${t})
    target_compile_options(${t} PRIVATE -ffp-contract=off -Wall)
    if(CW_CART)
      target_compile_definitions(${t} PRIVATE WS_WRAP_BUILDS=1)
      target_link_options(${t} PRIVATE -Wl,--wrap=wgpuDeviceCreateShaderModule -Wl,--wrap=wgpuDeviceCreateRenderPipeline
        -Wl,--wrap=wgpuDeviceCreateComputePipeline -Wl,--wrap=glLinkProgram)
    endif()
  endif()
endforeach()
if(NOT CW_CART)
  add_executable(workshop_test tools/workshop_test.c ${WS_SIM})
  target_compile_options(workshop_test PRIVATE -ffp-contract=off -Wall)
  target_link_libraries(workshop_test PRIVATE m)
endif()
