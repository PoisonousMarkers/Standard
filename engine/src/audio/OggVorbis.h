#pragma once
// Ogg Vorbis decoding for Audio::loadFile (stb_vorbis). Music and ambience loops are
// long, so games ship them as .ogg rather than as WAV files ten times the size.
#include "core/Types.h"
#include <SDL3/SDL_audio.h>
#include <string>
#include <vector>

namespace sd {

// True if the bytes start like an Ogg stream ("OggS").
bool looksLikeOgg(const void* bytes, size_t size);

// Decodes a whole Ogg Vorbis file held in memory to interleaved signed 16-bit PCM.
// On success fills `spec` (SDL_AUDIO_S16, the file's channels and rate) and `pcm`;
// on failure returns false and says why in `error`.
bool decodeOggVorbis(const void* bytes, size_t size, SDL_AudioSpec& spec, std::vector<u8>& pcm, std::string& error);

} // namespace sd
