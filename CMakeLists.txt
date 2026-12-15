cmake_minimum_required(VERSION 4.4)
project(tui C)

set(CMAKE_C_STANDARD 23)
add_compile_options(-Wall -Wextra -g -fsanitize=address,undefined)
add_link_options(-fsanitize=address,undefined)

add_library(dashboard STATIC
        src/app.c
        src/app.h
        src/date.c
        src/date.h
        src/files.c
        src/files.h
        src/header.c
        src/header.h
        src/settings.c
        src/settings.h
        src/splash.c
        src/splash.h
        src/text_field.c
        src/text_field.h
        src/theme.c
        src/theme.h
        src/themes/afterglow.c
        src/themes/ephemeris.c
        src/themes/themes.h
        src/todo.c
        src/todo.h
        src/tui/glyphs.c
        src/tui/glyphs.h
        src/tui/input.c
        src/tui/input.h
        src/tui/paint.c
        src/tui/paint.h
        src/tui/screen.c
        src/tui/screen.h
        src/tui/terminal.c
        src/tui/terminal.h
        src/views/calendar_view.c
        src/views/calendar_view.h
        src/views/quote_view.c
        src/views/quote_view.h
        src/views/rows.c
        src/views/rows.h
        src/views/todo_view.c
        src/views/todo_view.h
        src/views/view.h)
target_include_directories(dashboard PUBLIC src)
target_link_libraries(dashboard PUBLIC m)

add_executable(tui src/main.c)
target_link_libraries(tui PRIVATE dashboard)
