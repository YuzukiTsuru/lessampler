add_library(PitchLlsm
        LlsmF0Estimator.cpp
        LlsmF0Estimator.h
)
target_link_libraries(PitchLlsm PUBLIC
        PitchApi
        PitchWorld
)
target_link_libraries(PitchLlsm PRIVATE llsm2)
