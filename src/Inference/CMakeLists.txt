lessampler_setup_onnxruntime()

add_library(Inference
        OnnxEnvironment.cpp
        OnnxEnvironment.h
)
target_link_libraries(Inference PUBLIC
        Core
)
lessampler_link_onnxruntime(Inference)
