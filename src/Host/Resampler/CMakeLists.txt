add_library(HostResampler
        NoteName.cpp
        NoteName.h
        NoteParamsBuilder.cpp
        NoteParamsBuilder.h
        PitchBendDecoder.cpp
        PitchBendDecoder.h
        ResamplerArguments.cpp
        ResamplerArguments.h
        ResamplerProtocol.cpp
        ResamplerProtocol.h
)
target_link_libraries(HostResampler PUBLIC
        Core
        SynthesisApi
)

if (MSVC)
    target_compile_options(HostResampler PRIVATE /wd4819)
endif ()
