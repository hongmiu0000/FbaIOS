cmake_minimum_required(VERSION 3.20)
# FBA Online cho iOS (dựng từ mã bản PC: SDL2 + Dear ImGui + lõi FBNeo libretro).
#  - iOS:   cmake -G Xcode -DCMAKE_SYSTEM_NAME=iOS ... (xem .github/workflows/ios.yml)
#  - Linux: -DFBA_IOS_SIM=ON => chạy thử giao diện iOS trên máy Linux (không cần iPhone), để kiểm tra bố cục / phím ảo
project(FbaIOS C CXX)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  enable_language(OBJC OBJCXX)
endif()
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(FBA_IOS_SIM "Bản chạy thử giao diện iOS trên Linux" OFF)

set(IMGUI ${CMAKE_SOURCE_DIR}/third_party/imgui)
set(MINIZ ${CMAKE_SOURCE_DIR}/third_party/miniz)

set(SRC
  src/main.cpp
  src/app/util.cpp src/app/lobby.cpp src/app/room.cpp src/app/game.cpp src/app/gamedb.cpp
  src/app/http.cpp src/app/romcloud.cpp src/app/keys.cpp src/app/voice.cpp src/app/replay.cpp src/app/mp4export.cpp
  src/app/patches.cpp src/app/savepatch.cpp src/app/selfupdate.cpp src/app/romdata.cpp src/app/igshud.cpp src/app/rommatch.cpp src/app/aiscale.cpp
  src/ui/theme.cpp src/ui/avatar.cpp
  src/core/engine.cpp src/core/netplay.cpp src/core/plat.cpp
  src/ios/touchpad.cpp src/ios/skinstore.cpp
  ${IMGUI}/imgui.cpp ${IMGUI}/imgui_draw.cpp ${IMGUI}/imgui_tables.cpp ${IMGUI}/imgui_widgets.cpp
  ${IMGUI}/backends/imgui_impl_sdl2.cpp ${IMGUI}/backends/imgui_impl_sdlrenderer2.cpp
  ${MINIZ}/miniz.c
)
if(FBA_IOS_SIM)
  list(APPEND SRC src/ios/sim_plat.cpp)
else()
  list(APPEND SRC src/ios/ios_plat.mm)
endif()

# data/ nhúng vào app (ảnh giao diện, font, danh sách game, skin phím đi kèm)
enable_language(ASM)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB_RECURSE DATA_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/data/*)
set(PAK ${CMAKE_BINARY_DIR}/data.pak)
add_custom_command(OUTPUT ${PAK}
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/pack_data.py ${CMAKE_SOURCE_DIR}/data ${PAK}
  DEPENDS ${DATA_FILES} ${CMAKE_SOURCE_DIR}/tools/pack_data.py VERBATIM)
add_custom_target(datapak DEPENDS ${PAK})
configure_file(${CMAKE_SOURCE_DIR}/src/embed.S.in ${CMAKE_BINARY_DIR}/embed.S @ONLY)
list(APPEND SRC ${CMAKE_BINARY_DIR}/embed.S)
set_source_files_properties(${CMAKE_BINARY_DIR}/embed.S PROPERTIES OBJECT_DEPENDS ${PAK})

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  # SDL2 + opus dựng sẵn (thư mục deps/ do workflow tạo)
  set(DEPS ${CMAKE_SOURCE_DIR}/deps)
  add_executable(FbaOnline MACOSX_BUNDLE ${SRC})
  target_compile_definitions(FbaOnline PRIVATE FBA_IOS=1)
  target_include_directories(FbaOnline PRIVATE src ${IMGUI} ${IMGUI}/backends ${MINIZ} ${DEPS}/include/SDL2 ${DEPS}/include)
  target_link_libraries(FbaOnline PRIVATE ${DEPS}/lib/libSDL2.a ${DEPS}/lib/libopus.a
    "-framework Foundation" "-framework UIKit" "-framework CoreGraphics" "-framework QuartzCore" "-framework Metal"
    "-framework OpenGLES" "-framework AVFoundation" "-framework AudioToolbox" "-framework CoreAudio" "-framework CoreMotion"
    "-framework GameController" "-framework CoreHaptics" "-framework CoreBluetooth" "-framework CoreFoundation" "-framework Security"
    "-framework UniformTypeIdentifiers" iconv)
  set_target_properties(FbaOnline PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/ios/Info.plist
    XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "com.fba.online"
    XCODE_ATTRIBUTE_IPHONEOS_DEPLOYMENT_TARGET "14.0"
    XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
    XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO"
    XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO"
    XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC "YES"
    XCODE_ATTRIBUTE_GCC_OPTIMIZATION_LEVEL "s"
    XCODE_ATTRIBUTE_ENABLE_BITCODE "NO"
    XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path/Frameworks")
  set_source_files_properties(src/ios/ios_plat.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
  set_source_files_properties(src/app/aiscale.cpp PROPERTIES COMPILE_OPTIONS "-O3;-ffast-math")
else()
  find_package(SDL2 REQUIRED)
  add_executable(FbaOnline ${SRC})
  target_compile_definitions(FbaOnline PRIVATE FBA_IOS=1 FBA_IOS_SIM=1)
  target_include_directories(FbaOnline PRIVATE src ${IMGUI} ${IMGUI}/backends ${MINIZ} ${SDL2_INCLUDE_DIRS} ${OPUS_INCLUDE})
  target_link_libraries(FbaOnline PRIVATE ${SDL2_LIBRARIES} ${OPUS_LIB} dl pthread)
endif()
add_dependencies(FbaOnline datapak)
