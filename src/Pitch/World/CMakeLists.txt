add_library(PitchWorld
        WorldF0Estimator.cpp
        WorldF0Estimator.h
)
target_link_libraries(PitchWorld PUBLIC
        PitchApi
        world::core
)
