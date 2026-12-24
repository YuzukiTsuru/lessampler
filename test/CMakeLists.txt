set(LESSAMPLER_TEST_DATA_DIR "${PROJECT_SOURCE_DIR}/test")

function(lessampler_add_test target label)
    target_include_directories(${target} PRIVATE "${PROJECT_SOURCE_DIR}/test")
    target_link_libraries(${target} PRIVATE lessampler_common Threads::Threads)
    target_compile_definitions(${target} PRIVATE LESSAMPLER_TEST_DATA_DIR="${LESSAMPLER_TEST_DATA_DIR}")
    add_test(NAME ${target} COMMAND ${target})
    set_tests_properties(${target} PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            LABELS "${label}"
            TIMEOUT 180
    )
    if (WIN32 AND LESSAMPLER_ENABLE_NEURAL AND LESSAMPLER_ONNXRUNTIME_DLL_DIR)
        set_tests_properties(${target} PROPERTIES
                ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${LESSAMPLER_ONNXRUNTIME_DLL_DIR}")
    endif ()
endfunction()

add_executable(CommandLineTest unit/CommandLineTest.cpp "${PROJECT_SOURCE_DIR}/src/App/CommandLine.cpp")
target_link_libraries(CommandLineTest PRIVATE Core)
lessampler_add_test(CommandLineTest unit)

add_executable(JoinPlannerTest unit/JoinPlannerTest.cpp)
target_link_libraries(JoinPlannerTest PRIVATE Assembly HostWavtool)
lessampler_add_test(JoinPlannerTest unit)

add_executable(PhraseDynamicsTest unit/PhraseDynamicsTest.cpp)
target_link_libraries(PhraseDynamicsTest PRIVATE Assembly)
lessampler_add_test(PhraseDynamicsTest unit)

add_executable(PitchBendTest unit/PitchBendTest.cpp)
target_link_libraries(PitchBendTest PRIVATE HostResampler)
lessampler_add_test(PitchBendTest unit)

add_executable(NoteNameTest unit/NoteNameTest.cpp)
target_link_libraries(NoteNameTest PRIVATE HostResampler)
lessampler_add_test(NoteNameTest unit)

add_executable(ResamplerArgumentsTest unit/ResamplerArgumentsTest.cpp)
target_link_libraries(ResamplerArgumentsTest PRIVATE HostResampler)
lessampler_add_test(ResamplerArgumentsTest unit)

add_executable(ConfigLoaderTest unit/ConfigLoaderTest.cpp)
target_link_libraries(ConfigLoaderTest PRIVATE Config)
lessampler_add_test(ConfigLoaderTest unit)

add_executable(LogTest unit/LogTest.cpp)
lessampler_add_test(LogTest unit)

add_executable(TimerTest unit/TimerTest.cpp)
lessampler_add_test(TimerTest unit)

add_executable(WorldModelCacheTest integration/WorldModelCacheTest.cpp)
target_link_libraries(WorldModelCacheTest PRIVATE Synthesis Audio)
lessampler_add_test(WorldModelCacheTest integration)

add_executable(WorldModelCacheVersionTest integration/WorldModelCacheVersionTest.cpp)
target_link_libraries(WorldModelCacheVersionTest PRIVATE Synthesis Audio)
lessampler_add_test(WorldModelCacheVersionTest integration)

add_executable(WorldAnalyzerTest integration/WorldAnalyzerTest.cpp)
target_link_libraries(WorldAnalyzerTest PRIVATE Synthesis Audio)
lessampler_add_test(WorldAnalyzerTest integration)

add_executable(VoicebankModelerTest integration/VoicebankModelerTest.cpp)
target_link_libraries(VoicebankModelerTest PRIVATE Engine Synthesis Audio Config)
lessampler_add_test(VoicebankModelerTest integration)

add_executable(WorldPipelineTest integration/WorldPipelineTest.cpp)
target_link_libraries(WorldPipelineTest PRIVATE Synthesis Audio Config HostResampler)
lessampler_add_test(WorldPipelineTest integration)

add_executable(WorldModelTest integration/WorldModelTest.cpp)
target_link_libraries(WorldModelTest PRIVATE Synthesis)
lessampler_add_test(WorldModelTest integration)

add_executable(WorldTransformTest unit/WorldTransformTest.cpp)
target_link_libraries(WorldTransformTest PRIVATE Synthesis)
lessampler_add_test(WorldTransformTest unit)

add_executable(BreathyVoiceTest unit/BreathyVoiceTest.cpp)
target_link_libraries(BreathyVoiceTest PRIVATE Synthesis)
lessampler_add_test(BreathyVoiceTest unit)

add_executable(NoiseReducerTest unit/NoiseReducerTest.cpp)
target_link_libraries(NoiseReducerTest PRIVATE Audio)
lessampler_add_test(NoiseReducerTest unit)

add_executable(F0RepairTest unit/F0RepairTest.cpp)
target_link_libraries(F0RepairTest PRIVATE PitchApi)
lessampler_add_test(F0RepairTest unit)

add_executable(NoteLevelerTest unit/NoteLevelerTest.cpp)
target_link_libraries(NoteLevelerTest PRIVATE Synthesis)
lessampler_add_test(NoteLevelerTest unit)

add_executable(PeakNormalizerTest unit/PeakNormalizerTest.cpp)
target_link_libraries(PeakNormalizerTest PRIVATE Synthesis)
lessampler_add_test(PeakNormalizerTest unit)

add_executable(WorldSynthesizerTest integration/WorldSynthesizerTest.cpp)
target_link_libraries(WorldSynthesizerTest PRIVATE Synthesis)
lessampler_add_test(WorldSynthesizerTest integration)

add_executable(WavFileTest unit/WavFileTest.cpp)
target_link_libraries(WavFileTest PRIVATE Audio)
lessampler_add_test(WavFileTest unit)

add_executable(EnvelopeTest unit/EnvelopeTest.cpp)
target_link_libraries(EnvelopeTest PRIVATE HostWavtool)
lessampler_add_test(EnvelopeTest unit)

add_executable(MixerTest unit/MixerTest.cpp)
target_link_libraries(MixerTest PRIVATE HostWavtool)
lessampler_add_test(MixerTest unit)

add_executable(MasterChainTest unit/MasterChainTest.cpp)
target_link_libraries(MasterChainTest PRIVATE Audio)
lessampler_add_test(MasterChainTest unit)

add_executable(VoiceBodyTest unit/VoiceBodyTest.cpp)
target_link_libraries(VoiceBodyTest PRIVATE Audio)
lessampler_add_test(VoiceBodyTest unit)

add_executable(GrowlShaperTest unit/GrowlShaperTest.cpp)
target_link_libraries(GrowlShaperTest PRIVATE Audio Core)
lessampler_add_test(GrowlShaperTest unit)

add_executable(WavtoolProtocolTest unit/WavtoolProtocolTest.cpp)
target_link_libraries(WavtoolProtocolTest PRIVATE HostWavtool)
lessampler_add_test(WavtoolProtocolTest unit)

file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/WavtoolCliPaths.h"
        CONTENT "#pragma once\n#define LESSAMPLER_BINARY_PATH R\"ls($<TARGET_FILE:lessampler>)ls\"\n")

add_executable(WavtoolCliTest integration/WavtoolCliTest.cpp)
target_link_libraries(WavtoolCliTest PRIVATE HostWavtool)
target_include_directories(WavtoolCliTest PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
add_dependencies(WavtoolCliTest lessampler)
lessampler_add_test(WavtoolCliTest integration)

file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/WavtoolEndToEndPaths.h"
        CONTENT "#pragma once\n#define LESSAMPLER_BINARY_PATH R\"ls($<TARGET_FILE:lessampler>)ls\"\n")

add_executable(WavtoolEndToEndTest integration/WavtoolEndToEndTest.cpp)
target_link_libraries(WavtoolEndToEndTest PRIVATE HostWavtool)
target_include_directories(WavtoolEndToEndTest PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
add_dependencies(WavtoolEndToEndTest lessampler)
lessampler_add_test(WavtoolEndToEndTest integration)

add_executable(NoteParamsBuilderTest unit/NoteParamsBuilderTest.cpp)
target_link_libraries(NoteParamsBuilderTest PRIVATE HostResampler)
lessampler_add_test(NoteParamsBuilderTest unit)

add_executable(PresetFactoryTest unit/PresetFactoryTest.cpp)
target_link_libraries(PresetFactoryTest PRIVATE Config Audio)
lessampler_add_test(PresetFactoryTest unit)

add_executable(VoiceStyleTest unit/VoiceStyleTest.cpp)
target_link_libraries(VoiceStyleTest PRIVATE Core)
lessampler_add_test(VoiceStyleTest unit)

add_executable(F0EstimatorTest integration/F0EstimatorTest.cpp)
target_link_libraries(F0EstimatorTest PRIVATE Pitch Audio Config)
lessampler_add_test(F0EstimatorTest integration)

if (LESSAMPLER_ENABLE_NEURAL)
    add_executable(NeuralFeatureTest unit/NeuralFeatureTest.cpp)
    target_link_libraries(NeuralFeatureTest PRIVATE SynthesisNeural)
    lessampler_add_test(NeuralFeatureTest unit)

    add_executable(PolishTest unit/PolishTest.cpp)
    target_link_libraries(PolishTest PRIVATE Synthesis)
    lessampler_add_test(PolishTest unit)

    add_executable(FeatureAssemblerTest unit/FeatureAssemblerTest.cpp)
    target_link_libraries(FeatureAssemblerTest PRIVATE Synthesis)
    lessampler_add_test(FeatureAssemblerTest unit)
endif ()

file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/EndToEndBinary.h"
        CONTENT "#pragma once\n#define LESSAMPLER_BINARY_PATH R\"lessampler($<TARGET_FILE:lessampler>)lessampler\"\n")

add_executable(RenderEngineTest integration/RenderEngineTest.cpp)
target_link_libraries(RenderEngineTest PRIVATE Synthesis Engine Audio Config HostResampler)
if (LESSAMPLER_ENABLE_LLSM)
    target_compile_definitions(RenderEngineTest PRIVATE LESSAMPLER_ENABLE_LLSM=1)
    target_link_libraries(RenderEngineTest PRIVATE llsm2)
endif ()
if (LESSAMPLER_ENABLE_NEURAL)
    target_compile_definitions(RenderEngineTest PRIVATE LESSAMPLER_ENABLE_NEURAL=1)
endif ()
lessampler_add_test(RenderEngineTest integration)

add_executable(EndToEndTest integration/EndToEndTest.cpp)
target_link_libraries(EndToEndTest PRIVATE Audio)
target_include_directories(EndToEndTest PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
add_dependencies(EndToEndTest lessampler)
lessampler_add_test(EndToEndTest integration)

find_package(Python3 COMPONENTS Interpreter QUIET)
if (Python3_Interpreter_FOUND)
    add_test(NAME ExpressionTest
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/test/python/test_expression.py")
    set_tests_properties(ExpressionTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            LABELS "unit"
            TIMEOUT 60
    )

    # Skips itself without numpy.
    add_test(NAME CheckArtifactsTest
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/test/python/test_check_artifacts.py")
    set_tests_properties(CheckArtifactsTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            LABELS "unit"
            TIMEOUT 60
    )

    add_test(NAME ReviewServerTest
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/test/python/test_review_server.py")
    set_tests_properties(ReviewServerTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            LABELS "unit"
            TIMEOUT 60
    )

    if (NOT WIN32)
        add_test(NAME LessutauTest
                COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/test/python/test_lessutau.py")
        set_tests_properties(LessutauTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
                LABELS "unit"
                TIMEOUT 120
        )
    endif ()

    add_test(NAME PlacementTest
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/test/python/test_placement.py")
    set_tests_properties(PlacementTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            LABELS "unit"
            TIMEOUT 60
    )

    add_test(NAME ConfiguratorTest
            COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/test/python/test_lessampler_config.py")
    set_tests_properties(ConfiguratorTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            LABELS "unit"
            TIMEOUT 60
    )

    set(LESSAMPLER_QUALITY_EVAL_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/quality/evaluate.py")
    set(LESSAMPLER_QUALITY_FIXTURE "${CMAKE_CURRENT_SOURCE_DIR}/quality/fixture.ust")

    add_test(NAME QualityEvaluationTest
            COMMAND "${Python3_EXECUTABLE}" "${LESSAMPLER_QUALITY_EVAL_SCRIPT}"
                    --mos none
                    --ust "${LESSAMPLER_QUALITY_FIXTURE}"
                    --lessampler "$<TARGET_FILE:lessampler>"
                    --json "${CMAKE_CURRENT_BINARY_DIR}/quality-report.json"
                    "${LESSAMPLER_TEST_DATA_DIR}/ne.wav")
    set_tests_properties(QualityEvaluationTest PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
            LABELS "evaluation"
            TIMEOUT 180
    )

    if (LESSAMPLER_ENABLE_SINGMOS_TESTS)
        if (LESSAMPLER_SINGMOS_PYTHON)
            set(LESSAMPLER_SINGMOS_INTERPRETER "${LESSAMPLER_SINGMOS_PYTHON}")
        else ()
            set(LESSAMPLER_SINGMOS_INTERPRETER "${Python3_EXECUTABLE}")
        endif ()
        add_test(NAME SingMOSEvaluationTest
                COMMAND "${LESSAMPLER_SINGMOS_INTERPRETER}" "${LESSAMPLER_QUALITY_EVAL_SCRIPT}"
                        --mos singmos
                        --ust "${LESSAMPLER_QUALITY_FIXTURE}"
                        --lessampler "$<TARGET_FILE:lessampler>"
                        --json "${CMAKE_CURRENT_BINARY_DIR}/singmos-report.json"
                        "${LESSAMPLER_TEST_DATA_DIR}/ne.wav")
        set_tests_properties(SingMOSEvaluationTest PROPERTIES
                WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
                LABELS "evaluation;singmos"
                TIMEOUT 900
        )
    endif ()
else ()
    message(STATUS "Python 3 not found; quality evaluation tests disabled")
endif ()
