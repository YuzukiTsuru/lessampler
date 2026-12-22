add_library(HostWavtool
        WavtoolPlan.cpp
        WavtoolPlan.h
        WavtoolProtocol.cpp
        WavtoolProtocol.h
)
target_link_libraries(HostWavtool PUBLIC
        Assembly
        Audio
        Core
        tomlplusplus::tomlplusplus
)
