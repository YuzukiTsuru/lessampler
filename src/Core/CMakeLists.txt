add_library(Core
        Constants.h
        Error.h
        Log.h
        MasterPresetKind.h
        Matrix.h
        SourceFingerprint.cpp
        SourceFingerprint.h
        Timer.h
        VoiceStyle.h
)
target_link_libraries(Core PUBLIC
        lessampler_common
)
