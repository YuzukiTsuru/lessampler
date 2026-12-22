add_library(Assembly
        Envelope.cpp
        Envelope.h
        Mixer.cpp
        Mixer.h
        Timeline.h
)
target_link_libraries(Assembly PUBLIC
        Core
        Audio
)
