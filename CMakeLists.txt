cmake_minimum_required(VERSION 3.10)
project(gusgb C)

include(FindPkgConfig)
pkg_search_module(SDL2 REQUIRED sdl2)
include_directories(${SDL2_INCLUDE_DIRS})

SET (WARNINGS "-Wall -Wextra -Wshadow -Wpointer-arith -Wcast-align -Wwrite-strings -Wmissing-prototypes -Wmissing-declarations -Wredundant-decls -Wnested-externs -Winline -Wno-long-long -Wuninitialized -Wstrict-prototypes")

set (CMAKE_C_FLAGS   "${CMAKE_C_FLAGS} -Wall -std=gnu11 -O2 -fno-strict-aliasing ${WARNINGS}")
include_directories(${PROJECT_SOURCE_DIR}/src)

# gusgb objects
add_library(gusgb_cart_obj OBJECT
    src/cartridge/mbc1.c
    src/cartridge/mbc3.c
    src/cartridge/mbc5.c
    src/cartridge/cart.c
    )

add_library(gusgb_obj OBJECT
    src/clock.c
    src/interrupt.c
    src/timer.c
    src/gpu.c
    src/keys.c
    src/apu/timer.c
    src/apu/length_counter.c
    src/apu/volume_envelope.c
    src/apu/sqr_ch.c
    src/apu/wave_ch.c
    src/apu/noise_ch.c
    src/apu/apu.c
    src/mmu.c
    src/cpu_utils.c
    src/cpu_opcodes.c
    src/cpu_ext_ops.c
    src/cpu.c
    src/gusgb.c
    )

# gusgb
add_executable(gusgb
    $<TARGET_OBJECTS:gusgb_cart_obj>
    $<TARGET_OBJECTS:gusgb_obj>
    src/main.c
    )
target_link_libraries(gusgb
    ${SDL2_LIBRARIES}
    )

# Objdump
add_executable(objdump
    src/objdump/objdump.c)

# gbas: RGBDS-compatible assembler
add_library(gbas_objs OBJECT
    src/as/source.c
    src/as/ctx.c
    src/as/tok.c
    src/as/lexer.c
    src/as/pstream.c
    src/as/symtab.c
    src/as/expr.c
    src/as/image.c
    src/as/optab.c
    src/as/parser.c
    src/as/cart.c
    src/as/main.c
)

add_executable(gbas
    $<TARGET_OBJECTS:gbas_objs>
    src/as/gbas_main.c
)

enable_testing()

include_directories(${PROJECT_SOURCE_DIR}/test)

add_executable(cart_test
    $<TARGET_OBJECTS:gusgb_cart_obj>
    test/cartridge/mbc3.c
    test/cartridge/main.c
    )
add_test(cart_test cart_test)

add_executable(cpu_test
    $<TARGET_OBJECTS:gbas_objs>
    test/as/asm.c
    src/clock.c
    src/interrupt.c
    src/timer.c
    src/cpu_utils.c
    src/cpu_opcodes.c
    src/cpu_ext_ops.c
    src/cpu.c
    test/cpu/mmu_mock.c
    test/cpu/cpu_test.c
    test/cpu/main.c
    )
add_test(cpu_test cpu_test)

add_executable(as_test
    $<TARGET_OBJECTS:gbas_objs>
    test/as/asm.c
    test/as/lex_test.c
    test/as/expr_test.c
    test/as/insn_test.c
    test/as/directive_test.c
    test/as/image_test.c
    test/as/macro_test.c
    test/as/main.c
    )
add_test(as_test as_test)

# The examples double as an end-to-end check on the assembler: every one of
# them has to assemble cleanly, and every resulting ROM has to survive a trip
# through objdump and back unchanged.
add_test(NAME examples_test
    COMMAND bash ${PROJECT_SOURCE_DIR}/test/test_examples.sh
        ${CMAKE_BINARY_DIR}/gbas
        ${CMAKE_BINARY_DIR}/objdump
        ${PROJECT_SOURCE_DIR}/src/as/examples
        ${CMAKE_BINARY_DIR}/examples
    )

# Build the example ROMs without running the suite: make examples
add_custom_target(examples
    COMMAND bash ${PROJECT_SOURCE_DIR}/test/test_examples.sh
        ${CMAKE_BINARY_DIR}/gbas
        ${CMAKE_BINARY_DIR}/objdump
        ${PROJECT_SOURCE_DIR}/src/as/examples
        ${CMAKE_BINARY_DIR}/examples
    DEPENDS gbas objdump
    COMMENT "Assembling the examples in src/as/examples"
    )
