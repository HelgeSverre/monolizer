cmake_minimum_required(VERSION 3.15)
project(monolizer VERSION 0.4.0 LANGUAGES C CXX)

# The finished plugin bundles are copied here after each build. The build
# directory keeps the intermediate files, the tests and the tools.
set(MONOLIZER_OUTPUT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/output" CACHE PATH
    "Directory that receives the finished VST3, CLAP, LV2 and Audio Unit bundles")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MONOLIZER_BUILD_PLUGIN "Build the DPF plugin bundles" ON)
# The standalone programs are development tools: the plugin as a program, the
# preview for `just ui`, and the capture build for `just screenshots`. They
# need an audio backend on the build machine. A release build turns them off.
option(MONOLIZER_BUILD_STANDALONE "Build the standalone, preview and capture programs" ON)
set(MONOLIZER_DPF_DIR "" CACHE PATH "Existing DPF source tree; empty fetches the pinned revision")

if(MONOLIZER_BUILD_PLUGIN)
    find_package(Python3 COMPONENTS Interpreter REQUIRED)

    if(MONOLIZER_DPF_DIR)
        if(NOT EXISTS "${MONOLIZER_DPF_DIR}/CMakeLists.txt")
            message(FATAL_ERROR "MONOLIZER_DPF_DIR does not contain a DPF source tree")
        endif()
        add_subdirectory("${MONOLIZER_DPF_DIR}" "${CMAKE_BINARY_DIR}/_deps/dpf-build")
    else()
        include(FetchContent)
        FetchContent_Declare(
            dpf
            GIT_REPOSITORY https://github.com/DISTRHO/DPF.git
            GIT_TAG 4238e1c7f0351bbe488d79f0899c540543ac7583
            GIT_PROGRESS TRUE
        )
        set(FETCHCONTENT_UPDATES_DISCONNECTED ON)
        FetchContent_MakeAvailable(dpf)
        # The patches are text replacements. The macOS ones change files
        # that other platforms do not compile.
        execute_process(
            COMMAND "${Python3_EXECUTABLE}"
                    "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_dpf.py"
                    "${DPF_ROOT_DIR}"
            RESULT_VARIABLE _patch_dpf_result
        )
        if(NOT _patch_dpf_result EQUAL 0)
            message(FATAL_ERROR "Failed to patch the DPF sources")
        endif()
    endif()

    # The pinned DPF CMake helper passes false options as generator-expression
    # strings, which makes CMake treat them as true during configuration. Create
    # the native UI target first so unused file-browser and WebView code is not
    # compiled into the plugin.
    dpf__add_dgl_opengl(TRUE FALSE FALSE)

    # On macOS, DGL's pugl.mm defines Objective-C classes whose names include
    # DISTRHO_MACOS_NAMESPACE_TIME (defaulting to __apple_build_version__).
    # Another DPF plugin in the same host, built with the same compiler, would
    # define the same class names. Compile pugl.mm with a prefix of this
    # plugin.
    if(APPLE)
        get_target_property(_dgl_sources dgl-opengl SOURCES)
        list(REMOVE_ITEM _dgl_sources "${DPF_ROOT_DIR}/dgl/src/pugl.mm")
        set_target_properties(dgl-opengl PROPERTIES SOURCES "${_dgl_sources}")

        dpf__add_static_library(dgl-pugl-monolizer STATIC
            "${DPF_ROOT_DIR}/dgl/src/pugl.mm")
        target_include_directories(dgl-pugl-monolizer PRIVATE
            "${DPF_ROOT_DIR}/dgl"
            "${DPF_ROOT_DIR}/dgl/src/pugl-upstream/include"
            "${OPENGL_INCLUDE_DIR}")
        target_compile_definitions(dgl-pugl-monolizer PRIVATE
            "GL_SILENCE_DEPRECATION"
            "DISTRHO_MACOS_NAMESPACE_TIME=Monolizer")
        target_link_libraries(dgl-pugl-monolizer PRIVATE
            dgl-opengl-definitions
            dgl-system-libs
            "${OPENGL_gl_LIBRARY}")
    endif()

    set(MONOLIZER_UI_RESOURCE_DIR "${CMAKE_BINARY_DIR}/generated/monolizer-ui")
    set(MONOLIZER_UI_RESOURCE_CPP
        "${MONOLIZER_UI_RESOURCE_DIR}/MonolizerUIResources.cpp")
    set(MONOLIZER_UI_RESOURCE_HPP
        "${MONOLIZER_UI_RESOURCE_DIR}/MonolizerUIResources.hpp")
    add_custom_command(
        OUTPUT "${MONOLIZER_UI_RESOURCE_CPP}" "${MONOLIZER_UI_RESOURCE_HPP}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${MONOLIZER_UI_RESOURCE_DIR}"
        COMMAND "${Python3_EXECUTABLE}"
                "${DPF_ROOT_DIR}/utils/res2c.py"
                MonolizerUIResources
                "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui/runtime"
                "${MONOLIZER_UI_RESOURCE_DIR}"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui/runtime/ui-regular.ttf"
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/ui/runtime/ui-bold.ttf"
            "${DPF_ROOT_DIR}/utils/res2c.py"
        VERBATIM
    )

    # One DPF plugin target with the sources and settings of Monolizer.
    function(monolizer_add_plugin name)
        dpf_add_plugin("${name}"
            TARGETS ${ARGN}
            FORCE_NATIVE_AUDIO_FALLBACK
            UI_TYPE opengl
            FILES_DSP
                plugin/MonolizerPlugin.cpp
            FILES_UI
                plugin/MonolizerUI.cpp
                "${MONOLIZER_UI_RESOURCE_CPP}"
        )
        # DPF requires PUBLIC usage requirements so they reach every format target.
        target_include_directories("${name}" PUBLIC
            "${CMAKE_CURRENT_SOURCE_DIR}/plugin"
            "${CMAKE_CURRENT_SOURCE_DIR}/dsp"
            "${MONOLIZER_UI_RESOURCE_DIR}"
        )
        if(APPLE)
            target_link_libraries("${name}-ui" PUBLIC dgl-pugl-monolizer)
        endif()
    endfunction()

    set(MONOLIZER_PLUGIN_TARGETS vst3 clap lv2 au)
    if(MONOLIZER_BUILD_STANDALONE)
        list(INSERT MONOLIZER_PLUGIN_TARGETS 0 jack)
    endif()
    monolizer_add_plugin(Monolizer ${MONOLIZER_PLUGIN_TARGETS})

    if(MONOLIZER_BUILD_STANDALONE)
        # Audible native preview for `just ui`. It plays a built-in test
        # signal. The released formats never compile the signal generator.
        monolizer_add_plugin(MonolizerPreview jack)
        target_compile_definitions(MonolizerPreview-dsp PRIVATE MONOLIZER_PREVIEW=1)

        # Screenshot build for `just screenshots`. The UI writes each of its
        # states to an image file and quits. The target is silent.
        monolizer_add_plugin(MonolizerCapture jack)
        target_compile_definitions(MonolizerCapture-dsp PRIVATE
            MONOLIZER_PREVIEW=1 MONOLIZER_PREVIEW_SILENT=1)
        target_compile_definitions(MonolizerCapture-ui PRIVATE
            MONOLIZER_UI_CAPTURE=1)
    endif()

    if(APPLE)
        find_program(MONOLIZER_PLUTIL_EXECUTABLE plutil)
        find_program(MONOLIZER_CODESIGN_EXECUTABLE codesign)
        if(NOT MONOLIZER_PLUTIL_EXECUTABLE OR NOT MONOLIZER_CODESIGN_EXECUTABLE)
            message(FATAL_ERROR "The macOS plugin build requires plutil and codesign")
        endif()
    endif()

    # Finish one plugin format after its link step and copy the result to
    # MONOLIZER_OUTPUT_DIR. `format` is vst3, clap or au.
    #
    # On macOS every format is a bundle directory, and the bundle gets an
    # ad-hoc signature before the copy. DPF adds broad network and file access
    # to every generated Audio Unit plist. This plugin uses neither, so the
    # declaration is removed before signing. On other systems a VST3 is a
    # directory and a CLAP is one file.
    function(monolizer_finish_format name format)
        set(target "${name}-${format}")
        if(NOT TARGET "${target}")
            return()
        endif()
        if(format STREQUAL "au")
            set(bundle "${name}.component")
        else()
            set(bundle "${name}.${format}")
        endif()
        set(built "${CMAKE_BINARY_DIR}/bin/${bundle}")
        set(finished "${MONOLIZER_OUTPUT_DIR}/${bundle}")

        if(APPLE)
            if(format STREQUAL "au")
                add_custom_command(TARGET "${target}" POST_BUILD
                    COMMAND "${MONOLIZER_PLUTIL_EXECUTABLE}" -remove
                            AudioComponents.0.resourceUsage
                            "${built}/Contents/Info.plist"
                    VERBATIM
                )
            endif()
            add_custom_command(TARGET "${target}" POST_BUILD
                COMMAND "${MONOLIZER_CODESIGN_EXECUTABLE}" --force --deep
                        --sign - --timestamp=none "${built}"
                VERBATIM
            )
        endif()

        if(APPLE OR format STREQUAL "vst3")
            add_custom_command(TARGET "${target}" POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E rm -rf "${finished}"
                COMMAND "${CMAKE_COMMAND}" -E copy_directory
                        "${built}" "${finished}"
                VERBATIM
            )
        else()
            add_custom_command(TARGET "${target}" POST_BUILD
                COMMAND "${CMAKE_COMMAND}" -E make_directory
                        "${MONOLIZER_OUTPUT_DIR}"
                COMMAND "${CMAKE_COMMAND}" -E copy
                        "$<TARGET_FILE:${target}>" "${MONOLIZER_OUTPUT_DIR}"
                VERBATIM
            )
        endif()
    endfunction()

    # An LV2 bundle is a directory with two binaries, the DSP module and the
    # UI module, and the Turtle files that DPF generates after the DSP module
    # links. Copy the directory when both modules are complete. The binaries
    # are plain shared libraries, so the bundle needs no signature of its own.
    function(monolizer_finish_lv2 name)
        if(NOT TARGET "${name}-lv2")
            return()
        endif()
        set(modules "${name}-lv2")
        if(TARGET "${name}-lv2-ui")
            list(APPEND modules "${name}-lv2-ui")
        endif()
        add_custom_target("${name}-lv2-output" ALL
            COMMAND "${CMAKE_COMMAND}" -E rm -rf
                    "${MONOLIZER_OUTPUT_DIR}/${name}.lv2"
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                    "${CMAKE_BINARY_DIR}/bin/${name}.lv2"
                    "${MONOLIZER_OUTPUT_DIR}/${name}.lv2"
            DEPENDS ${modules}
            COMMENT "Copy ${name}.lv2 to the output directory"
            VERBATIM
        )
    endfunction()

    foreach(format vst3 clap au)
        monolizer_finish_format(Monolizer "${format}")
    endforeach()
    monolizer_finish_lv2(Monolizer)
endif()

include(CTest)
if(BUILD_TESTING)
    # One test program per area. None of them needs DPF.
    foreach(area width_filter linear_phase dsp parameter ui_model ui_display)
        add_executable("monolizer-${area}-test" "tests/${area}_test.cpp")
        target_include_directories("monolizer-${area}-test" PRIVATE plugin dsp tests)
        add_test(NAME "monolizer-${area}" COMMAND "monolizer-${area}-test")
    endforeach()
endif()
