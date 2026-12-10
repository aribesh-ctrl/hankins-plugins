cmake_minimum_required(VERSION 3.22)

# ============================================================================
#  Hankins Studio Collection: Flight EQ (modos Flight, Pulso, Lancaster), Low Pass BX (modos Low Pass y Below Zero) Torre de Control MT y Cabina C (compresores)
#  Un solo proyecto que compila todos los plugins de la coleccion.
# ============================================================================

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Version minima de macOS")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Arquitecturas de Mac")

project(HankinsCollection VERSION 0.13.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- JUCE (se descarga la primera vez, o usa una copia local) ---------------
set(JUCE_PATH "" CACHE PATH "Carpeta local de JUCE (opcional)")
if(JUCE_PATH)
    add_subdirectory("${JUCE_PATH}" JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

if(APPLE)
    set(HS_FORMATS AU VST3 AAX Standalone)
else()
    set(HS_FORMATS VST3 Standalone)
endif()

option(HS_BUILD_TESTS "Compilar pruebas y capturas de la interfaz" OFF)

# --- Recursos compartidos: logotipo, avioneta y tipografia ------------------
juce_add_binary_data(HankinsAssets SOURCES
    Resources/Montserrat-Medium.ttf
    Resources/Montserrat-SemiBold.ttf
    Resources/Montserrat-Bold.ttf
    Resources/logo_badge_navy.png
    Resources/logo_badge_white.png
    Resources/plane_white.png)
set_target_properties(HankinsAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

# --- Funcion comun para dar de alta cada plugin de la coleccion -------------
function(hankins_add_plugin target product code)
    cmake_parse_arguments(ARG "" "AAX_CATEGORY;VST3_CATEGORY;DISPLAY_NAME" "SOURCES" ${ARGN})
    # Nombre que ve el DAW; el de los archivos (PRODUCT_NAME) evita signos como "&"
    if(NOT ARG_DISPLAY_NAME)
        set(ARG_DISPLAY_NAME "${product}")
    endif()
    juce_add_plugin(${target}
        COMPANY_NAME                "Hankins Studio"
        COMPANY_WEBSITE             "https://www.hankinsstudio.com"
        BUNDLE_ID                   com.hankinsstudio.${code}
        PLUGIN_MANUFACTURER_CODE    Hnks
        PLUGIN_CODE                 ${code}
        PRODUCT_NAME                "${product}"
        PLUGIN_NAME                 "${ARG_DISPLAY_NAME}"
        DESCRIPTION                 "${ARG_DISPLAY_NAME}, by Hankins Studio"
        ICON_BIG                    Resources/logo_badge_navy.png
        FORMATS                     ${HS_FORMATS}
        IS_SYNTH                    FALSE
        NEEDS_MIDI_INPUT            FALSE
        NEEDS_MIDI_OUTPUT           FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        COPY_PLUGIN_AFTER_BUILD     TRUE
        AAX_COPY_DIR                "${CMAKE_BINARY_DIR}/AAX"
        VST3_CATEGORIES             Fx ${ARG_VST3_CATEGORY}
        AU_MAIN_TYPE                kAudioUnitType_Effect
        AAX_CATEGORY                ${ARG_AAX_CATEGORY})

    target_sources(${target} PRIVATE ${ARG_SOURCES})
    target_include_directories(${target} PRIVATE Common)
    target_compile_definitions(${target} PUBLIC
        JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0)
    target_link_libraries(${target}
        PRIVATE HankinsAssets juce::juce_audio_utils juce::juce_dsp
        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
endfunction()

# --- Los plugins -----------------------------------------------------------
set(THEEQ_SOURCES
    Plugins/TheEQ/PluginProcessor.cpp
    Plugins/TheEQ/PluginEditor.cpp
    Plugins/TheEQ/EqDisplay.cpp
    Plugins/TheEQ/LinearPhaseEngine.cpp
    Plugins/TheEQ/Parameters.cpp)

hankins_add_plugin(TheEQ "Vuelo EQ" ThEq
    AAX_CATEGORY AAX_ePlugInCategory_EQ  VST3_CATEGORY EQ
    SOURCES ${THEEQ_SOURCES})

hankins_add_plugin(TheBass "Vuelo Raso BX" ThBs
    AAX_CATEGORY AAX_ePlugInCategory_Harmonic  VST3_CATEGORY Tools
    SOURCES Plugins/TheBass/TheBass.cpp)

hankins_add_plugin(Cabina "Axial Compressor" CbnC
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics  VST3_CATEGORY Dynamics
    SOURCES Plugins/Cabina/Cabina.cpp)

hankins_add_plugin(Altitud "Altitud Maxima L" AltL
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics  VST3_CATEGORY Dynamics
    SOURCES Plugins/Altitud/Altitud.cpp)

hankins_add_plugin(Locutor "Roger Vocal" LcVx
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics  VST3_CATEGORY Dynamics
    SOURCES Plugins/Locutor/Locutor.cpp)

hankins_add_plugin(Niebla "Niebla NR" NblN
    AAX_CATEGORY AAX_ePlugInCategory_NoiseReduction  VST3_CATEGORY Restoration
    SOURCES Plugins/Niebla/Niebla.cpp)

hankins_add_plugin(Brisa "Brissa" BrsD
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics  VST3_CATEGORY Fx|Dynamics
    SOURCES Plugins/Brisa/Brisa.cpp)

hankins_add_plugin(Techo "Karman CP" TchC
    AAX_CATEGORY AAX_ePlugInCategory_NoiseReduction  VST3_CATEGORY Restoration
    SOURCES Plugins/Techo/Techo.cpp)

hankins_add_plugin(Cleaner "Loud and Clear" ClnC
    DISPLAY_NAME "Loud&Clear"
    AAX_CATEGORY AAX_ePlugInCategory_NoiseReduction  VST3_CATEGORY Restoration
    SOURCES Plugins/Cleaner/Cleaner.cpp)

hankins_add_plugin(Hangar "Hangar RB" HngR
    AAX_CATEGORY AAX_ePlugInCategory_Reverb  VST3_CATEGORY Fx|Reverb
    SOURCES Plugins/Hangar/Hangar.cpp)

hankins_add_plugin(Eco "Eco Charlie DL" EcoC
    AAX_CATEGORY AAX_ePlugInCategory_Delay  VST3_CATEGORY Fx|Delay
    SOURCES Plugins/Eco/Eco.cpp)

hankins_add_plugin(Carga "Carga Pesada FT" CrgP
    AAX_CATEGORY AAX_ePlugInCategory_Harmonic  VST3_CATEGORY Fx|Distortion
    SOURCES Plugins/Carga/Carga.cpp)

hankins_add_plugin(Chispa "Chispa XC" ChsX
    AAX_CATEGORY AAX_ePlugInCategory_Harmonic  VST3_CATEGORY Fx|EQ
    SOURCES Plugins/Chispa/Chispa.cpp)

hankins_add_plugin(Diapason "Tuning" DpsT
    AAX_CATEGORY AAX_ePlugInCategory_None  VST3_CATEGORY Analyzer
    SOURCES Plugins/Diapason/Diapason.cpp)

hankins_add_plugin(Sonrisa "Sonrisa RS" SnrR
    AAX_CATEGORY AAX_ePlugInCategory_Modulation  VST3_CATEGORY Fx|Filter
    SOURCES Plugins/Sonrisa/Sonrisa.cpp)

hankins_add_plugin(Pista "Pista Libre GT" PstG
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics  VST3_CATEGORY Fx|Dynamics
    SOURCES Plugins/Pista/Pista.cpp)

hankins_add_plugin(Canal "Canal Hankins CH" CnlH
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics  VST3_CATEGORY Fx|Dynamics
    SOURCES Plugins/Canal/Canal.cpp)

hankins_add_plugin(Turbulencia "Damper Resonances" TrbD
    AAX_CATEGORY AAX_ePlugInCategory_Dynamics  VST3_CATEGORY Fx|Dynamics
    SOURCES Plugins/Turbulencia/Turbulencia.cpp)

hankins_add_plugin(Torre "Caja Negra" TcMt
    AAX_CATEGORY AAX_ePlugInCategory_None  VST3_CATEGORY Analyzer
    SOURCES Plugins/Torre/Torre.cpp)

# --- Pruebas (opcional): cmake -DHS_BUILD_TESTS=ON --------------------------
if(HS_BUILD_TESTS)
    set(HS_TEST_DEFS JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    set(HS_TEST_LIBS HankinsAssets juce::juce_audio_utils juce::juce_dsp juce::juce_recommended_config_flags)

    # The EQ: pruebas numericas y captura
    juce_add_console_app(TheEQTests PRODUCT_NAME "TheEQTests")
    target_sources(TheEQTests PRIVATE Tests/TheEQTests.cpp ${THEEQ_SOURCES})
    target_include_directories(TheEQTests PRIVATE Common Plugins/TheEQ)
    target_compile_definitions(TheEQTests PRIVATE ${HS_TEST_DEFS} HEQ_TESTS=1 JucePlugin_Name="Vuelo EQ")
    target_link_libraries(TheEQTests PRIVATE ${HS_TEST_LIBS})

    juce_add_gui_app(TheEQSnapshot PRODUCT_NAME "TheEQSnapshot")
    target_sources(TheEQSnapshot PRIVATE Tests/TheEQSnapshot.cpp ${THEEQ_SOURCES})
    target_include_directories(TheEQSnapshot PRIVATE Common Plugins/TheEQ)
    target_compile_definitions(TheEQSnapshot PRIVATE ${HS_TEST_DEFS} HEQ_TESTS=1 JucePlugin_Name="Vuelo EQ")
    target_link_libraries(TheEQSnapshot PRIVATE ${HS_TEST_LIBS})

    # The Bass / The Sub: pruebas de los motores
    juce_add_console_app(BassTests PRODUCT_NAME "BassTests")
    target_sources(BassTests PRIVATE Tests/BassTests.cpp)
    target_include_directories(BassTests PRIVATE Common)
    target_compile_definitions(BassTests PRIVATE ${HS_TEST_DEFS})
    target_link_libraries(BassTests PRIVATE ${HS_TEST_LIBS})

    # Cabina C: motores de dinamica
    juce_add_console_app(DynamicsTests PRODUCT_NAME "DynamicsTests")
    target_sources(DynamicsTests PRIVATE Tests/DynamicsTests.cpp)
    target_include_directories(DynamicsTests PRIVATE Common)
    target_compile_definitions(DynamicsTests PRIVATE ${HS_TEST_DEFS})
    target_link_libraries(DynamicsTests PRIVATE ${HS_TEST_LIBS})

    # Altitud Maxima L: techo de true peak
    juce_add_gui_app(LimiterTests PRODUCT_NAME "LimiterTests")
    target_sources(LimiterTests PRIVATE Tests/LimiterTests.cpp)
    target_include_directories(LimiterTests PRIVATE Common)
    target_compile_definitions(LimiterTests PRIVATE ${HS_TEST_DEFS})
    target_link_libraries(LimiterTests PRIVATE ${HS_TEST_LIBS})

    # Bloque de reparacion
    juce_add_gui_app(RepairTests PRODUCT_NAME "RepairTests")
    target_sources(RepairTests PRIVATE Tests/RepairTests.cpp)
    target_include_directories(RepairTests PRIVATE Common Tests)
    target_compile_definitions(RepairTests PRIVATE ${HS_TEST_DEFS} HS_REPAIR_PLUGINS=1 JucePlugin_Name="RepairTests")
    target_link_libraries(RepairTests PRIVATE ${HS_TEST_LIBS})

    # Hoja de referencia de los paisajes
    juce_add_gui_app(SceneSheet PRODUCT_NAME "SceneSheet")
    target_sources(SceneSheet PRIVATE Tests/SceneSheet.cpp)
    target_include_directories(SceneSheet PRIVATE Common)
    target_compile_definitions(SceneSheet PRIVATE ${HS_TEST_DEFS})
    target_link_libraries(SceneSheet PRIVATE ${HS_TEST_LIBS})

    # Carga Pesada, Chispa, Diapason, Sonrisa y Turbulencia
    juce_add_gui_app(NewPluginTests PRODUCT_NAME "NewPluginTests")
    target_sources(NewPluginTests PRIVATE Tests/NewPluginTests.cpp)
    target_include_directories(NewPluginTests PRIVATE Common Tests)
    target_compile_definitions(NewPluginTests PRIVATE ${HS_TEST_DEFS} JucePlugin_Name="NewPluginTests")
    target_link_libraries(NewPluginTests PRIVATE ${HS_TEST_LIBS})

    # Banco de auditoria tecnica (los 19 plugins en un ejecutable; ver audit/)
    juce_add_gui_app(AuditBank PRODUCT_NAME "AuditBank")
    target_sources(AuditBank PRIVATE Tests/AuditBank.cpp ${THEEQ_SOURCES})
    target_include_directories(AuditBank PRIVATE Common Tests Plugins/TheEQ)
    target_compile_definitions(AuditBank PRIVATE ${HS_TEST_DEFS} JucePlugin_Name="AuditBank" HEQ_TESTS=1)
    target_link_libraries(AuditBank PRIVATE ${HS_TEST_LIBS})

    # Pista Libre GT (puerta de bateria)
    juce_add_gui_app(GateTests PRODUCT_NAME "GateTests")
    target_sources(GateTests PRIVATE Tests/GateTests.cpp)
    target_include_directories(GateTests PRIVATE Common Tests)
    target_compile_definitions(GateTests PRIVATE ${HS_TEST_DEFS} JucePlugin_Name="Pista")
    target_link_libraries(GateTests PRIVATE ${HS_TEST_LIBS})

    # Hangar RB y Eco Charlie DL
    juce_add_gui_app(EffectsTests PRODUCT_NAME "EffectsTests")
    target_sources(EffectsTests PRIVATE Tests/EffectsTests.cpp)
    target_include_directories(EffectsTests PRIVATE Common Tests)
    target_compile_definitions(EffectsTests PRIVATE ${HS_TEST_DEFS} JucePlugin_Name="EffectsTests")
    target_link_libraries(EffectsTests PRIVATE ${HS_TEST_LIBS})

    # Controlador VX (antes Locutor)
    juce_add_gui_app(LocutorTests PRODUCT_NAME "LocutorTests")
    target_sources(LocutorTests PRIVATE Tests/LocutorTests.cpp)
    target_include_directories(LocutorTests PRIVATE Common)
    target_compile_definitions(LocutorTests PRIVATE ${HS_TEST_DEFS})
    target_link_libraries(LocutorTests PRIVATE ${HS_TEST_LIBS})

    # Torre de Control: motor de medida
    juce_add_console_app(LoudnessTests PRODUCT_NAME "LoudnessTests")
    target_sources(LoudnessTests PRIVATE Tests/LoudnessTests.cpp)
    target_include_directories(LoudnessTests PRIVATE Common)
    target_compile_definitions(LoudnessTests PRIVATE ${HS_TEST_DEFS})
    target_link_libraries(LoudnessTests PRIVATE ${HS_TEST_LIBS})

    # Comprobaciones comunes (en blanco, presets, bypass, delta, auto-ganancia, estado)
    foreach(p TheEQ TheBass Torre Cabina Altitud Locutor Niebla Brisa Techo Cleaner Hangar Eco Carga Chispa Diapason Sonrisa Turbulencia Pista Canal)
        if(p STREQUAL "TheEQ")
            set(src ${THEEQ_SOURCES})
            set(inc Common Plugins/TheEQ)
        else()
            set(src Plugins/${p}/${p}.cpp)
            set(inc Common)
        endif()
        juce_add_gui_app(${p}Checks PRODUCT_NAME "${p}Checks")
        target_sources(${p}Checks PRIVATE Tests/PluginChecks.cpp ${src})
        target_include_directories(${p}Checks PRIVATE ${inc})
        target_compile_definitions(${p}Checks PRIVATE ${HS_TEST_DEFS} JucePlugin_Name="${p}")
        if(p STREQUAL "Torre" OR p STREQUAL "Diapason")
            target_compile_definitions(${p}Checks PRIVATE HS_IS_METER=1)
        endif()
        if(p STREQUAL "Sonrisa")
            target_compile_definitions(${p}Checks PRIVATE HS_PRESETS_NEUTRAL=1)
        endif()
        if(p STREQUAL "Brisa" OR p STREQUAL "Cleaner")
            target_compile_definitions(${p}Checks PRIVATE HS_TEST_SIBILANCE=1)
        endif()
        if(p STREQUAL "Cleaner")
            target_compile_definitions(${p}Checks PRIVATE HS_TEST_MOUTH=1)
        endif()
        if(p STREQUAL "Techo")
            target_compile_definitions(${p}Checks PRIVATE HS_TEST_CLIPPED=1)
        endif()
        if(p STREQUAL "Pista")
            target_compile_definitions(${p}Checks PRIVATE HS_TEST_DRUMS=1)
            target_include_directories(${p}Checks PRIVATE Tests)
        endif()
        target_link_libraries(${p}Checks PRIVATE ${HS_TEST_LIBS})
    endforeach()

    # Auditoria completa de cada plugin (arbol de opciones, reaccion, estres, CPU)
    foreach(p TheEQ TheBass Torre Cabina Altitud Locutor Niebla Brisa Techo Cleaner Hangar Eco Carga Chispa Diapason Sonrisa Turbulencia Pista Canal)
        if(p STREQUAL "TheEQ")
            set(src ${THEEQ_SOURCES})
            set(inc Common Plugins/TheEQ)
        else()
            set(src Plugins/${p}/${p}.cpp)
            set(inc Common)
        endif()
        juce_add_gui_app(${p}Audit PRODUCT_NAME "${p}Audit")
        target_sources(${p}Audit PRIVATE Tests/PluginAudit.cpp ${src})
        target_include_directories(${p}Audit PRIVATE ${inc})
        target_compile_definitions(${p}Audit PRIVATE ${HS_TEST_DEFS} JucePlugin_Name="${p}")
        target_link_libraries(${p}Audit PRIVATE ${HS_TEST_LIBS})
    endforeach()

    foreach(p TheBass Torre Cabina Altitud Locutor Niebla Brisa Techo Cleaner Hangar Eco Carga Chispa Diapason Sonrisa Turbulencia Pista Canal)
        juce_add_gui_app(${p}Snapshot PRODUCT_NAME "${p}Snapshot")
        target_sources(${p}Snapshot PRIVATE Tests/PluginSnapshot.cpp Plugins/${p}/${p}.cpp)
        target_include_directories(${p}Snapshot PRIVATE Common Tests)
        target_compile_definitions(${p}Snapshot PRIVATE ${HS_TEST_DEFS})
        if(p STREQUAL "Torre")
            target_compile_definitions(${p}Snapshot PRIVATE HS_TORRE=1)
        endif()
        target_link_libraries(${p}Snapshot PRIVATE ${HS_TEST_LIBS})
    endforeach()
endif()

if(HS_BUILD_TESTS)
    juce_add_console_app(DamperLongRun PRODUCT_NAME "DamperLongRun")
    target_sources(DamperLongRun PRIVATE Tests/DamperLongRun.cpp)
    target_include_directories(DamperLongRun PRIVATE Common)
    target_compile_definitions(DamperLongRun PRIVATE ${HS_TEST_DEFS} JucePlugin_Name="Damper")
    target_link_libraries(DamperLongRun PRIVATE ${HS_TEST_LIBS})
endif()
