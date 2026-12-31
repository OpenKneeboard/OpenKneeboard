ok_add_executable(
  OpenKneeboard-App-FUI
  WIN32
  RUNTIME_EXE
  app.manifest app.rc

  main.cpp

  HelpPage.cpp
  HelpPage.hpp
  MainWindow.cpp
  MainWindow.hpp
  SettingsPage.cpp
  SettingsPage.hpp
  TabPage.cpp
  TabPage.hpp
  ViewKeys.hpp
)

target_link_libraries(
  OpenKneeboard-App-FUI
  PRIVATE
  OpenKneeboard-App-Common
)
# Suppress the following as we're primarily interoperating with win32 APIs and C++ unicode types are a bit of a moving target
#
#   The wchar_t versions of the ICU headers are no longer being updated, please use the char16_t based header icu.h instead; see https://go.microsoft.com/fwlink/?linkid=851033 for more info. To suppress this warning, define the macro SUPPRESS_LEGACY_ICU_HEADER_WARNINGS before including this header.
target_compile_definitions(
  OpenKneeboard-App-FUI
  PRIVATE
  SUPPRESS_LEGACY_ICU_HEADER_WARNINGS
)


find_package(fredemmott-gui CONFIG REQUIRED)
target_link_libraries(OpenKneeboard-App-FUI PRIVATE fredemmott-gui::fredemmott-gui)