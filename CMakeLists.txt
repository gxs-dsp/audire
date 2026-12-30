cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>" CACHE STRING "")
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
set(CMAKE_POLICY_DEFAULT_CMP0042 NEW)

project(Plugin VERSION 0.3.0 LANGUAGES C CXX)

# O nome vive so aqui (e em server/public/index.html e wrangler.toml).
set(NOME "Audire")
set(MARCA "gxs")

# Servidor que ja vem no plugin. Vazio: cada pessoa precisa colar o seu.
set(SERVIDOR "https://audire.gxs-dsp.workers.dev")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
if(APPLE)
  enable_language(OBJC OBJCXX)
endif()

option(APP_TESTS "Compila o programa de teste" OFF)

include(FetchContent)

# --- Mbed TLS: criptografia, igual em todos os sistemas -----------------------
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(GEN_FILES OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(MSVC_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
set(MBEDTLS_USER_CONFIG_FILE "${CMAKE_CURRENT_SOURCE_DIR}/src/mbedtls_user_config.h" CACHE STRING "" FORCE)
FetchContent_Declare(MbedTLS
  URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2
  OVERRIDE_FIND_PACKAGE)
FetchContent_MakeAvailable(MbedTLS)
if(NOT TARGET MbedTLS::MbedTLS)
  add_library(MbedTLS::MbedTLS INTERFACE IMPORTED GLOBAL)
  set_target_properties(MbedTLS::MbedTLS PROPERTIES
    INTERFACE_LINK_LIBRARIES "mbedtls;mbedx509;mbedcrypto")
endif()
# Quem inclui os cabecalhos precisa enxergar a mesma configuracao.
target_compile_definitions(mbedcrypto INTERFACE
  "MBEDTLS_USER_CONFIG_FILE=\"${MBEDTLS_USER_CONFIG_FILE}\"")
set(MBEDTLS_LIBRARIES MbedTLS::MbedTLS)
set(MBEDTLS_INCLUDE_DIRS "")

# --- Opus ---------------------------------------------------------------------
set(OPUS_BUILD_SHARED_LIBRARY OFF CACHE BOOL "" FORCE)
set(OPUS_STATIC_RUNTIME ON CACHE BOOL "" FORCE)
set(OPUS_INSTALL_PKG_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
set(OPUS_INSTALL_CMAKE_CONFIG_MODULE OFF CACHE BOOL "" FORCE)
if(APPLE) # binario universal: as otimizacoes por processador nao se misturam
  set(OPUS_DISABLE_INTRINSICS ON CACHE BOOL "" FORCE)
endif()
FetchContent_Declare(opus
  GIT_REPOSITORY https://github.com/xiph/opus.git
  GIT_TAG v1.5.2
  GIT_SHALLOW ON)

# --- libdatachannel (WebRTC) ----------------------------------------------------
set(USE_MBEDTLS ON CACHE BOOL "" FORCE)
set(NO_WEBSOCKET ON CACHE BOOL "" FORCE)
set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
set(NO_TESTS ON CACHE BOOL "" FORCE)
set(LIBSRTP_TEST_APPS OFF CACHE BOOL "" FORCE)
set(ENABLE_WARNINGS_AS_ERRORS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(libdatachannel
  GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel.git
  GIT_TAG v0.24.6
  GIT_SHALLOW ON)

# --- JUCE -----------------------------------------------------------------------
FetchContent_Declare(JUCE
  GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
  GIT_TAG 8.0.18-security
  GIT_SHALLOW ON)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(opus libdatachannel JUCE)

# --- Plugin ---------------------------------------------------------------------
set(APP_FORMATS VST3)
if(APPLE)
  list(APPEND APP_FORMATS AU)
endif()

juce_add_plugin(Plugin
  COMPANY_NAME "${MARCA}"
  BUNDLE_ID com.gxs.audire
  PLUGIN_MANUFACTURER_CODE Gxsa
  PLUGIN_CODE Audr
  FORMATS ${APP_FORMATS}
  PRODUCT_NAME "${NOME}"
  VST3_CATEGORIES Fx Tools
  AU_MAIN_TYPE kAudioUnitType_Effect
  COPY_PLUGIN_AFTER_BUILD OFF)

juce_add_binary_data(Recursos SOURCES
  assets/Geist-Regular.ttf assets/Geist-Medium.ttf assets/Geist-SemiBold.ttf
  assets/SourceSerif4Subhead-Regular.ttf)

set(APP_SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/src/StreamEngine.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/PluginProcessor.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/PluginEditor.cpp)

function(app_setup target)
  target_sources(${target} PRIVATE ${APP_SOURCES})
  target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
  target_compile_definitions(${target} PUBLIC
    APP_NAME="${NOME}" APP_BRAND="${MARCA}" APP_VERSION="${PROJECT_VERSION}" APP_SERVER="${SERVIDOR}"
    JUCE_WEB_BROWSER=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)
  if(MSVC)
    target_compile_options(${target} PRIVATE /utf-8)
  endif()
  if(UNIX AND NOT APPLE)
    # O Linux serve so para os testes automaticos.
    target_compile_definitions(${target} PUBLIC
      JUCE_USE_CURL=0 JUCE_USE_XCURSOR=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0)
  endif()
  target_link_libraries(${target}
    PRIVATE
      Recursos juce::juce_audio_processors juce::juce_cryptography juce::juce_dsp
      Opus::opus LibDataChannel::LibDataChannelStatic
    PUBLIC
      juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
endfunction()

app_setup(Plugin)

if(APP_TESTS)
  juce_add_console_app(PluginTeste PRODUCT_NAME "PluginTeste")
  app_setup(PluginTeste)
  target_sources(PluginTeste PRIVATE test/Harness.cpp)
  target_compile_definitions(PluginTeste PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
endif()
