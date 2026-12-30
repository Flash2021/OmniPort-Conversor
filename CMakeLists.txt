# Gerado por roteiros/separar_cmake.py. Compila um jogo convertido so com a base:
#   cmake -S conversor_generico -B BUILD -G Ninja -DJOGO=PASTA/final -DNOME_EXE=MeuJogo -DCMAKE_BUILD_TYPE=Release
cmake_minimum_required(VERSION 3.21)
if(NOT DEFINED CMAKE_PROJECT_INCLUDE) # nivel do processador e contas sem multiplica-e-soma (a fisica depende disso)
    set(CMAKE_PROJECT_INCLUDE "${CMAKE_CURRENT_LIST_DIR}/cmake/PX21_cpu_dispatch_v15.cmake" CACHE STRING "")
endif()
project(JogoPC LANGUAGES C CXX)
set(JOGO "" CACHE PATH "pasta final/ feita pelo converter.py")
set(NOME_EXE "jogo" CACHE STRING "nome do executavel")
option(MESMO_MOTOR "jogo do mesmo motor do Ben 10 (usa mesmo_motor/)" ON)
set(TERCEIROS "${CMAKE_CURRENT_SOURCE_DIR}/terceiros" CACHE PATH "SDK da AMD e cabecalhos (opcionais)")
if(NOT EXISTS "${JOGO}/ps2_recompiled_functions.h")
    message(FATAL_ERROR "Falta -DJOGO=PASTA/final (feita pelo converter.py)")
endif()
if(MESMO_MOTOR)
    set(PX21_MOTOR mesmo_motor)
endif()
set(PX21_INCLUI "${JOGO}" "${JOGO}/enderecos")
foreach(p sistema runtime ${PX21_MOTOR}) # a ordem importa
    foreach(d include src/lib src/lib/Kernel)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${p}/${d}")
            list(APPEND PX21_INCLUI "${CMAKE_CURRENT_SOURCE_DIR}/${p}/${d}")
        endif()
    endforeach()
    file(GLOB_RECURSE x CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${p}/src/lib/*.cpp")
    list(APPEND PX21_FONTES ${x})
endforeach()
list(FILTER PX21_FONTES EXCLUDE REGEX "/PX21_cpu_[a-z0-9]+_v15|ps2_android_runtime")
if(MESMO_MOTOR) # o motor traz os dele, que sabem dos menus do jogo
    list(FILTER PX21_FONTES EXCLUDE REGEX "/px21_(saves|controle)_pc\\.cpp$")
endif()
find_package(Threads REQUIRED)
add_library(ps2_iop STATIC iop/src/ps2_path.cpp iop/src/iop_subsystem.cpp iop/src/px21_disco_pc.cpp)
target_compile_features(ps2_iop PUBLIC cxx_std_20)
target_include_directories(ps2_iop PUBLIC iop/include PRIVATE iop/src)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(PS2X_ENABLE_RUNNER_UNITY_BUILD "Build ps2EntryRunner with CMake unity build" OFF) # V80zs: funcoes do jogo tem ajudantes com o mesmo nome em arquivos diferentes
set(PS2X_RUNNER_UNITY_BUILD_BATCH_SIZE 32 CACHE STRING "Unity build batch size for ps2EntryRunner")
option(PS2X_ENABLE_RUNNER_PCH "Precompile the heavy runtime headers for ps2EntryRunner" ON)
option(PX21_CTX_RESTRICT_V77 "PX21 V77: ctx __restrict nas funcoes recompiladas" ON) # OFF = como antes
option(PS2X_ENABLE_SCCACHE "Use sccache as compiler launcher when available" ON)

option(PS2X_ENABLE_RUNTIME_LOGS "Enable PS2 runtime logs" OFF) # PX21 V80pn: desligado (custo em todo o codigo)
option(PS2X_ENABLE_AGRESSIVE_LOGS "Enable very verbose/agressive PS2 runtime logs" OFF) # PX21 V80pn: desligado (guarda de log em 180 funcoes do jogo)
option(PS2X_ENABLE_IOP_RPC_TRACE "Log unhandled IOP/SIF RPC trace suggestions" OFF) # PX21 V80pn: desligado
option(PS2X_STRICT_RETURN_DIAGNOSTICS "Route generated JR $ra returns through runtime branch diagnostics" OFF)
# PX21 V80pn (etapa 17): o GCC do Ubuntu liga por padrao protecoes que custam em toda funcao (-fstack-protector-strong,
# -fcf-protection=full, -fstack-clash-protection, _FORTIFY_SOURCE=3). Nao mudam nenhum resultado (so verificacoes); desligadas no
# runtime e no codigo do jogo. PX21_PROTECOES_GCC=ON volta.
option(PX21_PROTECOES_GCC "PX21 V80pn: manter as protecoes padrao do GCC (stack protector, CET, FORTIFY)" OFF)
if(NOT PX21_PROTECOES_GCC AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-fno-stack-protector -fcf-protection=none -fno-stack-clash-protection -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0)
endif()
option(PS2X_SHOW_WINDOWS_CONSOLE "Show a console window for ps2EntryRunner on Windows release builds" ON)

if(PS2X_ENABLE_SCCACHE)
    find_program(PS2X_SCCACHE_PROGRAM sccache)

    if(PS2X_SCCACHE_PROGRAM)
        if(CMAKE_C_COMPILER)
            set(CMAKE_C_COMPILER_LAUNCHER "${PS2X_SCCACHE_PROGRAM}")
        endif()

        set(CMAKE_CXX_COMPILER_LAUNCHER "${PS2X_SCCACHE_PROGRAM}")
        message(STATUS "Using sccache: ${PS2X_SCCACHE_PROGRAM}")
    else()
        message(STATUS "sccache not found; continuing without compiler launcher")
    endif()
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/ReleaseMode.cmake")

set(PS2X_IS_VITA OFF)

if((CMAKE_C_COMPILER MATCHES "arm-vita-eabi") OR
    (CMAKE_CXX_COMPILER MATCHES "arm-vita-eabi"))
    set(PS2X_IS_VITA ON)
endif()

set(PS2X_IS_ANDROID OFF)

if(ANDROID)
    set(PS2X_IS_ANDROID ON)
endif()

option(PS2X_VITA_CREATE_PACKAGE "Create Vita eboot/vpk targets" ON)
set(PS2X_VITA_APP_NAME "PS2 Retro X" CACHE STRING "Display name for the Vita bubble")
set(PS2X_VITA_TITLEID "RANJ00001" CACHE STRING "9-character Vita title id")
set(PS2X_VITA_VERSION "01.00" CACHE STRING "Vita app version")
set(PS2X_DEFAULT_BOOT_ELF "" CACHE STRING "Guest ELF path passed directly to main() when argv is unavailable")

if(PS2X_IS_VITA)
    if(NOT DEFINED ENV{VITASDK})
        message(FATAL_ERROR "VITASDK is not defined. Configure inside the VitaSDK environment or pass the Vita toolchain file.")
    endif()

    set(PS2X_VITASDK "$ENV{VITASDK}")

    if(NOT EXISTS "${PS2X_VITASDK}/share/vita.cmake")
        message(FATAL_ERROR "Could not find vita.cmake under ${PS2X_VITASDK}/share.")
    endif()

    include("${PS2X_VITASDK}/share/vita.cmake" REQUIRED)
else()
    include(FetchContent)
    set(FETCHCONTENT_QUIET FALSE)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)

    if(PS2X_IS_ANDROID)
        set(PLATFORM "Android" CACHE STRING "" FORCE)
    endif()

    FetchContent_Declare(
        raylib
        GIT_REPOSITORY "https://github.com/raysan5/raylib.git"
        GIT_TAG "5.5" # we will migrate to 4.2.0 later, trust me it will be better
        GIT_PROGRESS TRUE
    )
    FetchContent_MakeAvailable(raylib)

    # PX21 V80yg (etapa 21): mimalloc (Microsoft, licenca MIT) para as reservas de memoria do C++: o malloc do sistema
    # brigava por trava entre as threads (~2 ms de CPU por quadro somando as threads na luta). So a biblioteca estatica.
    set(MI_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(MI_BUILD_OBJECT OFF CACHE BOOL "" FORCE)
    set(MI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(MI_OVERRIDE OFF CACHE BOOL "" FORCE)
    set(MI_INSTALL_TOPLEVEL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        mimalloc
        GIT_REPOSITORY "https://github.com/microsoft/mimalloc.git"
        GIT_TAG "v2.1.7"
        GIT_SHALLOW TRUE
    )
    FetchContent_MakeAvailable(mimalloc)

endif()

add_library(ps2_host_backend INTERFACE)

set(PS2X_DEFAULT_BOOT_ELF_DEFINE "")

if(PS2X_DEFAULT_BOOT_ELF)
    set(PS2X_DEFAULT_BOOT_ELF_DEFINE "${PS2X_DEFAULT_BOOT_ELF}")
    string(REPLACE "\\" "\\\\" PS2X_DEFAULT_BOOT_ELF_DEFINE "${PS2X_DEFAULT_BOOT_ELF_DEFINE}")
    string(REPLACE "\"" "\\\"" PS2X_DEFAULT_BOOT_ELF_DEFINE "${PS2X_DEFAULT_BOOT_ELF_DEFINE}")
endif()

if(PS2X_IS_VITA)
    set(PS2X_VITA_PREFIX "${PS2X_VITASDK}/arm-vita-eabi")
    set(PS2X_VITA_EXTRA_INCLUDE_DIRS "" CACHE STRING "Extra include directories for Vita host dependencies")
    set(PS2X_VITA_LIBRARY_DIR "${PS2X_VITA_PREFIX}/lib")
    set(PS2X_VITA_REQUIRED_LIBRARY_NAMES
        raylib
        SDL2
        OpenSLES
        taihen_stub
        SceAppMgr_stub
        SceCtrl_stub
        SceGxm_stub
        SceCommonDialog_stub
        SceLibKernel_stub
        SceAudio_stub
        SceTouch_stub
        SceHid_stub
        SceMotion_stub
        SceSysmodule_stub
        SceIofilemgr_stub
        SceNetCtl_stub
        SceNet_stub
        SceDisplay_stub
        SceAppUtil_stub
        SceAudioIn_stub
        ScePower_stub
        SceProcessmgr_stub
        SceIme_stub
        libIMGEGL_stub_weak
        libgpu_es4_ext_stub_weak
        libGLESv2_stub_weak
        libGL_stub_weak
        libGLESv1_CM_stub_weak
    )

    set(PS2X_VITA_INCLUDE_DIRS
        "${PS2X_VITA_PREFIX}/include"
    )

    foreach(PS2X_VITA_OPTIONAL_INCLUDE_DIR IN ITEMS
        "${PS2X_VITA_PREFIX}/include/raylib"
        "${PS2X_VITA_PREFIX}/include/SDL2")
        if(EXISTS "${PS2X_VITA_OPTIONAL_INCLUDE_DIR}")
            list(APPEND PS2X_VITA_INCLUDE_DIRS "${PS2X_VITA_OPTIONAL_INCLUDE_DIR}")
        endif()
    endforeach()

    if(PS2X_VITA_EXTRA_INCLUDE_DIRS)
        list(APPEND PS2X_VITA_INCLUDE_DIRS ${PS2X_VITA_EXTRA_INCLUDE_DIRS})
    endif()

    if(NOT EXISTS "${PS2X_VITA_PREFIX}/include/SDL2/SDL.h")
        message(FATAL_ERROR
            "Missing SDL2 headers under ${PS2X_VITA_PREFIX}/include/SDL2. "
            "Quenom/raylib-5.5-vita requires SDL2 with PVR support installed into VitaSDK.")
    endif()

    if(NOT EXISTS "${PS2X_VITA_LIBRARY_DIR}")
        message(FATAL_ERROR "Missing Vita library directory: ${PS2X_VITA_LIBRARY_DIR}")
    endif()

    function(ps2x_find_vita_library out_var library_name)
        string(MAKE_C_IDENTIFIER "${library_name}" library_id)
        set(cache_var "PS2X_VITA_LIB_${library_id}")

        find_library(${cache_var}
            NAMES "${library_name}" "${library_name}.a" "lib${library_name}.a"
            PATHS "${PS2X_VITA_LIBRARY_DIR}"
            NO_DEFAULT_PATH
        )

        if(NOT ${cache_var})
            message(FATAL_ERROR
                "Could not find Vita library '${library_name}' under ${PS2X_VITA_LIBRARY_DIR}. "
                "Install Quenom/raylib-5.5-vita and its SDL2/PVR dependencies into VitaSDK first.")
        endif()

        set(${out_var} "${${cache_var}}" PARENT_SCOPE)
    endfunction()

    set(PS2X_VITA_RESOLVED_LIBRARIES "")

    foreach(PS2X_VITA_LIBRARY_NAME IN LISTS PS2X_VITA_REQUIRED_LIBRARY_NAMES)
        ps2x_find_vita_library(PS2X_VITA_LIBRARY_PATH "${PS2X_VITA_LIBRARY_NAME}")
        list(APPEND PS2X_VITA_RESOLVED_LIBRARIES "${PS2X_VITA_LIBRARY_PATH}")
    endforeach()

    target_compile_definitions(ps2_host_backend INTERFACE PLATFORM_VITA)
    target_include_directories(ps2_host_backend INTERFACE ${PS2X_VITA_INCLUDE_DIRS})
    target_link_libraries(ps2_host_backend INTERFACE
        ${PS2X_VITA_RESOLVED_LIBRARIES}
        m
        c
        pthread
    )
else()
    target_link_libraries(ps2_host_backend INTERFACE raylib)

    if(PS2X_IS_ANDROID)
        target_link_libraries(ps2_host_backend INTERFACE log android)
    endif()
endif()

if(PS2X_IS_ANDROID)
    set(PS2X_ENABLE_FFMPEG_DEFAULT OFF)
else()
    set(PS2X_ENABLE_FFMPEG_DEFAULT ON)
endif()

option(PS2X_ENABLE_FFMPEG "Enable FFmpeg-backed MPEG video decoding" ${PS2X_ENABLE_FFMPEG_DEFAULT})

if(NOT PS2X_ENABLE_FFMPEG)
    message(STATUS "FFmpeg disabled; MPEG video decode falls back to stub frames")
    add_library(ffmpeg INTERFACE)
elseif(WIN32 AND NOT MINGW) # V81w: o MinGW usa o FFmpeg enxuto nosso, pelo pkg-config
    include(ExternalProject)

    set(FFMPEG_PREBUILT_TAG "n7.1-241205")
    set(FFMPEG_PREBUILT_URL
        "https://github.com/System233/ffmpeg-msvc-prebuilt/releases/download/${FFMPEG_PREBUILT_TAG}/ffmpeg-${FFMPEG_PREBUILT_TAG}-lgpl-amd64-shared.zip")

    set(FFMPEG_PREFIX_DIR "${CMAKE_BINARY_DIR}/ThirdParty/ffmpeg-prefix")
    set(FFMPEG_SOURCE_DIR "${FFMPEG_PREFIX_DIR}/src/ffmpeg_external")
    set(FFMPEG_INCLUDE_DIR "${FFMPEG_SOURCE_DIR}/include")
    set(FFMPEG_LIB_DIR "${FFMPEG_SOURCE_DIR}/bin")
    set(FFMPEG_BIN_DIR "${FFMPEG_SOURCE_DIR}/bin")

    ExternalProject_Add(ffmpeg_external
        URL "${FFMPEG_PREBUILT_URL}"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        PREFIX "${FFMPEG_PREFIX_DIR}"
        CONFIGURE_COMMAND ""
        BUILD_COMMAND ""
        INSTALL_COMMAND ""
        BUILD_BYPRODUCTS
        "${FFMPEG_LIB_DIR}/avcodec.lib"
        "${FFMPEG_LIB_DIR}/avformat.lib"
        "${FFMPEG_LIB_DIR}/avutil.lib"
        "${FFMPEG_LIB_DIR}/swresample.lib"
        "${FFMPEG_LIB_DIR}/swscale.lib"
    )

    # Link against the import libraries shipped with the Windows DLLs.
    add_library(ffmpeg_avcodec STATIC IMPORTED GLOBAL)
    set_target_properties(ffmpeg_avcodec PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/avcodec.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
    )
    add_dependencies(ffmpeg_avcodec ffmpeg_external)

    add_library(ffmpeg_avformat STATIC IMPORTED GLOBAL)
    set_target_properties(ffmpeg_avformat PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/avformat.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
    )
    add_dependencies(ffmpeg_avformat ffmpeg_external)

    add_library(ffmpeg_avutil STATIC IMPORTED GLOBAL)
    set_target_properties(ffmpeg_avutil PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/avutil.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
    )
    add_dependencies(ffmpeg_avutil ffmpeg_external)

    add_library(ffmpeg_swresample STATIC IMPORTED GLOBAL)
    set_target_properties(ffmpeg_swresample PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/swresample.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
    )
    add_dependencies(ffmpeg_swresample ffmpeg_external)

    add_library(ffmpeg_swscale STATIC IMPORTED GLOBAL)
    set_target_properties(ffmpeg_swscale PROPERTIES
        IMPORTED_LOCATION "${FFMPEG_LIB_DIR}/swscale.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${FFMPEG_INCLUDE_DIR}"
    )
    add_dependencies(ffmpeg_swscale ffmpeg_external)

    add_library(ffmpeg INTERFACE)
    target_link_libraries(ffmpeg INTERFACE
        ffmpeg_avcodec
        ffmpeg_avformat
        ffmpeg_avutil
        ffmpeg_swresample
        ffmpeg_swscale
        bcrypt
        secur32
        ws2_32
        user32
        advapi32
        ole32
        shell32
    )

    set(PS2X_FFMPEG_BIN_DIR "${FFMPEG_BIN_DIR}" CACHE INTERNAL "Directory containing FFmpeg runtime DLLs")
    set(PS2X_COPY_FFMPEG_DLLS_SCRIPT
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/CopyFfmpegDlls.cmake"
        CACHE INTERNAL
        "Script used to stage FFmpeg runtime DLLs beside executables")
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET GLOBAL
        libavcodec
        libavformat
        libavutil
        libswresample
        libswscale # a base ainda tem o video do PS2 (MPEG.cpp), que o Ben 10 nao usa
    )

    add_library(ffmpeg INTERFACE)
    target_link_libraries(ffmpeg INTERFACE PkgConfig::FFMPEG)
endif()

function(ps2x_stage_ffmpeg_runtime_dlls target_name)
    if(NOT WIN32)
        return()
    endif()

    if(NOT PS2X_FFMPEG_BIN_DIR OR NOT PS2X_COPY_FFMPEG_DLLS_SCRIPT)
        return()
    endif()

    if(TARGET ffmpeg_external)
        add_dependencies(${target_name} ffmpeg_external)
    endif()

    add_custom_command(
        TARGET ${target_name} POST_BUILD
        COMMAND "${CMAKE_COMMAND}"
        "-Dsource_dir=${PS2X_FFMPEG_BIN_DIR}"
        "-Ddest_dir=$<TARGET_FILE_DIR:${target_name}>"
        -P "${PS2X_COPY_FFMPEG_DLLS_SCRIPT}"
        VERBATIM
    )
endfunction()

add_library(ps2_runtime STATIC ${PX21_FONTES})

target_link_libraries(ps2_runtime PRIVATE ${CMAKE_DL_LIBS})
# PX21 V80wi: zstd dentro do executavel (pacotes de textura .pak); sem ele o jogo compila e so ignora os .pak
find_path(PX21_ZSTD_INC zstd.h)
find_library(PX21_ZSTD_LIB NAMES libzstd.a zstd_static zstd)
if(PX21_ZSTD_INC AND PX21_ZSTD_LIB)
    target_include_directories(ps2_runtime PRIVATE ${PX21_ZSTD_INC})
    target_compile_definitions(ps2_runtime PRIVATE PX21_TEM_ZSTD=1)
    target_link_libraries(ps2_runtime PRIVATE ${PX21_ZSTD_LIB})
endif()
# PX21 V80ps (etapa 9c): SDL2 opcional (janela propria, contexto GL/Vulkan, entrada). Sem ele: so o raylib (PX21_JANELA=sdl ignorado).
find_package(SDL2 QUIET)
if(SDL2_FOUND)
    if(TARGET SDL2::SDL2)
        target_link_libraries(ps2_runtime PRIVATE SDL2::SDL2)
    else()
        target_include_directories(ps2_runtime PRIVATE ${SDL2_INCLUDE_DIRS})
        target_link_libraries(ps2_runtime PRIVATE ${SDL2_LIBRARIES})
    endif()
    target_compile_definitions(ps2_runtime PRIVATE PX21_TEM_SDL2=1)
    message(STATUS "PX21 V80ps: SDL2 encontrado (janela SDL disponivel com PX21_JANELA=sdl)")
endif()
# PX21 V80qt (etapa 9b): Metal no Mac/iPhone/iPad (Objective-C++; shaders: shaderc -> SPIR-V -> SPIRV-Cross -> MSL)
if(APPLE)
    enable_language(OBJCXX)
    target_sources(ps2_runtime PRIVATE runtime/src/lib/gfx/px21_rhi_metal.mm)
    set_source_files_properties(runtime/src/lib/gfx/px21_rhi_metal.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc") # V80zp: o codigo conta com a contagem automatica de referencias
    target_link_libraries(ps2_runtime PRIVATE "-Wl,-weak_framework,MetalFX") # V80zp: fraco: o jogo ainda abre num macOS sem MetalFX
    target_link_libraries(ps2_runtime PRIVATE "-framework Metal" "-framework QuartzCore" "-framework Foundation" shaderc_shared spirv-cross-c-shared)
endif()
# PX21 V80qm (etapa 9b, passo d): Direct3D 11/12 no Windows (shaders: shaderc -> SPIR-V -> SPIRV-Cross -> HLSL -> D3DCompile)
if(WIN32)
    if(MINGW) # V81w: shaderc e SPIRV-Cross dentro do executavel (nenhuma DLL do compilador junto do jogo)
        target_link_libraries(ps2_runtime PRIVATE spirv-cross-c spirv-cross-reflect spirv-cross-cpp spirv-cross-msl spirv-cross-hlsl spirv-cross-glsl spirv-cross-util spirv-cross-core shaderc_combined
            d3d11 d3d12 dxgi d3dcompiler dxguid uuid bcrypt ole32 shell32 winmm)
    else()
        target_link_libraries(ps2_runtime PRIVATE d3d11 d3d12 dxgi d3dcompiler shaderc_shared spirv-cross-c-shared)
    endif()
    # PX21 V80zn: XeSS, XeSS-FG e XeLL no Direct3D 12 (so os cabecalhos; as DLLs da Intel sao abertas da pasta "bibliotecas")
    set(PX21_XESS_INC "${TERCEIROS}/cabecalhos/xess/inc")
    if(EXISTS "${PX21_XESS_INC}/xess_fg/xefg_swapchain_d3d12.h")
        list(APPEND PX21_DX12_DEF PX21_TEM_XESS12=1)
        list(APPEND PX21_DX12_INC "${PX21_XESS_INC}")
    endif()
    # PX21 V80zq: FSR 3.1/4 (DLLs oficiais da AMD, em "bibliotecas") e, com -DPX21_DLSS=ON, DLSS no Direct3D 12; o Direct3D 11 usa os mesmos pelo dispositivo auxiliar
    set(PX21_FFX4 "${TERCEIROS}/cabecalhos/ffx4/Kits/FidelityFX")
    if(EXISTS "${PX21_FFX4}/api/include/dx12/ffx_api_dx12.h")
        list(APPEND PX21_DX12_DEF PX21_TEM_FFX12=1)
        list(APPEND PX21_DX12_INC "${PX21_FFX4}/api/include" "${PX21_FFX4}/upscalers/include" "${PX21_FFX4}/framegeneration/include")
    endif()
    set(PX21_NGX "${TERCEIROS}/cabecalhos/ngx")
    if(PX21_DLSS AND MSVC AND EXISTS "${PX21_NGX}/lib/nvsdk_ngx_d.lib")
        list(APPEND PX21_DX12_DEF PX21_TEM_DLSS=1)
        list(APPEND PX21_DX12_INC "${PX21_NGX}/include")
        target_link_libraries(ps2_runtime PRIVATE "${PX21_NGX}/lib/nvsdk_ngx_d.lib")
    endif()
    if(PX21_DX12_DEF)
        set_source_files_properties(runtime/src/lib/gfx/px21_rhi_d3d12.cpp PROPERTIES COMPILE_DEFINITIONS "${PX21_DX12_DEF}" INCLUDE_DIRECTORIES "${PX21_DX12_INC}")
    endif()
endif()
# PX21 V80pt (etapa 9d): Vulkan + shaderc opcionais (GLSL -> SPIR-V em tempo de execucao). Sem eles: so OpenGL.
find_package(Vulkan QUIET)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(PX21_SHADERC QUIET shaderc)
endif()
if(MINGW AND EXISTS "${PX21_WIN_PRONTO}/include/vulkan/vulkan.h") # V81w: so os cabecalhos do Vulkan; o shaderc e o estatico de cima
    if(NOT TARGET Vulkan::Headers)
        add_library(Vulkan::Headers INTERFACE IMPORTED)
        set_target_properties(Vulkan::Headers PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "${PX21_WIN_PRONTO}/include")
    endif()
    set(Vulkan_FOUND TRUE)
    set(PX21_SHADERC_FOUND TRUE)
    set(PX21_SHADERC_LIBRARIES shaderc_combined)
    set(PX21_SHADERC_INCLUDE_DIRS "${PX21_WIN_PRONTO}/include")
endif()
if(Vulkan_FOUND AND PX21_SHADERC_FOUND)
    target_link_libraries(ps2_runtime PRIVATE Vulkan::Headers ${PX21_SHADERC_LIBRARIES}) # PX21 V80ui: so os cabecalhos; a biblioteca e aberta em tempo de execucao
    target_include_directories(ps2_runtime PRIVATE ${PX21_SHADERC_INCLUDE_DIRS})
    target_compile_definitions(ps2_runtime PRIVATE PX21_TEM_VULKAN=1)
    message(STATUS "PX21 V80pt: Vulkan ${Vulkan_VERSION} + shaderc encontrados (modulo Vulkan)")
    # PX21 V80zj: FSR 3.1 (AMD FidelityFX SDK 1.1.4, MIT): codigo da AMD intacto + shaders ja em SPIR-V. Sem a pasta: o jogo compila sem ele.
    set(PX21_FFX_SDK "${TERCEIROS}/ffx_sdk/v1.1.4/sdk" CACHE PATH "FidelityFX SDK 1.1.4 (pasta sdk)")
    set(PX21_FFX_LIGA "${CMAKE_CURRENT_SOURCE_DIR}/runtime/terceiros_ffx" CACHE PATH "ligacao PX21 do FSR 3.1")
    if(EXISTS "${PX21_FFX_SDK}/src/backends/vk/ffx_vk.cpp" AND EXISTS "${PX21_FFX_LIGA}/px21_fsr31_vk.cpp")
        add_library(px21_fsr31 STATIC ${PX21_FFX_SDK}/src/backends/vk/ffx_vk.cpp ${PX21_FFX_LIGA}/px21_fsr31_vk.cpp ${PX21_FFX_LIGA}/px21_fsr3_shaders.cpp
            ${PX21_FFX_LIGA}/px21_fg_vk.cpp ${PX21_FFX_LIGA}/px21_fg_shaders.cpp ${PX21_FFX_SDK}/src/components/frameinterpolation/ffx_frameinterpolation.cpp ${PX21_FFX_SDK}/src/components/opticalflow/ffx_opticalflow.cpp # V80zl
            ${PX21_FFX_SDK}/src/components/fsr3upscaler/ffx_fsr3upscaler.cpp ${PX21_FFX_SDK}/src/backends/shared/ffx_shader_blobs.cpp ${PX21_FFX_SDK}/src/shared/ffx_message.cpp
            ${PX21_FFX_SDK}/src/shared/ffx_assert.cpp ${PX21_FFX_SDK}/src/shared/ffx_breadcrumbs_list.cpp ${PX21_FFX_SDK}/src/shared/ffx_object_management.cpp)
        target_include_directories(px21_fsr31 PRIVATE ${PX21_FFX_LIGA} ${PX21_FFX_SDK}/include ${PX21_FFX_SDK}/src/shared ${PX21_FFX_SDK}/src/components ${PX21_FFX_SDK}/src/backends/shared)
        target_compile_features(px21_fsr31 PRIVATE cxx_std_20)
        target_compile_definitions(px21_fsr31 PRIVATE FFX_FSR3UPSCALER FFX_FI FFX_OF)
        target_link_libraries(px21_fsr31 PRIVATE Vulkan::Headers)
        if(NOT MSVC)
            target_compile_definitions(px21_fsr31 PRIVATE FFX_GCC)
            target_compile_options(px21_fsr31 PRIVATE -O2 -w -fno-lto "SHELL:-include ${PX21_FFX_LIGA}/px21_ffx_compat.h")
            set_source_files_properties(${PX21_FFX_SDK}/src/backends/vk/ffx_vk.cpp PROPERTIES COMPILE_DEFINITIONS PX21_FFX_SEM_ALINHAMENTO)
        else()
            target_compile_options(px21_fsr31 PRIVATE /FI${PX21_FFX_LIGA}/px21_ffx_compat.h)
        endif()
        set_source_files_properties(runtime/src/lib/gfx/px21_rhi_vulkan.cpp PROPERTIES COMPILE_DEFINITIONS PX21_TEM_FSR31=1 INCLUDE_DIRECTORIES "${PX21_FFX_LIGA}")
        target_link_libraries(ps2_runtime PRIVATE px21_fsr31)
        message(STATUS "PX21 V80zj: FSR 3.1 dentro do jogo (Vulkan)")
        # PX21 V80zk: XeSS e FSR 4 no Windows (DLLs oficiais em "bibliotecas", abertas em tempo de execucao). O DLSS fica desligado: a licenca da
        # NVIDIA pede a marca dela na abertura e nos creditos de quem distribui; -DPX21_DLSS=ON liga (no Windows so com MSVC: a biblioteca dela e desse compilador).
        option(PX21_DLSS "DLSS no Windows e no Linux (ler a licenca da NVIDIA antes de distribuir)" OFF)
        set(PX21_CAB "${TERCEIROS}/cabecalhos")
        set(PX21_AMPL "${TERCEIROS}/ampliadores_win")
        if((WIN32 OR (PX21_DLSS AND UNIX AND NOT APPLE)) AND EXISTS "${PX21_AMPL}/px21_ampliadores_win.cpp") # no Linux so o DLSS: AMD e Intel nao entregam FSR 4 e XeSS para ele
            add_library(px21_ampliadores STATIC ${PX21_AMPL}/px21_ampliadores_win.cpp)
            target_compile_features(px21_ampliadores PRIVATE cxx_std_20)
            target_compile_definitions(px21_ampliadores PRIVATE NOMINMAX)
            target_include_directories(px21_ampliadores PRIVATE ${PX21_FFX_LIGA})
            target_link_libraries(px21_ampliadores PRIVATE Vulkan::Headers)
            if(WIN32 AND EXISTS "${PX21_CAB}/xess/inc/xess/xess_vk.h")
                target_compile_definitions(px21_ampliadores PRIVATE PX21_TEM_XESS=1)
                target_include_directories(px21_ampliadores PRIVATE ${PX21_CAB}/xess/inc)
            endif()
            if(WIN32 AND EXISTS "${PX21_CAB}/ffx4/Kits/FidelityFX/upscalers/include/ffx_upscale.h")
                target_compile_definitions(px21_ampliadores PRIVATE PX21_TEM_FSR4=1)
                target_include_directories(px21_ampliadores PRIVATE ${PX21_CAB}/ffx4/Kits/FidelityFX/api/include ${PX21_CAB}/ffx4/Kits/FidelityFX/upscalers/include ${PX21_CAB}/ffx4/Kits/FidelityFX/framegeneration/include)
            endif()
            if(PX21_DLSS AND MSVC AND EXISTS "${PX21_CAB}/ngx/lib/nvsdk_ngx_d.lib")
                target_compile_definitions(px21_ampliadores PRIVATE PX21_TEM_DLSS=1)
                target_include_directories(px21_ampliadores PRIVATE ${PX21_CAB}/ngx/include)
                target_link_libraries(px21_ampliadores PRIVATE ${PX21_CAB}/ngx/lib/nvsdk_ngx_d.lib)
            endif()
            if(PX21_DLSS AND NOT WIN32 AND EXISTS "${PX21_CAB}/ngx/lib/libnvsdk_ngx.a") # a libnvidia-ngx-dlss.so (terceiros/linux_x64/dlss) vai para "bibliotecas"
                target_compile_definitions(px21_ampliadores PRIVATE PX21_TEM_DLSS=1)
                target_include_directories(px21_ampliadores PRIVATE ${PX21_CAB}/ngx/include)
                target_link_libraries(px21_ampliadores PRIVATE ${PX21_CAB}/ngx/lib/libnvsdk_ngx.a ${CMAKE_DL_LIBS})
            endif()
            set_source_files_properties(runtime/src/lib/gfx/px21_rhi_vulkan.cpp PROPERTIES COMPILE_DEFINITIONS "PX21_TEM_FSR31=1;PX21_TEM_AMPL_WIN=1" INCLUDE_DIRECTORIES "${PX21_FFX_LIGA};${PX21_AMPL}")
            target_link_libraries(ps2_runtime PRIVATE px21_ampliadores)
            message(STATUS "PX21 V80zk: ampliadores extras (DLSS: ${PX21_DLSS})")
        endif()
    endif()
endif()

if(PS2X_ENABLE_RUNTIME_LOGS)
    target_compile_definitions(ps2_runtime PUBLIC
        PS2_RUNTIME_LOGS=1
    )
endif()

if(PS2X_ENABLE_AGRESSIVE_LOGS)
    target_compile_definitions(ps2_runtime PUBLIC
        AGRESSIVE_LOGS=1
        PS2_FUNCTION_LOG_TRACKER=1
    )
endif()

if(PS2X_ENABLE_IOP_RPC_TRACE)
    target_compile_definitions(ps2_runtime PUBLIC
        PS2X_ENABLE_IOP_RPC_TRACE=1
    )
else()
    target_compile_definitions(ps2_runtime PUBLIC
        PS2X_ENABLE_IOP_RPC_TRACE=0
    )
endif()

if(PS2X_STRICT_RETURN_DIAGNOSTICS)
    target_compile_definitions(ps2_runtime PUBLIC
        PS2X_STRICT_RETURN_DIAGNOSTICS=1
    )
endif()

target_compile_definitions(ps2_runtime PRIVATE
    PS2X_HAS_FFMPEG=$<BOOL:${PS2X_ENABLE_FFMPEG}>
)

file(GLOB RUNNER_SRC_FILES CONFIGURE_DEPENDS "${JOGO}/*.cpp")
list(APPEND RUNNER_SRC_FILES "${CMAKE_CURRENT_SOURCE_DIR}/runtime/src/main.cpp")

if(PS2X_IS_ANDROID)
    add_library(ps2EntryRunner SHARED
        ${RUNNER_SRC_FILES}
    )

    target_link_options(ps2EntryRunner PRIVATE "-Wl,--undefined=ANativeActivity_onCreate")
else()
    add_executable(ps2EntryRunner
        ${RUNNER_SRC_FILES}
    )
if(UNIX AND NOT APPLE) # PX21 V80wi: bibliotecas/ ao lado do jogo vem antes das do sistema
    set_target_properties(ps2EntryRunner PROPERTIES BUILD_RPATH "$ORIGIN/bibliotecas" INSTALL_RPATH "$ORIGIN/bibliotecas")
endif()
endif()

if(PS2X_ENABLE_RUNNER_UNITY_BUILD)
    set_target_properties(ps2EntryRunner PROPERTIES
        UNITY_BUILD ON
        UNITY_BUILD_BATCH_SIZE "${PS2X_RUNNER_UNITY_BUILD_BATCH_SIZE}"
    )
endif()

if(PS2X_ENABLE_RUNNER_PCH)
    set(PS2X_RUNNER_PCH_HEADERS <ps2_runtime_macros.h> <ps2_runtime.h>)
    target_precompile_headers(ps2EntryRunner PRIVATE ${PS2X_RUNNER_PCH_HEADERS})
endif()

if(PS2X_DEFAULT_BOOT_ELF_DEFINE)
    target_compile_definitions(ps2EntryRunner PRIVATE
        PS2X_DEFAULT_BOOT_ELF="${PS2X_DEFAULT_BOOT_ELF_DEFINE}"
    )
endif()

if(MSVC)
    target_compile_options(ps2EntryRunner PRIVATE /FS)
endif()

target_include_directories(ps2_runtime PUBLIC
    ${PX21_INCLUI}
)

target_link_libraries(ps2_runtime PUBLIC ps2_host_backend ffmpeg ps2_iop Threads::Threads)
set_target_properties(ps2EntryRunner PROPERTIES OUTPUT_NAME "${NOME_EXE}")
if(PX21_CTX_RESTRICT_V77)
    target_compile_definitions(ps2EntryRunner PRIVATE PX21_CTX_RESTRICT_V77=1)
else()
    target_compile_definitions(ps2EntryRunner PRIVATE PX21_CTX_RESTRICT_V77=0)
endif()
target_link_libraries(ps2EntryRunner
    PRIVATE
    ps2_runtime
)
if(TARGET mimalloc-static) # PX21 V80yg
    target_link_libraries(ps2EntryRunner PRIVATE mimalloc-static)
    target_compile_definitions(ps2EntryRunner PRIVATE PX21_MIMALLOC=1)
endif()


ps2x_stage_ffmpeg_runtime_dlls(ps2EntryRunner)

if(PS2X_IS_VITA)
    set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d PARENTAL_LEVEL=1") 
    set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")

    if(PS2X_VITA_CREATE_PACKAGE)
        set(PS2X_VITA_VPK_FILES "")

        foreach(PS2X_VITA_MODULE IN ITEMS
            libgpu_es4_ext.suprx
            libIMGEGL.suprx
            libGLESv2.suprx
            libpvrPSP2_WSEGL.suprx
            libGL.suprx)
            set(PS2X_VITA_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/vita/module/${PS2X_VITA_MODULE}")

            if(EXISTS "${PS2X_VITA_MODULE_PATH}")
                list(APPEND PS2X_VITA_VPK_FILES FILE "${PS2X_VITA_MODULE_PATH}" "module/${PS2X_VITA_MODULE}")
            else()
                message(WARNING
                    "Missing ${PS2X_VITA_MODULE_PATH}; the vpk will rely on ur0:data/external/ for it")
            endif()
        endforeach()

        vita_create_self(eboot.bin ps2EntryRunner UNSAFE)
        vita_create_vpk(ps2EntryRunner.vpk ${PS2X_VITA_TITLEID} eboot.bin
            VERSION ${PS2X_VITA_VERSION}
            NAME ${PS2X_VITA_APP_NAME}
            ${PS2X_VITA_VPK_FILES}
        )
    endif()
endif()

if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL "RelWithDebInfo")
    EnableFastReleaseMode(ps2_runtime)
    EnableFastReleaseMode(ps2EntryRunner)

    if(WIN32 AND NOT PS2X_SHOW_WINDOWS_CONSOLE)
        if(MSVC)
            target_link_options(ps2EntryRunner PRIVATE
                $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:/SUBSYSTEM:WINDOWS>
                $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:/ENTRY:mainCRTStartup>
            )
        elseif(MINGW)
            target_link_options(ps2EntryRunner PRIVATE
                $<$<OR:$<CONFIG:Release>,$<CONFIG:RelWithDebInfo>>:-mwindows>
            )
        endif()
    endif()
endif()

# V81w: Windows pelo MinGW: icone, versao e manifesto (jogo.rc); pilha igual a do Linux; sem DLLs do compilador
if(MINGW)
    set(PX21_RC "${CMAKE_CURRENT_SOURCE_DIR}/windows/jogo.rc" CACHE FILEPATH "recursos do executavel de Windows (icone, versao, manifesto)")
    if(EXISTS "${PX21_RC}")
        enable_language(RC)
        target_sources(ps2EntryRunner PRIVATE "${PX21_RC}")
    endif()
    target_link_directories(ps2_runtime PUBLIC "${PX21_WIN_PRONTO}/lib")
    target_link_options(ps2EntryRunner PRIVATE -static-libgcc -static-libstdc++ "-Wl,-Bstatic,-lstdc++,-lwinpthread,-Bdynamic" "-Wl,--stack,8388608" "-Wl,--allow-multiple-definition")
endif()

# Work around WinAPI vs raylib symbol clash for CloseWindow on x64
if(MSVC)
    target_link_options(ps2EntryRunner PRIVATE "/FORCE:MULTIPLE")
endif()

# Vita: Work around for GCC 10's LTO plugin
if(PS2X_IS_VITA)
    target_link_options(ps2EntryRunner PRIVATE "-Wl,--allow-multiple-definition")
    target_sources(ps2EntryRunner PRIVATE runtime/src/lib/ps2_vita_runtime.cpp)
    set_source_files_properties(runtime/src/lib/ps2_vita_runtime.cpp PROPERTIES
        SKIP_UNITY_BUILD_INCLUSION TRUE
        COMPILE_OPTIONS "-fno-lto"
    )
endif()

if(PS2X_IS_ANDROID)
    target_sources(ps2EntryRunner PRIVATE runtime/src/lib/ps2_android_runtime.cpp)
endif()

install(TARGETS ps2_runtime ps2EntryRunner
    RUNTIME DESTINATION bin
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
)

if(WIN32 AND PS2X_ENABLE_FFMPEG)
    install(DIRECTORY "${FFMPEG_BIN_DIR}/"
        DESTINATION bin
        FILES_MATCHING
        PATTERN "*.dll"
    )
endif()

install(DIRECTORY include/
    DESTINATION include
)

# PX21: native VU1 runtime only; original VIF/VU0 and render paths retained.
# PX21 V63: VU1 so pelo programa direto gerado (compiled/GeometryDirect*.cpp) e pelas
# pontes de laco (loops/); o catalogo de rotinas (Values/Boundaries/Catalog/Empty) saiu.
target_sources(ps2_runtime PRIVATE
    # PX21 V80oy: cascas GeometryProcessor.cpp/GeometryProgram.cpp fora (removidos_8i/vu0/)
    # PX21 V58: programa direto da VU1 (gerado por vu1_gerador/saida_cpp.py)
)
