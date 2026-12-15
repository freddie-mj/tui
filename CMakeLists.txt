cmake_minimum_required(VERSION 4.4)
project(tui C)

set(CMAKE_C_STANDARD 23)
add_compile_options(-Wall -Wextra -g -fsanitize=address,undefined)
add_link_options(-fsanitize=address,undefined)

set(CALENDAR_SYNC_SCRIPT "${CMAKE_SOURCE_DIR}/sync/calendar_sync.py" CACHE FILEPATH "What keeps the calendar in step with Google")

# Everything but main(), so that the tests can use it too
add_library(dashboard STATIC
        src/animals.c
        src/animals.h
        src/app.c
        src/app.h
        src/calendar.c
        src/calendar.h
        src/calendar_sync.c
        src/calendar_sync.h
        src/date.c
        src/date.h
        src/files.c
        src/files.h
        src/header.c
        src/header.h
        src/hours.c
        src/hours.h
        src/quotes.c
        src/quotes.h
        src/saver.c
        src/saver.h
        src/settings.c
        src/settings.h
        src/sky.c
        src/sky.h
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
        src/visitors.c
        src/visitors.h
        src/views/calendar_agenda.c
        src/views/calendar_agenda.h
        src/views/calendar_form.c
        src/views/calendar_form.h
        src/views/calendar_panel.c
        src/views/calendar_panel.h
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
target_compile_definitions(dashboard PUBLIC CALENDAR_SYNC_SCRIPT="${CALENDAR_SYNC_SCRIPT}")
target_link_libraries(dashboard PUBLIC m sqlite3)

add_executable(tui src/main.c)
target_link_libraries(tui PRIVATE dashboard)

enable_testing()
foreach(name calendar quotes saver splash themes)
    add_executable(${name}_test tests/${name}_test.c)
    target_link_libraries(${name}_test PRIVATE dashboard)
    add_test(NAME ${name} COMMAND ${name}_test)
endforeach()
add_test(NAME calendar_sync COMMAND python3 ${CMAKE_SOURCE_DIR}/sync/test_calendar_sync.py)
