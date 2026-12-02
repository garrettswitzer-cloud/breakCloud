#pragma once
// Robust audio file reading.
//
// Ableton Live keeps a freshly recorded WAV file open, and its header may not be
// final yet (data size 0 or wrong). JUCE's reader then sees an empty or broken file.
// This reader:
//   1. tries the normal JUCE reader on the file,
//   2. if that fails or gives (almost) no audio, reads the raw bytes with full sharing
//      and tries again from memory,
//   3. for RIFF/WAVE data, parses the file itself and repairs the data size from the
//      real file size (PCM 8/16/24/32-bit and 32/64-bit float).
// Every result comes with a reason text for the UI.

#include <juce_audio_formats/juce_audio_formats.h>
#include <fstream>

namespace bc
{
struct LoadedAudio
{
    juce::AudioBuffer<float> audio;
    double sampleRate = 0.0;
    juce::String how;    // "normal", "from memory", "repaired WAV header"
    juce::String error;  // empty on success
    bool ok() const { return error.isEmpty() && audio.getNumSamples() > 0; }
};

namespace detail
{
inline juce::uint32 le32 (const juce::uint8* p) { return (juce::uint32) p[0] | ((juce::uint32) p[1] << 8) | ((juce::uint32) p[2] << 16) | ((juce::uint32) p[3] << 24); }
inline juce::uint16 le16 (const juce::uint8* p) { return (juce::uint16) (p[0] | (p[1] << 8)); }

/** Reads a whole file. Uses std::ifstream as a second try, because it opens with full sharing on Windows. */
inline bool readAllBytes (const juce::File& f, juce::MemoryBlock& out)
{
    if (f.loadFileAsData (out) && out.getSize() > 0)
        return true;

    std::ifstream in (f.getFullPathName().toStdString(), std::ios::binary);
   #if JUCE_WINDOWS
    if (! in.is_open())
        in.open (f.getFullPathName().toWideCharPointer(), std::ios::binary);
   #endif
    if (! in.is_open()) return false;
    in.seekg (0, std::ios::end);
    const auto size = (std::streamoff) in.tellg();
    if (size <= 0) return false;
    in.seekg (0, std::ios::beg);
    out.setSize ((size_t) size);
    in.read (static_cast<char*> (out.getData()), size);
    return in.gcount() == size;
}
} // namespace detail

/** Parses RIFF/WAVE bytes, and repairs a data chunk size of 0, 0xFFFFFFFF or past the end of the file. */
inline bool readWavLenient (const void* data, size_t size, LoadedAudio& out, int maxSeconds)
{
    const auto* b = static_cast<const juce::uint8*> (data);
    if (size < 44 || std::memcmp (b, "RIFF", 4) != 0 || std::memcmp (b + 8, "WAVE", 4) != 0)
        return false;

    int channels = 0, bits = 0, format = 0;
    double rate = 0;
    size_t pos = 12;
    size_t dataStart = 0, dataSize = 0;

    while (pos + 8 <= size)
    {
        const juce::uint32 chunkSize = detail::le32 (b + pos + 4);
        if (std::memcmp (b + pos, "fmt ", 4) == 0 && pos + 8 + 16 <= size)
        {
            format = detail::le16 (b + pos + 8);
            channels = detail::le16 (b + pos + 10);
            rate = detail::le32 (b + pos + 12);
            bits = detail::le16 (b + pos + 22);
            if (format == 0xFFFE && chunkSize >= 40 && pos + 8 + 26 <= size)   // WAVE_FORMAT_EXTENSIBLE: sub-format
                format = detail::le16 (b + pos + 8 + 24);
        }
        else if (std::memcmp (b + pos, "data", 4) == 0)
        {
            dataStart = pos + 8;
            const size_t available = size - dataStart;
            dataSize = (chunkSize == 0 || chunkSize == 0xFFFFFFFFu || chunkSize > available) ? available : chunkSize;
            break;
        }
        // An unfinished chunk size can be 0 or huge: stop walking if it points past the end
        if (chunkSize == 0 || pos + 8 + chunkSize > size) break;
        pos += 8 + chunkSize + (chunkSize & 1);
    }

    if (dataStart == 0 || channels <= 0 || rate <= 0 || bits <= 0)
    {
        out.error = "WAV file has no readable format or data chunk";
        return true;
    }

    const bool isFloat = format == 3;
    const int bytesPer = bits / 8;
    if (! ((format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (isFloat && (bits == 32 || bits == 64))))
    {
        out.error = "WAV encoding not supported (format " + juce::String (format) + ", " + juce::String (bits) + " bit)";
        return true;
    }

    const int useCh = juce::jmin (2, channels);
    juce::int64 frames = (juce::int64) (dataSize / (size_t) (bytesPer * channels));
    frames = juce::jmin (frames, (juce::int64) (rate * maxSeconds));
    out.audio.setSize (useCh, (int) frames);
    out.sampleRate = rate;

    for (juce::int64 f = 0; f < frames; ++f)
    {
        const juce::uint8* frame = b + dataStart + (size_t) f * (size_t) (bytesPer * channels);
        for (int c = 0; c < useCh; ++c)
        {
            const juce::uint8* s = frame + c * bytesPer;
            float v = 0.0f;
            if (isFloat && bits == 32)      { float x; std::memcpy (&x, s, 4); v = x; }
            else if (isFloat && bits == 64) { double x; std::memcpy (&x, s, 8); v = (float) x; }
            else if (bits == 8)             v = ((float) s[0] - 128.0f) / 128.0f;
            else if (bits == 16)            v = (float) (juce::int16) detail::le16 (s) / 32768.0f;
            else if (bits == 24)            v = (float) (((juce::int32) ((juce::uint32) s[0] << 8 | (juce::uint32) s[1] << 16 | (juce::uint32) s[2] << 24)) >> 8) / 8388608.0f;
            else                            v = (float) ((double) (juce::int32) detail::le32 (s) / 2147483648.0);
            out.audio.setSample (c, (int) f, std::isfinite (v) ? v : 0.0f);
        }
    }
    out.how = "repaired WAV header";
    return true;
}

/** Reads up to maxSeconds of an audio file, as robustly as possible. */
inline LoadedAudio readAudioFile (juce::AudioFormatManager& formats, const juce::File& file, int maxSeconds = 60)
{
    LoadedAudio out;

    if (! file.existsAsFile())
    {
        out.error = "file not found";
        return out;
    }

    auto fromReader = [&] (juce::AudioFormatReader& r, const juce::String& how)
    {
        const auto len = (int) juce::jmin (r.lengthInSamples, (juce::int64) (r.sampleRate * maxSeconds));
        if (len <= 1024) return false;
        const int nch = (int) juce::jlimit (1u, 2u, r.numChannels);
        out.audio.setSize (nch, len);
        r.read (&out.audio, 0, len, 0, true, nch > 1);
        out.sampleRate = r.sampleRate;
        out.how = how;
        return true;
    };

    // 1. The normal way
    if (std::unique_ptr<juce::AudioFormatReader> r (formats.createReaderFor (file)); r != nullptr)
        if (fromReader (*r, "normal"))
            return out;

    // 2. Raw bytes (full sharing), then the JUCE readers from memory
    juce::MemoryBlock bytes;
    if (! detail::readAllBytes (file, bytes))
    {
        out.error = "the file cannot be opened. Another program may hold it (Live does this with WAV files it has just recorded)";
        return out;
    }

    {
        // RIFF/WAVE bytes go to the WAV reader only, so other readers (MP3) do not try to sniff them
        const bool isRiff = bytes.getSize() >= 12 && std::memcmp (bytes.getData(), "RIFF", 4) == 0;
        auto stream = std::make_unique<juce::MemoryInputStream> (bytes, false);
        std::unique_ptr<juce::AudioFormatReader> r;
        if (isRiff) r.reset (juce::WavAudioFormat().createReaderFor (stream.release(), true));
        else        r.reset (formats.createReaderFor (std::move (stream)));
        if (r != nullptr && fromReader (*r, "from memory"))
            return out;
    }

    // 3. Lenient WAV parse (unfinished header)
    if (readWavLenient (bytes.getData(), bytes.getSize(), out, maxSeconds))
    {
        if (out.error.isEmpty() && out.audio.getNumSamples() <= 1024)
            out.error = "the file has no audio yet (Live may still be writing it)";
        return out;
    }

    out.error = "not a supported audio file (" + file.getFileExtension() + ")";
    return out;
}
} // namespace bc
