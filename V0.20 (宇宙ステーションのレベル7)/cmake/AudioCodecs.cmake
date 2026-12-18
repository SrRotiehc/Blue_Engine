# Only the build needs these single-file decoders. Both Python targets share
# the verified inputs and compile them into the extension with hidden symbols.
set(BLUEENGINE_AUDIO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/.build/audio-codecs"
    CACHE PATH "Directory containing the pinned audio decoder sources")
file(MAKE_DIRECTORY "${BLUEENGINE_AUDIO_DIR}")
function(blue_audio_source repo revision filename digest)
    set(dest "${BLUEENGINE_AUDIO_DIR}/${filename}")
    if(EXISTS "${dest}")
        file(SHA256 "${dest}" actual)
        if(NOT actual STREQUAL digest)
            message(FATAL_ERROR "Unexpected checksum for ${dest}. Remove it to fetch the pinned source.")
        endif()
        return()
    endif()
    file(DOWNLOAD "https://raw.githubusercontent.com/${repo}/${revision}/${filename}"
        "${dest}.part" EXPECTED_HASH "SHA256=${digest}" TLS_VERIFY ON TIMEOUT 90)
    file(RENAME "${dest}.part" "${dest}")
endfunction()

set(dr_revision dfbebc36e7a17a0f9511798c1bd77d96f0e74413)
blue_audio_source(mackron/dr_libs ${dr_revision} dr_wav.h
    b5e762adf507b1d7ed02bc479475b5520a80522f32fa8e25701c4279e50f5969)
blue_audio_source(mackron/dr_libs ${dr_revision} dr_mp3.h
    bd539c0cafee96a73b6075607aa3caae375ca1eda7eeb8479b87b33b16212570)
blue_audio_source(mackron/dr_libs ${dr_revision} dr_flac.h
    bd569c910a7c465e481fd50af84e2871e81e2154e30ac510d98f953cc0d5a546)
blue_audio_source(nothings/stb 21866938dc8288aec83f31bb02e655a0d3847cd7 stb_vorbis.c
    97a8febc738e6a29fafc8d8bc557c7f17ad3db7ba6544485f59395cc6008b764)
