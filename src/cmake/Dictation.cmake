# Dictation: what is said appears at the caret (src/host/HostDictation.h).
#
#   -DNEWTON_DICTATION=ON     newton is built with it.  Off (the default)
#                             nothing of it is built
#   -DNEWTON_DICTATION_SOURCE=<folder>    the speech library (Moonshine), for
#                             Android: moonshine-c-api.h, and
#                             jni/arm64-v8a/libmoonshine.so and libonnxruntime.so
#
# Nothing is fetched.  Sets NEWTON_DICTATION=1 for every source, and for Android
# makes the library dictation_speech.
option(NEWTON_DICTATION "build newton with dictation" OFF)
set(NEWTON_DICTATION_SOURCE "" CACHE PATH "the speech library's folder (Android)")

if(NEWTON_DICTATION)
    add_compile_definitions(NEWTON_DICTATION=1)
    if(ANDROID)
        set(speech "${NEWTON_DICTATION_SOURCE}")
        set(speech_libraries "${speech}/jni/arm64-v8a/libmoonshine.so" "${speech}/jni/arm64-v8a/libonnxruntime.so")
        foreach(needed "${speech}/moonshine-c-api.h" ${speech_libraries})
            if(NOT NEWTON_DICTATION_SOURCE OR NOT EXISTS "${needed}")
                message(FATAL_ERROR "NEWTON_DICTATION is ON, but the speech library is not there (${needed}).  Say where "
                    "it is with -DNEWTON_DICTATION_SOURCE=<folder>, or build without it (-DNEWTON_DICTATION=OFF).")
            endif()
        endforeach()
        add_library(dictation_speech INTERFACE)
        target_include_directories(dictation_speech INTERFACE "${speech}")
        target_link_libraries(dictation_speech INTERFACE ${speech_libraries})
    endif()
endif()
