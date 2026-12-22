add_library(PitchRmvpe
        RmvpeF0Estimator.cpp
        RmvpeF0Estimator.h
        RmvpeModel.cpp
        RmvpeModel.h
)
target_link_libraries(PitchRmvpe PUBLIC
        PitchApi
        Audio
        Inference
)
lessampler_link_onnxruntime(PitchRmvpe)
