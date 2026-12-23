add_library(Assembly
        Envelope.cpp
        Envelope.h
        JoinPlanner.cpp
        JoinPlanner.h
        Mixer.cpp
        Mixer.h
        PhraseDynamics.cpp
        PhraseDynamics.h
        Timeline.h
)
target_link_libraries(Assembly PUBLIC
        Core
        Audio
)
