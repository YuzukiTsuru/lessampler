add_library(SynthesisLlsm
        LlsmBackend.cpp
        LlsmBackend.h
        LlsmCache.cpp
        LlsmCache.h
)
target_link_libraries(SynthesisLlsm PUBLIC
        SynthesisApi
        Pitch
)
target_link_libraries(SynthesisLlsm PRIVATE llsm2)
