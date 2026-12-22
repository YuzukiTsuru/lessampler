# The factory sits on top of the estimators; none of them links it back.
add_library(PitchApi
        F0Estimator.h
        F0Repair.cpp
        F0Repair.h
        F0Track.cpp
        F0Track.h
        Periodicity.cpp
        Periodicity.h
        Rmvpe/RmvpeDecode.cpp
        Rmvpe/RmvpeDecode.h
)
target_link_libraries(PitchApi PUBLIC
        Config
)
target_link_libraries(PitchApi PRIVATE
        Audio
)

add_subdirectory(World)

add_library(Pitch
        F0EstimatorFactory.cpp
        F0EstimatorFactory.h
)
target_link_libraries(Pitch PUBLIC
        PitchApi
        PitchWorld
)

if (LESSAMPLER_ENABLE_LLSM)
    add_subdirectory(Llsm)
    target_link_libraries(Pitch PUBLIC PitchLlsm "$<LINK_ONLY:llsm2>")
    target_compile_definitions(Pitch PRIVATE LESSAMPLER_ENABLE_LLSM=1)
endif ()

if (LESSAMPLER_ENABLE_NEURAL)
    add_subdirectory(Rmvpe)
    target_link_libraries(Pitch PUBLIC PitchRmvpe "$<LINK_ONLY:${LESSAMPLER_ONNXRUNTIME_LIBRARY}>")
    target_compile_definitions(Pitch PRIVATE LESSAMPLER_ENABLE_NEURAL=1)
endif ()
