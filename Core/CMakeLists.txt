set(VMEX_TEXT_YAML "${CMAKE_SOURCE_DIR}/text.yaml")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${VMEX_TEXT_YAML}")

file(READ "${VMEX_TEXT_YAML}" VMEX_TEXT_YAML_CONTENT)

string(REPLACE "\n" "\n)VMEXTEXT\"\nLR\"VMEXTEXT(" VMEX_TEXT_YAML_CHUNKS "${VMEX_TEXT_YAML_CONTENT}")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/TextResources.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/TextResources.g.h"
    @ONLY)

add_library(vmex_core SHARED
    AboutService.cpp
    App.cpp
    AppIcons.cpp
    AudioDeviceManager.cpp
    AudioMirror.cpp
    AudioRoutingCleanup.cpp
    AutostartEntry.cpp
    EndpointPolicyService.cpp
    EndpointVisibility.cpp
    Foundation.cpp
    HostPresence.cpp
    InjectionMonitor.cpp
    InjectionService.cpp
    Log.cpp
    Logger.cpp
    ManagementService.cpp
    ManagementExports.cpp
    MaintenanceWorkflow.cpp
    RecordingMode.cpp
    RecordingBackend.cpp
    RecordingGuard.cpp
    RecordingClient.cpp
    RecordingPanelState.cpp
    RecordingDriverService.cpp
    RecordingEndpointLock.cpp
    PayloadDeployment.cpp
    PayloadResources.cpp
    Platform.cpp
    Runtime.cpp
    StartMenuEntry.cpp
    Strings.cpp
    TapCommand.cpp
    TapPipeServer.cpp
    TextEncoding.cpp
    TextService.cpp
    UninstallService.cpp
    UserSettings.cpp
    UpdateService.cpp
    UpdateNotifications.cpp
    WsaBridge.cpp
    WsaAdb.cpp
)

find_package(Java 17 REQUIRED COMPONENTS Development)
set(android_sdk "$ENV{ANDROID_HOME}" CACHE PATH "Android SDK")
file(GLOB android_platforms "${android_sdk}/platforms/android-*/android.jar")
file(GLOB android_tools "${android_sdk}/build-tools/*/lib/d8.jar")
list(SORT android_platforms COMPARE NATURAL ORDER DESCENDING)
list(SORT android_tools COMPARE NATURAL ORDER DESCENDING)
list(GET android_platforms 0 android_jar)
list(GET android_tools 0 d8_jar)
set(wsa_dir "${CMAKE_CURRENT_BINARY_DIR}/wsa")
file(MAKE_DIRECTORY "${wsa_dir}")
add_custom_command(OUTPUT "${wsa_dir}/classes.dex"
    COMMAND "${Java_JAVAC_EXECUTABLE}" --release 17 -classpath "${android_jar}"
        --source-path "${CMAKE_CURRENT_SOURCE_DIR}/android-stubs" -implicit:none
        -d "${wsa_dir}/classes" "${CMAKE_CURRENT_SOURCE_DIR}/WsaAudio.java" "${CMAKE_CURRENT_SOURCE_DIR}/WsaPool.java"
    COMMAND "${Java_JAR_EXECUTABLE}" cf "${wsa_dir}/audio.jar" -C "${wsa_dir}/classes" .
    COMMAND "${Java_JAVA_EXECUTABLE}" -cp "${d8_jar}" com.android.tools.r8.D8 --lib "${android_jar}" --min-api 33 --output "${wsa_dir}" "${wsa_dir}/audio.jar"
    COMMAND "${CMAKE_COMMAND}" -E touch "${wsa_dir}/Audio.rc"
    DEPENDS WsaAudio.java WsaPool.java android-stubs/android/media/audiopolicy/AudioPolicy.java
        android-stubs/android/media/audiopolicy/AudioMix.java VERBATIM)
file(GENERATE OUTPUT "${wsa_dir}/Audio.rc" CONTENT "207 RCDATA \"${wsa_dir}/classes.dex\"\n")
add_custom_target(vmex_wsa DEPENDS "${wsa_dir}/classes.dex")
add_dependencies(vmex_core vmex_wsa)
target_sources(vmex_core PRIVATE "${wsa_dir}/Audio.rc" "${wsa_dir}/classes.dex")
target_link_libraries(vmex_core PRIVATE ws2_32 iphlpapi ncrypt)

set_target_properties(vmex_core PROPERTIES
    WINDOWS_EXPORT_ALL_SYMBOLS ON
    PREFIX ""
)

target_include_directories(vmex_core
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated" "${CMAKE_SOURCE_DIR}"
)

target_link_libraries(vmex_core PUBLIC
    advapi32
    gdiplus
    ole32
    oleaut32
    mmdevapi
    shell32
    shlwapi
    setupapi
    cfgmgr32
    crypt32
    wintrust
    newdev
    uuid
    version
    windowscodecs
    winhttp
    WindowsApp.lib
)
