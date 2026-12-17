cmake_minimum_required(VERSION 3.20)

project(SnapScanWindows VERSION 0.1.0 LANGUAGES CXX)

# CMake akzeptiert keine SemVer-Prerelease-Suffixe in project(VERSION);
# die oeffentlich sichtbare Produktkennzeichnung kommt daher zentral aus
# dieser Variablen und wird in alle Binaries (Code + VERSIONINFO) getragen.
set(SNAPSCAN_PRODUCT_VERSION "0.1.0-alpha.1" CACHE STRING "Produktversionskennzeichnung (öffentlich sichtbar)")

if(NOT WIN32)
    message(FATAL_ERROR "SnapScan-Windows setzt Windows (Win11 x64) voraus.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Release-Binaries statisch gegen die MSVC-Laufzeit linken, damit sie
# ohne installiertes VC++-Redistributable/VS/SDK laufen. Debug nutzt /MTd
# (Debug-Laufzeit wird nie ausgeliefert).
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# Versionskennzeichnung (als C-String-Literal definiert)
set(SNAPSCAN_PRODUCT_VERSION_DEF "\"${SNAPSCAN_PRODUCT_VERSION}\"")
add_compile_definitions(SNAPSCAN_PRODUCT_VERSION=${SNAPSCAN_PRODUCT_VERSION_DEF})

# Windows-VERSIONINFO-Ressourcen (Dateieigenschaften) fuer DLLs und EXEs.
set(SNAPSCAN_RC_FILETYPE "VFT_DLL")
configure_file(resources/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/snapscan_version_dll.rc @ONLY)
set(SNAPSCAN_RC_FILETYPE "VFT_APP")
configure_file(resources/version.rc.in ${CMAKE_CURRENT_BINARY_DIR}/snapscan_version_exe.rc @ONLY)
set(SNAPSCAN_VERSION_RC_DLL ${CMAKE_CURRENT_BINARY_DIR}/snapscan_version_dll.rc)
set(SNAPSCAN_VERSION_RC_EXE ${CMAKE_CURRENT_BINARY_DIR}/snapscan_version_exe.rc)

# Manifest fuer den grafischen Installer: asInvoker, Adminrechte nur per UAC
# in explizit gestarteten Hilfsskripten.
set(SNAPSCAN_SETUP_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/resources/setup.manifest")
configure_file(resources/setup.rc.in ${CMAKE_CURRENT_BINARY_DIR}/snapscan_setup_manifest.rc @ONLY)
set(SNAPSCAN_SETUP_RC ${CMAKE_CURRENT_BINARY_DIR}/snapscan_setup_manifest.rc)

# Keine WIA-/TWAIN-/GUI-Abhängigkeit in den Bibliotheken: nur Windows SDK (SetupAPI/CfgMgr).
add_library(SnapScanCommon STATIC
    src/common/log.cpp
    src/common/ScannerLock.cpp
)
target_include_directories(SnapScanCommon PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
# ScannerLock (ACL/Mutex/Dateisperre) nutzt advapi32; PUBLIC, damit alle
# Verbraucher der statischen Common-Bibliothek die Symbole auflösen.
target_link_libraries(SnapScanCommon PUBLIC advapi32)
target_compile_definitions(SnapScanCommon PUBLIC
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
)
if(MSVC)
    target_compile_options(SnapScanCommon PRIVATE /W4 /permissive-)
endif()

add_library(SnapScanTransport STATIC
    src/transport/UsbscanTransport.cpp
)
target_link_libraries(SnapScanTransport PUBLIC SnapScanCommon setupapi cfgmgr32)
if(MSVC)
    target_compile_options(SnapScanTransport PRIVATE /W4 /permissive-)
endif()

add_library(SnapScanProtocol STATIC
    src/protocol/SnapScanProtocol.cpp
)
target_link_libraries(SnapScanProtocol PUBLIC SnapScanCommon SnapScanTransport)
if(MSVC)
    target_compile_options(SnapScanProtocol PRIVATE /W4 /permissive-)
endif()

add_library(SnapScanFirmware STATIC
    src/firmware/FirmwareManager.cpp
)
target_link_libraries(SnapScanFirmware PUBLIC SnapScanCommon)
if(MSVC)
    target_compile_options(SnapScanFirmware PRIVATE /W4 /permissive-)
endif()

add_library(SnapScanInitialization STATIC
    src/initialization/ScannerInitializer.cpp
)
target_link_libraries(SnapScanInitialization PUBLIC SnapScanProtocol SnapScanFirmware)
if(MSVC)
    target_compile_options(SnapScanInitialization PRIVATE /W4 /permissive-)
endif()

# Etappe 4: Bildverarbeitung (planare Rohdaten -> interleaved) + BMP.
# Transport-/formatunabhaengig, keine Konsolen-/WIA-Abhaengigkeit.
add_library(SnapScanImage STATIC
    src/image/ImageProcessor.cpp
    src/image/FilmProcessor.cpp
    src/image/BmpWriter.cpp
    src/image/TiffWriter.cpp
)
target_link_libraries(SnapScanImage PUBLIC SnapScanCommon)
if(MSVC)
    target_compile_options(SnapScanImage PRIVATE /W4 /permissive-)
endif()

# Etappe 4: Scan-Engine (SET WINDOW/Gamma/Kalibrierung/READ). Haengt
# nur an Protokoll + Bild, sodass die Engine spaeter direkt aus
# WIA/TWAIN genutzt werden kann (docs/wia_integration_plan.md).
add_library(SnapScanScan STATIC
    src/scan/ScanEngine.cpp
    src/scan/Capabilities.cpp
)
target_link_libraries(SnapScanScan PUBLIC SnapScanProtocol SnapScanImage SnapScanCommon)
if(MSVC)
    target_compile_options(SnapScanScan PRIVATE /W4 /permissive-)
endif()

# Etappe 5: WIA-Schicht (reine Uebersetzung, Bitmap-Transfer,
# Dienst-Log, Backends echt/simuliert). Diese Bausteine kennen keine
# COM-/WIA-Dienst-APIs und sind ohne Treiber testbar.
add_library(SnapScanWiaSupport STATIC
    src/wia/WiaTranslation.cpp
    src/wia/BmpTransfer.cpp
    src/wia/WiaServiceLog.cpp
    src/wia/WiaBackend.cpp
)
target_include_directories(SnapScanWiaSupport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src/wia)
target_link_libraries(SnapScanWiaSupport PUBLIC SnapScanScan SnapScanInitialization SnapScanProtocol SnapScanFirmware SnapScanTransport SnapScanCommon)
if(MSVC)
    target_compile_options(SnapScanWiaSupport PRIVATE /W4 /permissive-)
endif()

# Etappe 5: WIA-2.0-Minidriver als InprocServer (SnapScanWIA.dll).
# Implementiert IStiUSD + IWiaMiniDrv, Item-Baum nur Root + Flatbed.
add_library(SnapScanWIA SHARED
    src/wia/WiaMiniDrv.cpp
    src/wia/SnapScanWia.def
    ${SNAPSCAN_VERSION_RC_DLL}
)
target_link_libraries(SnapScanWIA PRIVATE
    SnapScanWiaSupport
    wiaservc wiaguid sti
    ole32 oleaut32 advapi32 uuid
)
if(MSVC)
    target_compile_options(SnapScanWIA PRIVATE /W4 /permissive-)
endif()

# Etappe 7: TWAIN-Schicht (Zustandsmaschine, Capabilities aus der
# zentralen Tabelle, Backend echt/simuliert, native Win32-Oberflaeche).
# Architekturunabhaengig als statische Bibliothek; die .ds entsteht
# je nach Build-Architektur daraus (x86 -> SnapScanTWAIN32.ds,
# x64 -> SnapScanTWAIN64.ds). Header: offizieller TWAIN-Header 2.4a
# (third_party/twain, TWAIN Working Group, BSD-artig, siehe LICENSE).
add_library(SnapScanTwainSupport STATIC
    src/twain/TwainTranslation.cpp
    src/twain/TwainBackend.cpp
    src/twain/TwainDataSource.cpp
    src/twain/TwainCapabilities.cpp
    src/twain/TwainCapabilitiesSet.cpp
    src/twain/TwainTransfer.cpp
    src/twain/TwainUI.cpp
)
target_include_directories(SnapScanTwainSupport PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/twain
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/twain
)
target_link_libraries(SnapScanTwainSupport PUBLIC
    SnapScanScan SnapScanInitialization SnapScanProtocol SnapScanFirmware
    SnapScanTransport SnapScanImage SnapScanCommon
)
target_link_libraries(SnapScanTwainSupport PRIVATE user32 gdi32 comctl32 shell32 ole32)
if(MSVC)
    target_compile_options(SnapScanTwainSupport PRIVATE /W4 /permissive-)
endif()

# Etappe 7: TWAIN-Datenquelle (User-Mode-DLL mit .ds-Suffix).
add_library(SnapScanTWAIN SHARED
    src/twain/DsEntry.cpp
    src/twain/SnapScanTWAIN.def
    ${SNAPSCAN_VERSION_RC_DLL}
)
target_link_libraries(SnapScanTWAIN PRIVATE SnapScanTwainSupport)
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set_target_properties(SnapScanTWAIN PROPERTIES OUTPUT_NAME "SnapScanTWAIN64" SUFFIX ".ds")
else()
    set_target_properties(SnapScanTWAIN PROPERTIES OUTPUT_NAME "SnapScanTWAIN32" SUFFIX ".ds")
endif()
if(MSVC)
    target_compile_options(SnapScanTWAIN PRIVATE /W4 /permissive-)
endif()

# Etappe 7: reiner TWAIN-Testclient (nur DSM/TWAIN-APIs, kein
# direkter Zugriff auf Engine/USB/Firmware).
add_executable(SnapScanTwainTest
    tools/snapscan-twain-test/main.cpp
    ${SNAPSCAN_VERSION_RC_EXE}
)
target_include_directories(SnapScanTwainTest PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/twain)
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set_target_properties(SnapScanTwainTest PROPERTIES OUTPUT_NAME "snapscan-twain-test64")
else()
    set_target_properties(SnapScanTwainTest PROPERTIES OUTPUT_NAME "snapscan-twain-test32")
endif()
if(MSVC)
    target_compile_options(SnapScanTwainTest PRIVATE /W4 /permissive-)
endif()

# Etappe 5: reines WIA-Testprogramm (nur oeffentliche WIA-APIs,
# kein direkter Zugriff auf Transport/Engine/Firmware).
add_executable(snapscan-wia-test
    tools/snapscan-wia-test/main.cpp
    ${SNAPSCAN_VERSION_RC_EXE}
)
target_link_libraries(snapscan-wia-test PRIVATE wiaguid ole32 oleaut32 shlwapi uuid)
if(MSVC)
    target_compile_options(snapscan-wia-test PRIVATE /W4 /permissive-)
endif()

add_executable(snapscan-diag
    tools/snapscan-diag/main.cpp
    ${SNAPSCAN_VERSION_RC_EXE}
)
target_link_libraries(snapscan-diag PRIVATE SnapScanScan SnapScanInitialization SnapScanProtocol SnapScanFirmware SnapScanTransport SnapScanCommon)
if(MSVC)
    target_compile_options(snapscan-diag PRIVATE /W4 /permissive-)
endif()

# Etappe 9b: reine, lesende Systempruefung mit Textbericht-Export.
add_executable(snapscan-system-check
    tools/snapscan-system-check/main.cpp
    ${SNAPSCAN_VERSION_RC_EXE}
)
target_include_directories(snapscan-system-check PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_link_libraries(snapscan-system-check PRIVATE setupapi cfgmgr32 advapi32 bcrypt version ole32)
target_compile_definitions(snapscan-system-check PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
    target_compile_options(snapscan-system-check PRIVATE /W4 /permissive- /utf-8)
endif()

# Etappe 9b: nativer Win32-Installer (Deutsch/Englisch, 10 Schritte, asInvoker).
add_executable(snapscan-setup WIN32
    tools/snapscan-setup/main.cpp
    tools/snapscan-setup/setup_util.cpp
    tools/snapscan-setup/setup_process.cpp
    ${SNAPSCAN_VERSION_RC_EXE}
    ${SNAPSCAN_SETUP_RC}
)
target_include_directories(snapscan-setup PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/tools/snapscan-setup
)
target_link_libraries(snapscan-setup PRIVATE
    setupapi cfgmgr32 advapi32 bcrypt version comctl32 comdlg32 shell32 ole32 user32 gdi32
)
target_compile_definitions(snapscan-setup PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
# Manifest (asInvoker) wird als Ressource in snapscan_setup_manifest.rc eingebettet;
# der vom Linker automatisch erzeugte Standardmanifest-Eintrag wird deaktiviert.
set_target_properties(snapscan-setup PROPERTIES LINK_FLAGS "/MANIFEST:NO")
if(MSVC)
    target_compile_options(snapscan-setup PRIVATE /W4 /permissive- /utf-8)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(snapscan-tests
        tests/test_main.cpp
        ${SNAPSCAN_VERSION_RC_EXE}
    )
    target_link_libraries(snapscan-tests PRIVATE SnapScanScan SnapScanInitialization SnapScanProtocol SnapScanFirmware SnapScanTransport SnapScanCommon)
    if(MSVC)
        target_compile_options(snapscan-tests PRIVATE /W4 /permissive-)
    endif()
    add_test(NAME snapscan-tests COMMAND snapscan-tests)

    # Etappe 5: reine WIA-Uebersetzung + simuliertes Backend (keine Hardware).
    add_executable(snapscan-wia-tests
        tests/wia_test_main.cpp
        ${SNAPSCAN_VERSION_RC_EXE}
    )
    target_link_libraries(snapscan-wia-tests PRIVATE SnapScanWiaSupport)
    if(MSVC)
        target_compile_options(snapscan-wia-tests PRIVATE /W4 /permissive-)
    endif()
    add_test(NAME snapscan-wia-tests COMMAND snapscan-wia-tests)

    # Etappe 7: TWAIN-Zustandsmaschine/Capabilities/Transfer mit
    # simuliertem Backend (keine Hardware, kein DSM noetig).
    add_executable(snapscan-twain-tests
        tests/twain_test_main.cpp
        ${SNAPSCAN_VERSION_RC_EXE}
    )
    target_link_libraries(snapscan-twain-tests PRIVATE SnapScanTwainSupport)
    if(MSVC)
        target_compile_options(snapscan-twain-tests PRIVATE /W4 /permissive-)
    endif()
    add_test(NAME snapscan-twain-tests COMMAND snapscan-twain-tests)

    add_test(NAME snapscan-system-check-smoke
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass
            -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/system_check_test.ps1
            -Tool $<TARGET_FILE:snapscan-system-check>)

    add_test(NAME snapscan-setup-cli
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass
            -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/setup_cli_test.ps1
            -SetupExe $<TARGET_FILE:snapscan-setup>)

    add_test(NAME snapscan-installer-dryrun
        COMMAND powershell -NoProfile -ExecutionPolicy Bypass
            -File ${CMAKE_CURRENT_SOURCE_DIR}/tests/installer_dryrun_test.ps1
            -RepoRoot ${CMAKE_CURRENT_SOURCE_DIR}
            -BuildConfigDir $<TARGET_FILE_DIR:snapscan-system-check>)
endif()
