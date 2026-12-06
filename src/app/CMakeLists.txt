find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Multimedia Svg)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(APP_SOURCES
  AppSettings.cpp AppSettings.h EmulatorController.cpp EmulatorController.h MainWindow.cpp MainWindow.h
  kit/IconData.h kit/Theme.cpp kit/Theme.h kit/Widgets.cpp kit/Widgets.h
  pages/Pages.h pages/PlayPage.cpp pages/DebuggerPage.cpp pages/VideoAudioPages.cpp pages/SettingsPage.cpp
  resources.qrc)

add_library(pixelboy_ui STATIC ${APP_SOURCES})
target_link_libraries(pixelboy_ui PUBLIC pixelboy_core pixelboy_theme Qt6::Widgets Qt6::Multimedia Qt6::Svg)
target_include_directories(pixelboy_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(pixelboy_ui PUBLIC PIXELBOY_VERSION="${PROJECT_VERSION}" QT_NO_KEYWORDS_DISABLED)
target_compile_options(pixelboy_ui PRIVATE ${PIXELBOY_UI_WARNINGS})
if(WIN32)
  target_link_libraries(pixelboy_ui PUBLIC dwmapi)
  target_compile_definitions(pixelboy_ui PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if(WIN32)
  set(APP_ICON ${CMAKE_CURRENT_SOURCE_DIR}/pixelboy.rc)
endif()
add_executable(pixelboy WIN32 main.cpp ${APP_ICON})
target_link_libraries(pixelboy PRIVATE pixelboy_ui)
target_compile_options(pixelboy PRIVATE ${PIXELBOY_UI_WARNINGS})
