# Note parameters, the backend interface, and the shared UTAU time map.
add_library(SynthesisApi
        NoteParams.h
        UtauTimeMap.cpp
        UtauTimeMap.h
)
target_link_libraries(SynthesisApi PUBLIC
        Core
        Config
        Audio
        Assembly
)

add_subdirectory(World)

add_library(Synthesis
        SongRenderer.cpp
        SongRenderer.h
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
