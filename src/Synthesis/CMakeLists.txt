# Note parameters and the backend interface; no implementation.
add_library(SynthesisApi INTERFACE)
target_link_libraries(SynthesisApi INTERFACE
        Core
        Config
        Audio
        Assembly
)

add_subdirectory(World)

add_library(Synthesis
        NoteParams.h
        VocoderBackend.cpp
        VocoderBackend.h
)
target_link_libraries(Synthesis PUBLIC
        SynthesisApi
        SynthesisWorld
)

if (LESSAMPLER_ENABLE_LLSM)
    add_subdirectory(Llsm)
    target_link_libraries(Synthesis PUBLIC SynthesisLlsm)
    target_compile_definitions(Synthesis PRIVATE LESSAMPLER_ENABLE_LLSM=1)
endif ()

if (LESSAMPLER_ENABLE_NEURAL)
    add_subdirectory(Neural)
    target_link_libraries(Synthesis PUBLIC SynthesisNeural)
    target_compile_definitions(Synthesis PRIVATE LESSAMPLER_ENABLE_NEURAL=1)
endif ()
