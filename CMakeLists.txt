cmake_minimum_required(VERSION 4.4)
project(tui C)

set(CMAKE_C_STANDARD 23)
add_compile_options(-Wall -Wextra -g -fsanitize=address,undefined)
add_link_options(-fsanitize=address,undefined)

add_library(dashboard STATIC
        src/splash.c
        src/splash.h
        src/theme.h
        src/tui/glyphs.c
        src/tui/glyphs.h
        src/tui/input.c
        src/tui/input.h
        src/tui/paint.c
        src/tui/paint.h
        src/tui/screen.c
        src/tui/screen.h
        src/tui/terminal.c
        src/tui/terminal.h)
target_include_directories(dashboard PUBLIC src)
target_link_libraries(dashboard PUBLIC m)

add_executable(tui src/main.c)
target_link_libraries(tui PRIVATE dashboard)
