ok_add_executable(
  OpenKneeboard-App-FUI
  WIN32
  RUNTIME_EXE
  app.manifest app.rc

  main.cpp
)

target_link_libraries(
  OpenKneeboard-App-FUI
  PRIVATE
  OpenKneeboard-App-Common
)


find_package(Boost CONFIG REQUIRED COMPONENTS container)
find_package(fredemmott-gui CONFIG REQUIRED)
target_link_libraries(OpenKneeboard-App-FUI PRIVATE fredemmott-gui::fredemmott-gui)