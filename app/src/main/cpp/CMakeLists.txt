cmake_minimum_required(VERSION 3.22.1)
project(morcego CXX C)
find_package(OpenXR REQUIRED CONFIG)
add_library(morcego SHARED main.cpp hud.cpp ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
target_include_directories(morcego PRIVATE ${ANDROID_NDK}/sources/android/native_app_glue)
target_compile_options(morcego PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
target_link_libraries(morcego OpenXR::openxr_loader android log EGL GLESv3)
# Sem isto o linker joga fora a entrada da NativeActivity
target_link_options(morcego PRIVATE -u ANativeActivity_onCreate)
