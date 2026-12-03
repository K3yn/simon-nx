#include "MediaPlayer.h"
#include "RomfsIO.h"
#include "DebugOverlay.h"
#include "FileBrowser.h"
#include "UIFonts.h"
#include "DrawControls.h"

#include <switch.h>
#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <algorithm>
#include <cmath>
#include <vector>
#include <errno.h>

extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <libswresample/swresample.h>
#include <libavutil/imgutils.h>
#include <libavutil/samplefmt.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>
#include <libavutil/channel_layout.h>
#include <libavutil/dict.h>
}

static const int TOUCH_DRAG_THRESHOLD = 8;

// ======================================================
// SELECTOR CENTRAL DE PISTAS
// ======================================================
enum class TrackSelectorType {
    None,
    Audio,
    Subtitle
};

static TrackSelectorType trackSelectorType = TrackSelectorType::None;
static int trackSelectorIndex = 0;
static int trackSelectorPreviousDirection = 0;
static Uint32 trackSelectorNextNavTick = 0;

static std::string subtitleRawText;
static std::string subtitleRawAss;

const std::string& getSubtitleRawText() { return subtitleRawText; }
const std::string& getSubtitleRawAss() { return subtitleRawAss; }

static void formatTime(double seconds, char* buf, size_t maxLen) {
    if (seconds < 0) seconds = 0;
    int totalSecs = (int)seconds;
    int hours = totalSecs / 3600;
    int minutes = (totalSecs % 3600) / 60;
    int secs = totalSecs % 60;

    if (hours > 0) {
        snprintf(buf, maxLen, "%d:%02d:%02d", hours, minutes, secs);
    } else {
        snprintf(buf, maxLen, "%d:%02d", minutes, secs);
    }
}

static void cleanupDecoderResources(PlayerResources& p) {
    trackSelectorType = TrackSelectorType::None;
    trackSelectorIndex = 0;
    trackSelectorPreviousDirection = 0;
    trackSelectorNextNavTick = 0;
    if (p.swr) { swr_free(&p.swr); p.swr = nullptr; }
    if (p.audioDecoder) { avcodec_free_context(&p.audioDecoder); p.audioDecoder = nullptr; }
    if (p.subtitleDecoder) { avcodec_free_context(&p.subtitleDecoder); p.subtitleDecoder = nullptr; }
    p.activeSubtitleText.clear();
    p.subtitleStartSec = 0.0;
    p.subtitleEndSec = 0.0;
    subtitleRawText.clear();
    subtitleRawAss.clear();
    if (p.audioFrame) { av_frame_free(&p.audioFrame); p.audioFrame = nullptr; }
    if (p.packet) { av_packet_free(&p.packet); p.packet = nullptr; }
    if (p.frame) { av_frame_free(&p.frame); p.frame = nullptr; }
    if (p.rgbBuffer) { av_free(p.rgbBuffer); p.rgbBuffer = nullptr; }
    if (p.sws) { sws_freeContext(p.sws); p.sws = nullptr; }
    if (p.decoder) { avcodec_free_context(&p.decoder); p.decoder = nullptr; }
    if (p.format) { p.format->pb = nullptr; avformat_close_input(&p.format); p.format = nullptr; }
    if (p.io) { avio_context_free(&p.io); p.io = nullptr; }
    if (p.videoFile) { fclose(p.videoFile); p.videoFile = nullptr; }
    if (p.texture) { SDL_DestroyTexture(p.texture); p.texture = nullptr; }
    p.audioIndex = -1;
    p.videoIndex = -1;
    p.audioTracks.clear();
    p.subtitleTracks.clear();
    p.selectedAudioTrack = -1;
    p.selectedSubtitleTrack = -1;
    p.width = 0;
    p.height = 0;
}

static void waitForExit(PadState& pad) {
    while (true) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus) break;
        SDL_Delay(10);
    }
}

static bool initializeSDL(PlayerResources& p, SDL_Renderer* renderer) {
    if (!renderer) return false;
    p.renderer = renderer;
    return true;
}

static bool openPlaybackAudio(PlayerResources& p) {
    SDL_AudioSpec targetSpec;
    SDL_zero(targetSpec);
    targetSpec.freq = 48000;
    targetSpec.format = AUDIO_S16SYS;
    targetSpec.channels = 2;
    targetSpec.samples = 1024;
    targetSpec.callback = nullptr;

    SDL_AudioSpec obtainedSpec;
    p.audioDevice = SDL_OpenAudioDevice(nullptr, 0, &targetSpec, &obtainedSpec, 0);
    if (p.audioDevice == 0) return false;

    SDL_PauseAudioDevice(p.audioDevice, 0);
    return true;
}

static void closePlaybackAudio(PlayerResources& p) {
    if (!p.audioDevice) return;
    SDL_PauseAudioDevice(p.audioDevice, 1);
    SDL_ClearQueuedAudio(p.audioDevice);
    SDL_CloseAudioDevice(p.audioDevice);
    p.audioDevice = 0;
}

static bool createAudioTrackDecoder(PlayerResources& p, int streamIndex,
                                    AVCodecContext** decoderOut, SwrContext** swrOut,
                                    DebugInfo& debug) {
    *decoderOut = nullptr;
    *swrOut = nullptr;

    if (!p.format || streamIndex < 0 || streamIndex >= (int)p.format->nb_streams) {
        setError(debug, "INVALID AUDIO STREAM");
        return false;
    }

    AVStream* stream = p.format->streams[streamIndex];
    if (!stream || !stream->codecpar || stream->codecpar->codec_type != AVMEDIA_TYPE_AUDIO) {
        setError(debug, "SELECTED STREAM IS NOT AUDIO");
        return false;
    }

    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        setError(debug, "AUDIO CODEC NOT AVAILABLE");
        return false;
    }

    AVCodecContext* newDecoder = avcodec_alloc_context3(codec);
    if (!newDecoder) {
        setError(debug, "AUDIO DECODER ALLOCATION FAILED");
        return false;
    }

    int ret = avcodec_parameters_to_context(newDecoder, stream->codecpar);
    if (ret < 0) {
        setAvError(debug, "AUDIO DECODER CONFIG FAILED", ret);
        avcodec_free_context(&newDecoder);
        return false;
    }

    ret = avcodec_open2(newDecoder, codec, nullptr);
    if (ret < 0) {
        setAvError(debug, "AUDIO DECODER OPEN FAILED", ret);
        avcodec_free_context(&newDecoder);
        return false;
    }

    AVChannelLayout outputLayout = AV_CHANNEL_LAYOUT_STEREO;
    SwrContext* newSwr = nullptr;
    ret = swr_alloc_set_opts2(
        &newSwr,
        &outputLayout, AV_SAMPLE_FMT_S16, 48000,
        &newDecoder->ch_layout, newDecoder->sample_fmt, newDecoder->sample_rate,
        0, nullptr
    );
    if (ret < 0 || !newSwr) {
        setAvError(debug, "AUDIO RESAMPLER CONFIG FAILED", ret < 0 ? ret : AVERROR(ENOMEM));
        swr_free(&newSwr);
        avcodec_free_context(&newDecoder);
        return false;
    }

    ret = swr_init(newSwr);
    if (ret < 0) {
        setAvError(debug, "AUDIO RESAMPLER INIT FAILED", ret);
        swr_free(&newSwr);
        avcodec_free_context(&newDecoder);
        return false;
    }

    *decoderOut = newDecoder;
    *swrOut = newSwr;
    return true;
}

static bool switchAudioTrack(PlayerResources& p, int streamIndex,
                             PlaybackState& playback, DebugInfo& debug) {
    if (streamIndex == p.audioIndex) return true;

    AVCodecContext* newDecoder = nullptr;
    SwrContext* newSwr = nullptr;
    if (!createAudioTrackDecoder(p, streamIndex, &newDecoder, &newSwr, debug))
        return false;

    if (p.audioDevice) {
        SDL_PauseAudioDevice(p.audioDevice, 1);
        SDL_ClearQueuedAudio(p.audioDevice);
    }

    if (p.swr) swr_free(&p.swr);
    if (p.audioDecoder) avcodec_free_context(&p.audioDecoder);

    p.audioDecoder = newDecoder;
    p.swr = newSwr;
    p.audioIndex = streamIndex;
    p.selectedAudioTrack = streamIndex;

    if (p.audioFrame) av_frame_unref(p.audioFrame);

    if (p.audioDevice)
        SDL_PauseAudioDevice(p.audioDevice, playback.paused ? 1 : 0);

    return true;
}

static bool createSubtitleTrackDecoder(PlayerResources& p, int streamIndex,
                                       AVCodecContext** decoderOut, DebugInfo& debug) {
    *decoderOut = nullptr;
    if (!p.format || streamIndex < 0 || streamIndex >= (int)p.format->nb_streams) {
        setError(debug, "INVALID SUBTITLE STREAM");
        return false;
    }

    AVStream* stream = p.format->streams[streamIndex];
    if (!stream || !stream->codecpar || stream->codecpar->codec_type != AVMEDIA_TYPE_SUBTITLE) {
        setError(debug, "SELECTED STREAM IS NOT SUBTITLE");
        return false;
    }

    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        setError(debug, "SUBTITLE CODEC NOT AVAILABLE");
        return false;
    }

    AVCodecContext* decoder = avcodec_alloc_context3(codec);
    if (!decoder) {
        setError(debug, "SUBTITLE DECODER ALLOCATION FAILED");
        return false;
    }

    int ret = avcodec_parameters_to_context(decoder, stream->codecpar);
    if (ret >= 0) ret = avcodec_open2(decoder, codec, nullptr);
    if (ret < 0) {
        setAvError(debug, "SUBTITLE DECODER OPEN FAILED", ret);
        avcodec_free_context(&decoder);
        return false;
    }

    *decoderOut = decoder;
    return true;
}

static bool switchSubtitleTrack(PlayerResources& p, int streamIndex, DebugInfo& debug) {
    if (streamIndex == p.selectedSubtitleTrack) return true;

    AVCodecContext* newDecoder = nullptr;
    if (streamIndex >= 0 && !createSubtitleTrackDecoder(p, streamIndex, &newDecoder, debug))
        return false;

    if (p.subtitleDecoder) avcodec_free_context(&p.subtitleDecoder);

    p.subtitleDecoder = newDecoder;
    p.selectedSubtitleTrack = streamIndex;
    p.activeSubtitleText.clear();
    p.subtitleStartSec = 0.0;
    p.subtitleEndSec = 0.0;

    subtitleRawText.clear();
    subtitleRawAss.clear();

    return true;
}

std::string cleanAssSubtitle(const char* ass) {
    if (!ass) return {};
    std::string text(ass);

    if (text.rfind("Dialogue:", 0) == 0) text.erase(0, 9);

    size_t comma = 0;
    int commasFound = 0;
    while ((comma = text.find(',', comma)) != std::string::npos) {
        std::string prefix = text.substr(0, comma);
        if (prefix.find("Default") != std::string::npos || 
            prefix.find("Style") != std::string::npos || 
            (commasFound >= 3 && std::all_of(prefix.begin(), prefix.end(), [](char c){ return std::isdigit(c) || c == ',' || c == ' ' || c == '-'; }))) {
            text.erase(0, comma + 1);
            comma = 0;
            commasFound = 0;
            continue;
        }
        ++comma;
        ++commasFound;
        if (commasFound >= 9) {
            text.erase(0, comma);
            break;
        }
    }

    std::string clean;
    bool inTag = false;
    for (size_t i = 0; i < text.length(); ++i) {
        char ch = text[i];
        if (ch == '{') { inTag = true; continue; }
        if (ch == '}') { inTag = false; continue; }
        if (inTag) continue;

        if (ch == '\\') {
            if (i + 1 < text.length()) {
                char nextCh = text[i + 1];
                if (nextCh == 'N' || nextCh == 'n') {
                    clean.push_back('\n');
                    ++i;
                    continue;
                } else if (nextCh == 'h') {
                    clean.push_back(' ');
                    ++i;
                    continue;
                }
            }
        } else {
            clean.push_back(ch);
        }
    }

    size_t start = clean.find_first_not_of(" \t\r\n,");
    size_t end = clean.find_last_not_of(" \t\r\n");
    if (start == std::string::npos || end == std::string::npos) return {};

    return clean.substr(start, end - start + 1);
}

static void decodeSubtitlePacket(PlayerResources& p, AVPacket* packet) {
    if (!p.subtitleDecoder || !packet || packet->stream_index != p.selectedSubtitleTrack) return;

    AVSubtitle subtitle{};
    int gotSubtitle = 0;
    int ret = avcodec_decode_subtitle2(p.subtitleDecoder, &subtitle, &gotSubtitle, packet);
    if (ret < 0 || !gotSubtitle) return;

    std::string text;
    subtitleRawText.clear();
    subtitleRawAss.clear();

    for (unsigned int i = 0; i < subtitle.num_rects; ++i) {
        AVSubtitleRect* rect = subtitle.rects[i];
        if (!rect) continue;

        std::string rawInput = "";
        if (rect->ass && *rect->ass) rawInput = rect->ass;
        else if (rect->text && *rect->text) rawInput = rect->text;

        if (!rawInput.empty()) {
            std::string cleaned = cleanAssSubtitle(rawInput.c_str());
            if (cleaned.empty()) cleaned = rawInput;

            subtitleRawAss = rawInput;
            subtitleRawText = cleaned;

            if (!text.empty()) text += " ";
            text += cleaned;
        }
    }

    if (!text.empty()) {
        AVStream* stream = p.format->streams[p.selectedSubtitleTrack];
        int64_t pts = packet->pts != AV_NOPTS_VALUE ? packet->pts : packet->dts;
        double packetTime = 0.0;

        if (pts != AV_NOPTS_VALUE) {
            packetTime = pts * av_q2d(stream->time_base);

            AVStream* videoStream = p.format->streams[p.videoIndex];
            double videoStart = 0.0;

            if (videoStream && videoStream->start_time != AV_NOPTS_VALUE) {
                videoStart = videoStream->start_time * av_q2d(videoStream->time_base);
            } else if (p.format->start_time != AV_NOPTS_VALUE) {
                videoStart = (double)p.format->start_time / AV_TIME_BASE;
            }

            packetTime -= videoStart;
        }

        double start = packetTime + (double)subtitle.start_display_time / 1000.0;
        double end = packetTime + (double)subtitle.end_display_time / 1000.0;

        if (end <= start) end = start + 5.0;

        p.activeSubtitleText = text;
        p.subtitleStartSec = start;
        p.subtitleEndSec = end;
    }

    avsubtitle_free(&subtitle);
}

static double currentPlaybackSeconds(const PlaybackState& playback) {
    double seconds = playback.timelineOffsetSec;
    if (playback.clockStarted) {
        uint32_t now = SDL_GetTicks();
        uint32_t active = (uint32_t)((double)(now - playback.clockStart - playback.totalPausedTicks) * playback.playbackSpeed);
        if (playback.paused) active -= (uint32_t)((double)(now - playback.pauseStartedAt) * playback.playbackSpeed);
        if ((int32_t)active < 0) active = 0;
        seconds += (double)active / 1000.0;
    }
    return seconds;
}

static void setPlaybackPaused(
    PlayerResources& p,
    PlaybackState& playback,
    bool paused
) {
    if (playback.paused == paused) return;

    const uint32_t now = SDL_GetTicks();

    if (paused) {
        playback.pauseStartedAt = now;
    } else {
        if (playback.pauseStartedAt != 0) {
            playback.totalPausedTicks += now - playback.pauseStartedAt;
        }
        playback.pauseStartedAt = 0;
    }

    playback.paused = paused;

    if (p.audioDevice) {
        SDL_PauseAudioDevice(p.audioDevice, paused ? 1 : 0);
    }
}

// CORREGIDO: Uso de fseeko/ftello de 64 bits para evitar desbordamiento en archivos > 2GB
static bool checkVideoFile(DebugInfo& debug, const std::string& path) {
    FILE* file = fopen(path.c_str(), "rb");
    if (!file) {
        setError(debug, "VIDEO NOT FOUND ON SD CARD");
        return false;
    }
    if (fseeko(file, 0, SEEK_END) == 0) {
        debug.fileSize = (int64_t)ftello(file);
    }
    fclose(file);
    if (debug.fileSize <= 0) {
        setError(debug, "VIDEO FILE EMPTY");
        return false;
    }
    return true;
}

static MediaTrack buildMediaTrack(AVStream* stream, int streamIndex) {
    MediaTrack track;
    track.streamIndex = streamIndex;
    if (!stream || !stream->codecpar) return track;

    const AVDictionaryEntry* entry = av_dict_get(stream->metadata, "language", nullptr, 0);
    if (entry && entry->value) track.language = entry->value;

    entry = av_dict_get(stream->metadata, "title", nullptr, 0);
    if (entry && entry->value) track.title = entry->value;

    track.codec = avcodec_get_name(stream->codecpar->codec_id);
    return track;
}

static void detectMediaTracks(PlayerResources& p) {
    p.audioTracks.clear();
    p.subtitleTracks.clear();
    p.audioIndex = -1;
    p.selectedAudioTrack = -1;
    p.selectedSubtitleTrack = -1;

    if (!p.format) return;

    for (unsigned int i = 0; i < p.format->nb_streams; ++i) {
        AVStream* stream = p.format->streams[i];
        if (!stream || !stream->codecpar) continue;

        if (stream->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) {
            p.audioTracks.push_back(buildMediaTrack(stream, (int)i));
        } else if (stream->codecpar->codec_type == AVMEDIA_TYPE_SUBTITLE) {
            p.subtitleTracks.push_back(buildMediaTrack(stream, (int)i));
        }
    }

    if (!p.audioTracks.empty()) {
        p.audioIndex = p.audioTracks[0].streamIndex;
        p.selectedAudioTrack = p.audioIndex;
    }
}

static bool initializeDecoder(PlayerResources& p, DebugInfo& debug, const std::string& path) {
    setState(debug, "OPENING SD CARD VIDEO");

    p.videoFile = fopen(path.c_str(), "rb");
    if (!p.videoFile) {
        setError(debug, "SD CARD FILE OPEN FAILED");
        return false;
    }

    p.format = avformat_alloc_context();
    if (!p.format) {
        setError(debug, "FORMAT ALLOCATION FAILED");
        return false;
    }

    const int ioBufferSize = 32768;
    uint8_t* ioBuffer = (uint8_t*)av_malloc(ioBufferSize);
    if (!ioBuffer) {
        setError(debug, "IO BUFFER ALLOCATION FAILED");
        return false;
    }

    p.io = avio_alloc_context(ioBuffer, ioBufferSize, 0, p.videoFile, readRomfs, nullptr, seekRomfs);
    if (!p.io) {
        av_free(ioBuffer);
        setError(debug, "AVIO CREATION FAILED");
        return false;
    }

    p.format->pb = p.io;
    p.format->flags |= AVFMT_FLAG_CUSTOM_IO;

    setState(debug, "OPENING FFMPEG");
    int ret = avformat_open_input(&p.format, nullptr, nullptr, nullptr);
    if (ret < 0) {
        setAvError(debug, "OPEN VIDEO FAILED", ret);
        return false;
    }

    setState(debug, "READING STREAMS");
    ret = avformat_find_stream_info(p.format, nullptr);
    if (ret < 0) {
        setAvError(debug, "STREAM INFO FAILED", ret);
        return false;
    }

    p.videoIndex = -1;
    for (unsigned int i = 0; i < p.format->nb_streams; i++) {
        if (p.format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            p.videoIndex = (int)i;
            break;
        }
    }

    if (p.videoIndex < 0) {
        setError(debug, "NO VIDEO STREAM FOUND");
        return false;
    }

    detectMediaTracks(p);

    if (p.audioIndex >= 0) {
        if (!createAudioTrackDecoder(p, p.audioIndex, &p.audioDecoder, &p.swr, debug))
            return false;
    }

    p.audioFrame = av_frame_alloc();

    AVStream* stream = p.format->streams[p.videoIndex];
    setState(debug, "OPENING DECODER");

    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    if (!codec) {
        setError(debug, "CODEC NOT AVAILABLE");
        return false;
    }

    strncpy(debug.codec, codec->name, sizeof(debug.codec) - 1);
    debug.codec[sizeof(debug.codec) - 1] = '\0';

    p.decoder = avcodec_alloc_context3(codec);
    if (!p.decoder) {
        setError(debug, "DECODER ALLOCATION FAILED");
        return false;
    }

    ret = avcodec_parameters_to_context(p.decoder, stream->codecpar);
    if (ret < 0) {
        setAvError(debug, "DECODER CONFIG FAILED", ret);
        return false;
    }

    ret = avcodec_open2(p.decoder, codec, nullptr);
    if (ret < 0) {
        setAvError(debug, "DECODER OPEN FAILED", ret);
        return false;
    }

    p.width = p.decoder->width;
    p.height = p.decoder->height;

    if (p.width <= 0 || p.height <= 0 || p.width > 4096 || p.height > 4096) {
        setError(debug, "INVALID VIDEO RESOLUTION");
        return false;
    }

    p.texture = SDL_CreateTexture(p.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, p.width, p.height);
    if (!p.texture) {
        setError(debug, SDL_GetError());
        return false;
    }

    return true;
}

static void seekVideo(PlayerResources& p, PlaybackState& playback, double targetSec) {
    if (!p.format || p.format->duration <= 0 || p.videoIndex < 0) return;

    double totalSec = (double)p.format->duration / AV_TIME_BASE;
    if (targetSec < 0.0) targetSec = 0.0;
    if (targetSec > totalSec) targetSec = totalSec;

    const int64_t targetTs = (int64_t)(targetSec * AV_TIME_BASE);
    AVStream* videoStream = p.format->streams[p.videoIndex];

    int64_t absoluteTargetTs = targetTs;
    if (p.format->start_time != AV_NOPTS_VALUE)
        absoluteTargetTs += p.format->start_time;

    const int64_t targetPts = av_rescale_q(
        absoluteTargetTs,
        AV_TIME_BASE_Q,
        videoStream->time_base
    );

    if (av_seek_frame(p.format, p.videoIndex, targetPts, AVSEEK_FLAG_BACKWARD) >= 0) {

        avcodec_flush_buffers(p.decoder);
        if (p.audioDecoder) avcodec_flush_buffers(p.audioDecoder);
        if (p.subtitleDecoder) avcodec_flush_buffers(p.subtitleDecoder);
        p.activeSubtitleText.clear();
        p.subtitleStartSec = 0.0;
        p.subtitleEndSec = 0.0;

        if (p.audioDevice) SDL_ClearQueuedAudio(p.audioDevice);

        if (p.swr) {
            swr_close(p.swr);
            swr_init(p.swr);
        }

        playback.firstPts = targetPts;
        playback.frameNumber = 0;
        playback.timelineOffsetSec = targetSec;

        const uint32_t seekTick = SDL_GetTicks();
        playback.clockStart = seekTick;
        playback.totalPausedTicks = 0;
        playback.pauseStartedAt = playback.paused ? seekTick : 0;
        playback.clockStarted = true;

        playback.audioSeekTargetSec = targetSec;
        playback.audioNeedsSeekTrim = (p.audioIndex >= 0 && p.audioDecoder != nullptr);
        playback.resumeAudioAfterSeek = (p.audioDevice != 0);
        if (playback.resumeAudioAfterSeek) SDL_PauseAudioDevice(p.audioDevice, 1);
        playback.seekFramePending = true;
        ++playback.seekSerial;
    }
}

static void cyclePlaybackSpeed(PlaybackState& playback) {
    if (playback.playbackSpeed == 0.5f) playback.playbackSpeed = 1.0f;
    else if (playback.playbackSpeed == 1.0f) playback.playbackSpeed = 1.25f;
    else if (playback.playbackSpeed == 1.25f) playback.playbackSpeed = 1.5f;
    else if (playback.playbackSpeed == 1.5f) playback.playbackSpeed = 2.0f;
    else playback.playbackSpeed = 0.5f;

    char buf[32];
    snprintf(buf, sizeof(buf), "Velocidad: %.2fx", playback.playbackSpeed);
    playback.trackNotificationText = buf;
    playback.trackNotificationTimer = SDL_GetTicks();
}

static void saveScreenshot(SDL_Renderer* renderer, int width, int height) {
    SDL_Surface* surface = SDL_CreateRGBSurfaceWithFormat(0, width, height, 32, SDL_PIXELFORMAT_RGBA32);
    if (!surface) return;

    if (SDL_RenderReadPixels(renderer, nullptr, SDL_PIXELFORMAT_RGBA32, surface->pixels, surface->pitch) == 0) {
        char filename[128];
        uint32_t ticks = SDL_GetTicks();
        snprintf(filename, sizeof(filename), "/smea/screenshot_%u.bmp", ticks);
        SDL_SaveBMP(surface, filename);
    }
    SDL_FreeSurface(surface);
}

// ======================================================
// FUNCIONES DEL SELECTOR DE PISTAS
// ======================================================

static int getActiveTrackSelectorIndex(PlayerResources& p) {
    if (trackSelectorType == TrackSelectorType::Audio) {
        for (size_t i = 0; i < p.audioTracks.size(); i++) {
            if (p.audioTracks[i].streamIndex == p.selectedAudioTrack)
                return (int)i;
        }
    }

    if (trackSelectorType == TrackSelectorType::Subtitle) {
        // La posición 0 corresponde a subtítulos desactivados.
        if (p.selectedSubtitleTrack < 0)
            return 0;

        for (size_t i = 0; i < p.subtitleTracks.size(); i++) {
            if (p.subtitleTracks[i].streamIndex == p.selectedSubtitleTrack)
                return (int)i + 1;
        }
    }

    return 0;
}

static void openTrackSelector(PlayerResources& p, TrackSelectorType type) {
    trackSelectorType = type;
    trackSelectorIndex = getActiveTrackSelectorIndex(p);
    trackSelectorPreviousDirection = 0;
    trackSelectorNextNavTick = 0;
}

static int getTrackSelectorCount(PlayerResources& p) {
    if (trackSelectorType == TrackSelectorType::Audio)
        return (int)p.audioTracks.size();

    if (trackSelectorType == TrackSelectorType::Subtitle)
        return (int)p.subtitleTracks.size() + 1;

    return 0;
}

static std::string getTrackSelectorLabel(PlayerResources& p, int index) {
    if (trackSelectorType == TrackSelectorType::Subtitle && index == 0)
        return "Desactivados";

    const MediaTrack* track = nullptr;

    if (trackSelectorType == TrackSelectorType::Audio) {
        if (index >= 0 && index < (int)p.audioTracks.size())
            track = &p.audioTracks[index];
    }
    else if (trackSelectorType == TrackSelectorType::Subtitle) {
        const int trackIndex = index - 1;
        if (trackIndex >= 0 && trackIndex < (int)p.subtitleTracks.size())
            track = &p.subtitleTracks[trackIndex];
    }

    if (!track)
        return "Pista desconocida";

    if (!track->title.empty())
        return track->title;

    if (!track->language.empty())
        return track->language;

    return "Pista " + std::to_string(index + 1);
}

static void drawTrackSelector(PlayerResources& p) {
    if (trackSelectorType == TrackSelectorType::None)
        return;

    const int totalTracks = getTrackSelectorCount(p);
    if (totalTracks <= 0)
        return;

    std::vector<std::string> labels;
    labels.reserve(totalTracks);
    for (int i = 0; i < totalTracks; ++i)
        labels.push_back(getTrackSelectorLabel(p, i));

    const bool isAudio = (trackSelectorType == TrackSelectorType::Audio);
    const int activeIndex = getActiveTrackSelectorIndex(p);
    drawTrackSelectorWindow(p.renderer, isAudio, labels,
                            trackSelectorIndex, activeIndex);
}

static void processInput(PlayerResources& p, PlaybackState& playback, DebugInfo& debug, PadState& pad, bool& backToMenu) {
    SDL_Event event;
    static Uint32 lastLockToggleTick = 0;

    while (SDL_PollEvent(&event)) {
        if (trackSelectorType != TrackSelectorType::None && event.type != SDL_QUIT)
            continue;

        if (event.type == SDL_QUIT) {
            playback.running = false;
            backToMenu = true;
        }
        else if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_FINGERDOWN) {
            int mouseX = 0;
            int mouseY = 0;
            int outputW = 0, outputH = 0;

            SDL_GetRendererOutputSize(p.renderer, &outputW, &outputH);

            if (event.type == SDL_MOUSEBUTTONDOWN) {
                mouseX = event.button.x;
                mouseY = event.button.y;
            } else {
                mouseX = (int)(event.tfinger.x * outputW);
                mouseY = (int)(event.tfinger.y * outputH);
            }

            if (mouseX >= outputW - 70 &&
                mouseX <= outputW - 10 &&
                mouseY >= 10 &&
                mouseY <= 65) {

                Uint32 now = SDL_GetTicks();

                if (!playback.lockIconVisible) {
                    playback.lockIconVisible = true;
                    playback.lockIconLastInteractionTime = now;
                    playback.lockIconHideDelay = 3000;
                    continue;
                }

                if (now - lastLockToggleTick > 250) {
                    lastLockToggleTick = now;

                    playback.screenLocked = !playback.screenLocked;
                    playback.lockIconVisible = true;
                    playback.lockIconLastInteractionTime = now;
                    playback.lockIconHideDelay = 3000;

                    if (playback.screenLocked) {
                        playback.barVisible = false;
                        playback.barLastInteractionTime = 0;
                    }

                    playback.isDraggingVolume = false;
                    playback.isDraggingBrightness = false;
                    playback.volumeTouchPending = false;
                    playback.brightnessTouchPending = false;
                    playback.volumeAngleInitialized = false;
                    playback.brightnessAngleInitialized = false;

                    playback.volumeBarTimer = 0;
                    playback.brightnessBarTimer = 0;

                    playback.trackNotificationText =
                        playback.screenLocked
                        ? "Pantalla Bloqueada (Táctil)"
                        : "Pantalla Desbloqueada";

                    playback.trackNotificationTimer = now;
                }

                continue;
            }

            if (playback.screenLocked) {
                continue;
            }

            if (debug.visible) {
                int panelX = 200;
                int panelY = 80;
                int panelW = outputW - 400;
                int tabY = panelY + 15;
                int tabHeight = 40;
                int tabWidth = (panelW - 40) / 3;

                if (mouseY >= tabY && mouseY <= tabY + tabHeight) {
                    for (int i = 0; i < 3; i++) {
                        int tabX = panelX + 20 + i * tabWidth;

                        if (mouseX >= tabX &&
                            mouseX <= tabX + (tabWidth - 10)) {
                            debug.activeTab = i;
                            break;
                        }
                    }
                    continue;
                }
            }

            bool isMiddleVertical =
                (mouseY >= outputH * 0.35 &&
                 mouseY <= outputH * 0.65);

            if (mouseX < outputW * 0.25 && isMiddleVertical) {
                playback.isDraggingVolume = false;
                playback.isDraggingBrightness = false;

                playback.volumeTouchPending = true;
                playback.brightnessTouchPending = false;

                playback.volumeTouchStartX = mouseX;
                playback.volumeTouchStartY = mouseY;
                playback.volumeAngleInitialized = false;

                playback.volumeBarTimer = SDL_GetTicks();
                playback.brightnessBarTimer = 0;
            }
            else if (mouseX > outputW * 0.75 && isMiddleVertical) {
                playback.isDraggingBrightness = false;
                playback.isDraggingVolume = false;

                playback.brightnessTouchPending = true;
                playback.volumeTouchPending = false;

                playback.brightnessTouchStartX = mouseX;
                playback.brightnessTouchStartY = mouseY;
                playback.brightnessAngleInitialized = false;

                playback.brightnessBarTimer = SDL_GetTicks();
                playback.volumeBarTimer = 0;
            }
            else {
                playback.volumeTouchPending = false;
                playback.brightnessTouchPending = false;

                playback.isDraggingVolume = false;
                playback.isDraggingBrightness = false;

                playback.volumeBarTimer = 0;
                playback.brightnessBarTimer = 0;

                if (!playback.barVisible) {
                    playback.barVisible = true;
                    playback.barLastInteractionTime = SDL_GetTicks();
                }
                else {
                    playback.barLastInteractionTime = SDL_GetTicks();

                    int barWidth = (int)(outputW * 0.65);
                    int barHeight = 12;
                    int barX = (outputW - barWidth) / 2;
                    int barY = outputH - 95;

                    if (mouseX >= barX &&
                        mouseX <= (barX + barWidth) &&
                        mouseY >= barY - 20 &&
                        mouseY <= (barY + barHeight + 20)) {

                        if (p.format && p.format->duration > 0) {
                            double progress =
                                (double)(mouseX - barX) / barWidth;

                            double totalSec =
                                (double)p.format->duration / AV_TIME_BASE;

                            seekVideo(p, playback, progress * totalSec);
                        }
                    }
                    else {
                        int centerX = outputW / 2;
                        int btnY = barY + 49;
                        int btnSize = 42;

                        bool hasMultiAudio = (p.audioTracks.size() > 1);
                        bool hasSubtitles = (!p.subtitleTracks.empty());

                        int btnPlayX    = centerX - 21;
                        int btnRewindX  = btnPlayX - 60;
                        int btnStartX   = btnPlayX - 120;
                        int btnSpeedX   = btnPlayX - 180;
                        int btnAudioX   = hasMultiAudio ? (btnPlayX - 240) : -999;

                        int btnForwardX = btnPlayX + 60;
                        int btnEndX     = btnPlayX + 120;
                        int btnShotX    = btnPlayX + 180;
                        int btnSubX     = hasSubtitles ? (btnPlayX + 240) : -999;

                        double elapsedSec = currentPlaybackSeconds(playback);

                        double totalSec =
                            (p.format && p.format->duration > 0)
                                ? (double)p.format->duration / AV_TIME_BASE
                                : 0.0;

                        if (hasMultiAudio &&
                            mouseX >= btnAudioX &&
                            mouseX <= btnAudioX + btnSize &&
                            mouseY >= btnY &&
                            mouseY <= btnY + btnSize) {

                            openTrackSelector(p, TrackSelectorType::Audio);
                        }
                        else if (mouseX >= btnSpeedX &&
                                 mouseX <= btnSpeedX + btnSize &&
                                 mouseY >= btnY &&
                                 mouseY <= btnY + btnSize) {

                            cyclePlaybackSpeed(playback);
                        }
                        else if (mouseX >= btnStartX &&
                                 mouseX <= btnStartX + btnSize &&
                                 mouseY >= btnY &&
                                 mouseY <= btnY + btnSize) {

                            seekVideo(p, playback, 0.0);
                        }
                        else if (mouseX >= btnRewindX &&
                                 mouseX <= btnRewindX + btnSize &&
                                 mouseY >= btnY &&
                                 mouseY <= btnY + btnSize) {

                            seekVideo(p, playback, elapsedSec - 10.0);
                        }
                        else if (mouseX >= btnPlayX &&
                                 mouseX <= btnPlayX + btnSize &&
                                 mouseY >= btnY &&
                                 mouseY <= btnY + btnSize) {

                            setPlaybackPaused(p, playback, !playback.paused);
                        }
                        else if (mouseX >= btnForwardX &&
                                 mouseX <= btnForwardX + btnSize &&
                                 mouseY >= btnY &&
                                 mouseY <= btnY + btnSize) {

                            seekVideo(p, playback, elapsedSec + 10.0);
                        }
                        else if (mouseX >= btnEndX &&
                                 mouseX <= btnEndX + btnSize &&
                                 mouseY >= btnY &&
                                 mouseY <= btnY + btnSize) {

                            if (totalSec > 0) {
                                seekVideo(p, playback, totalSec);
                            }
                        }
                        else if (mouseX >= btnShotX &&
                                 mouseX <= btnShotX + btnSize &&
                                 mouseY >= btnY &&
                                 mouseY <= btnY + btnSize) {

                            playback.triggerScreenshot = true;
                        }
                        else if (hasSubtitles &&
                                 mouseX >= btnSubX &&
                                 mouseX <= btnSubX + btnSize &&
                                 mouseY >= btnY &&
                                 mouseY <= btnY + btnSize) {

                            openTrackSelector(p, TrackSelectorType::Subtitle);
                        }
                    }
                }
            }
        }
        else if (event.type == SDL_MOUSEMOTION ||
                 event.type == SDL_FINGERMOTION) {

            if (playback.screenLocked) {
                continue;
            }

            int mouseX = 0;
            int mouseY = 0;
            int outputW = 0;
            int outputH = 0;

            SDL_GetRendererOutputSize(p.renderer, &outputW, &outputH);

            if (event.type == SDL_MOUSEMOTION) {
                mouseX = event.motion.x;
                mouseY = event.motion.y;
            } else {
                mouseX = (int)(event.tfinger.x * outputW);
                mouseY = (int)(event.tfinger.y * outputH);
            }

            if (playback.volumeTouchPending) {
                int dx = mouseX - playback.volumeTouchStartX;
                int dy = mouseY - playback.volumeTouchStartY;
                if ((dx * dx + dy * dy) >=
                    (TOUCH_DRAG_THRESHOLD * TOUCH_DRAG_THRESHOLD)) {
                    playback.volumeTouchPending = false;
                    playback.isDraggingVolume = true;
                    playback.volumeAngleInitialized = false;
                }
            }

            if (playback.brightnessTouchPending) {
                int dx = mouseX - playback.brightnessTouchStartX;
                int dy = mouseY - playback.brightnessTouchStartY;
                if ((dx * dx + dy * dy) >=
                    (TOUCH_DRAG_THRESHOLD * TOUCH_DRAG_THRESHOLD)) {
                    playback.brightnessTouchPending = false;
                    playback.isDraggingBrightness = true;
                    playback.brightnessAngleInitialized = false;
                }
            }

            const float TWO_PI = 6.28318530718f;
            const float MIN_CONTROL_RADIUS = 20.0f;

            if (playback.isDraggingVolume) {
                float dx = (float)mouseX - 100.0f;
                float dy = (float)mouseY - (outputH / 2.0f);
                float radius = std::sqrt(dx * dx + dy * dy);

                if (radius >= MIN_CONTROL_RADIUS) {
                    float angle = std::atan2(dy, dx);
                    if (!playback.volumeAngleInitialized) {
                        playback.volumeLastAngle = angle;
                        playback.volumeAngleInitialized = true;
                    } else {
                        float delta = angle - playback.volumeLastAngle;
                        while (delta > 3.14159265359f) delta -= TWO_PI;
                        while (delta < -3.14159265359f) delta += TWO_PI;
                        playback.volumeLevel = std::clamp(
                            playback.volumeLevel + delta / TWO_PI, 0.0f, 1.0f);
                        playback.volumeLastAngle = angle;
                    }
                } else {
                    playback.volumeAngleInitialized = false;
                }

                playback.volumeBarTimer = SDL_GetTicks();
            }
            else if (playback.isDraggingBrightness) {
                float dx = (float)mouseX - (outputW - 100.0f);
                float dy = (float)mouseY - (outputH / 2.0f);
                float radius = std::sqrt(dx * dx + dy * dy);

                if (radius >= MIN_CONTROL_RADIUS) {
                    float angle = std::atan2(dy, dx);
                    if (!playback.brightnessAngleInitialized) {
                        playback.brightnessLastAngle = angle;
                        playback.brightnessAngleInitialized = true;
                    } else {
                        float delta = angle - playback.brightnessLastAngle;
                        while (delta > 3.14159265359f) delta -= TWO_PI;
                        while (delta < -3.14159265359f) delta += TWO_PI;
                        playback.brightnessLevel = std::clamp(
                            playback.brightnessLevel + delta / TWO_PI, 0.0f, 1.0f);
                        playback.brightnessLastAngle = angle;
                    }
                } else {
                    playback.brightnessAngleInitialized = false;
                }

                playback.brightnessBarTimer = SDL_GetTicks();
            }
        }
        else if (event.type == SDL_MOUSEBUTTONUP ||
                 event.type == SDL_FINGERUP) {

            playback.isDraggingVolume = false;
            playback.isDraggingBrightness = false;

            playback.volumeTouchPending = false;
            playback.brightnessTouchPending = false;
            playback.volumeAngleInitialized = false;
            playback.brightnessAngleInitialized = false;

            uint32_t now = SDL_GetTicks();

            if (playback.volumeBarTimer > 0) {
                playback.volumeBarTimer = now;
            }
            else if (playback.brightnessBarTimer > 0) {
                playback.brightnessBarTimer = now;
            }
        }
    }

    padUpdate(&pad);

    u64 buttons = padGetButtonsDown(&pad);
    u64 buttonsHeld = padGetButtons(&pad);

    HidAnalogStickState debugStick = padGetStickPos(&pad, 0);

    // Mientras el selector está abierto, solo procesa su navegación y sus
    // botones A/B. El vídeo y el audio continúan reproduciéndose normalmente.
    if (trackSelectorType != TrackSelectorType::None) {
        const int totalTracks = getTrackSelectorCount(p);
        const Uint32 now = SDL_GetTicks();
        int direction = 0;

        if (buttons & HidNpadButton_Up)
            direction = -1;
        else if (buttons & HidNpadButton_Down)
            direction = 1;

        if (direction == 0) {
            if (debugStick.y > 16000)
                direction = -1;
            else if (debugStick.y < -16000)
                direction = 1;
        }

        if (direction == 0) {
            trackSelectorPreviousDirection = 0;
            trackSelectorNextNavTick = 0;
        }
        else if (direction != trackSelectorPreviousDirection ||
                 (int32_t)(now - trackSelectorNextNavTick) >= 0) {
            if (totalTracks > 0) {
                trackSelectorIndex = std::clamp(
                    trackSelectorIndex + direction, 0, totalTracks - 1);
            }
            trackSelectorPreviousDirection = direction;
            trackSelectorNextNavTick = now + 180;
        }

        // Confirmar la opción resaltada.
        if ((buttons & HidNpadButton_A) && totalTracks > 0) {
            bool changed = false;

            if (trackSelectorType == TrackSelectorType::Audio &&
                trackSelectorIndex >= 0 &&
                trackSelectorIndex < (int)p.audioTracks.size()) {
                const int streamIndex = p.audioTracks[trackSelectorIndex].streamIndex;
                const std::string label = getTrackSelectorLabel(p, trackSelectorIndex);

                changed = switchAudioTrack(p, streamIndex, playback, debug);
                if (changed)
                    playback.trackNotificationText = "Audio: " + label;
            }
            else if (trackSelectorType == TrackSelectorType::Subtitle &&
                     trackSelectorIndex >= 0 &&
                     trackSelectorIndex < (int)p.subtitleTracks.size() + 1) {
                const int streamIndex = (trackSelectorIndex == 0)
                    ? -1
                    : p.subtitleTracks[trackSelectorIndex - 1].streamIndex;

                const std::string label = getTrackSelectorLabel(p, trackSelectorIndex);
                changed = switchSubtitleTrack(p, streamIndex, debug);

                if (changed) {
                    playback.trackNotificationText = (streamIndex < 0)
                        ? "Subtitulos: Desactivados"
                        : "Subtitulos: " + label;
                }
            }

            if (changed) {
                playback.trackNotificationTimer = SDL_GetTicks();
                trackSelectorType = TrackSelectorType::None;
                trackSelectorPreviousDirection = 0;
                trackSelectorNextNavTick = 0;
            }
        }

        // Cancelar sin modificar la pista activa.
        if (buttons & HidNpadButton_B) {
            trackSelectorType = TrackSelectorType::None;
            trackSelectorPreviousDirection = 0;
            trackSelectorNextNavTick = 0;
        }

        return;
    }

    debug.padButtonsHeld = buttonsHeld;
    debug.stickLeftX = debugStick.x;
    debug.stickLeftY = debugStick.y;

    if (!debug.visible) {
        double elapsedSec = currentPlaybackSeconds(playback);

        if (buttons & HidNpadButton_L) {
            seekVideo(p, playback, elapsedSec - 5.0);
            playback.barVisible = true;
            playback.barLastInteractionTime = SDL_GetTicks();
        }

        if (buttons & HidNpadButton_R) {
            seekVideo(p, playback, elapsedSec + 5.0);
            playback.barVisible = true;
            playback.barLastInteractionTime = SDL_GetTicks();
        }
    }

    static Uint32 previousDebugInputTick = 0;
    static int previousTrackDirection = 0;
    static Uint32 nextTrackScrollTick = 0;

    if (buttons & HidNpadButton_Y) {
        if (isDebugRawModalOpen()) {
            toggleDebugRawModal(0);
        } else {
            debug.visible = !debug.visible;

            if (debug.visible) {
                debug.cursorX = 240;
                debug.cursorY = 120;
            }
        }
    }

    if (debug.visible) {
        if (isDebugRawModalOpen()) {
            if (buttons & (HidNpadButton_B | HidNpadButton_A)) {
                toggleDebugRawModal(0);
            }
            return;
        }

        Uint32 now = SDL_GetTicks();
        Uint32 elapsed = previousDebugInputTick
            ? now - previousDebugInputTick
            : 16;

        if (elapsed > 50) elapsed = 50;
        previousDebugInputTick = now;

        const int stickThreshold = 9000;

        if (debugStick.x > stickThreshold) {
            debug.cursorX += (int)((debugStick.x / 32767.0f) * elapsed * 0.75f);
        }
        else if (debugStick.x < -stickThreshold) {
            debug.cursorX += (int)((debugStick.x / 32767.0f) * elapsed * 0.75f);
        }

        if (debugStick.y > stickThreshold) {
            debug.cursorY -= (int)((debugStick.y / 32767.0f) * elapsed * 0.75f);
        }
        else if (debugStick.y < -stickThreshold) {
            debug.cursorY -= (int)((debugStick.y / 32767.0f) * elapsed * 0.75f);
        }

        debug.cursorX = std::clamp(debug.cursorX, 45, 1235);
        debug.cursorY = std::clamp(debug.cursorY, 85, 675);

        if (buttons & HidNpadButton_Left) {
            debug.cursorX = std::max(242, debug.cursorX - 380);
            debug.cursorY = 120;
        }

        if (buttons & HidNpadButton_Right) {
            debug.cursorX = std::min(1002, debug.cursorX + 380);
            debug.cursorY = 120;
        }

        const int audioCount = (int)p.audioTracks.size();
        const int subtitleCount = (int)p.subtitleTracks.size();
        const int totalTrackRows = audioCount + subtitleCount + 3;

        int trackDirection = 0;

        if (debug.activeTab == 1) {
            if (buttonsHeld & HidNpadButton_Up) {
                trackDirection = -1;
            }
            else if (buttonsHeld & HidNpadButton_Down) {
                trackDirection = 1;
            }
            else if (debugStick.y > 16000) {
                trackDirection = -1;
            }
            else if (debugStick.y < -16000) {
                trackDirection = 1;
            }
        }

        if (trackDirection == 0) {
            previousTrackDirection = 0;
            nextTrackScrollTick = 0;
        }
        else if (trackDirection != previousTrackDirection) {
            debug.selectedTrackIndex = std::clamp(
                debug.selectedTrackIndex + trackDirection,
                0,
                totalTrackRows - 1
            );

            revealDebugTrack(debug.selectedTrackIndex, totalTrackRows);
            previousTrackDirection = trackDirection;
            nextTrackScrollTick = now + 280;
        }
        else if ((int32_t)(now - nextTrackScrollTick) >= 0) {
            debug.selectedTrackIndex = std::clamp(
                debug.selectedTrackIndex + trackDirection,
                0,
                totalTrackRows - 1
            );

            revealDebugTrack(debug.selectedTrackIndex, totalTrackRows);
            nextTrackScrollTick = now + 140;
        }

        if (buttons & HidNpadButton_A) {
            bool tabHandled = false;

            if (debug.cursorY >= 90 && debug.cursorY <= 150) {
                int targetTab = -1;

                if (debug.cursorX >= 60 && debug.cursorX <= 425) {
                    targetTab = 0;
                }
                else if (debug.cursorX >= 440 && debug.cursorX <= 805) {
                    targetTab = 1;
                }
                else if (debug.cursorX >= 820 && debug.cursorX <= 1185) {
                    targetTab = 2;
                }

                if (targetTab >= 0 && targetTab != debug.activeTab) {
                    debug.activeTab = targetTab;
                    tabHandled = true;
                }
            }

            if (!tabHandled && debug.activeTab == 1) {
                if (debug.selectedTrackIndex < audioCount) {
                    const int streamIndex =
                        p.audioTracks[debug.selectedTrackIndex].streamIndex;

                    switchAudioTrack(p, streamIndex, playback, debug);
                }
                else if (debug.selectedTrackIndex < audioCount + subtitleCount) {
                    const int subIndex =
                        debug.selectedTrackIndex - audioCount;

                    switchSubtitleTrack(
                        p,
                        p.subtitleTracks[subIndex].streamIndex,
                        debug
                    );
                }
                else if (debug.selectedTrackIndex == audioCount + subtitleCount) {
                    switchSubtitleTrack(p, -1, debug);
                }
                else if (debug.selectedTrackIndex == audioCount + subtitleCount + 1) {
                    toggleDebugRawModal(1);
                }
                else if (debug.selectedTrackIndex == audioCount + subtitleCount + 2) {
                    toggleDebugRawModal(2);
                }
            }
        }
    }
    else {
        previousDebugInputTick = 0;
        previousTrackDirection = 0;
        nextTrackScrollTick = 0;
    }

    if ((buttons & HidNpadButton_Plus) ||
        (buttons & HidNpadButton_B)) {

        playback.running = false;
        backToMenu = true;
    }

    if (!debug.visible && (buttons & HidNpadButton_A)) {
        setPlaybackPaused(p, playback, !playback.paused);
    }
}

static bool renderCurrentState(PlayerResources& p, DebugInfo& debug, PlaybackState& playback, PadState& pad) {
    int outputW = 0, outputH = 0;
    if (SDL_GetRendererOutputSize(p.renderer, &outputW, &outputH) < 0) return false;

    static Uint32 lastFpsTick = 0;
    static int frameCount = 0;
    static int currentFps = 0;

    Uint32 nowTick = SDL_GetTicks();
    frameCount++;
    if (nowTick - lastFpsTick >= 1000) {
        currentFps = frameCount;
        frameCount = 0;
        lastFpsTick = nowTick;
    }
    debug.currentFps = currentFps;

    double scale = std::min((double)outputW / p.width, (double)outputH / p.height);
    SDL_Rect dst;
    dst.w = (int)(p.width * scale);
    dst.h = (int)(p.height * scale);
    dst.x = (outputW - dst.w) / 2;
    dst.y = (outputH - dst.h) / 2;

    SDL_SetRenderDrawColor(p.renderer, 0, 0, 0, 255);
    SDL_RenderClear(p.renderer);

    if (p.texture) {
        Uint8 brightVal = (Uint8)(playback.brightnessLevel * 255);
        SDL_SetTextureColorMod(p.texture, brightVal, brightVal, brightVal);
        SDL_RenderCopy(p.renderer, p.texture, nullptr, &dst);
    }

    if (playback.triggerScreenshot) {
        saveScreenshot(p.renderer, outputW, outputH);
        playback.triggerScreenshot = false;
        playback.trackNotificationText = "¡Captura guardada en SD!";
        playback.trackNotificationTimer = SDL_GetTicks();
    }

    const double subtitleTime = currentPlaybackSeconds(playback);
    if (!debug.visible && !p.activeSubtitleText.empty() &&
        subtitleTime >= p.subtitleStartSec && subtitleTime <= p.subtitleEndSec) {
        drawSubtitleTTF(p.renderer, p.activeSubtitleText, dst);
    }

    debug.frames++;

    drawDebug(p, debug, playback.paused);

    if (playback.lockIconVisible && playback.lockIconLastInteractionTime > 0 &&
        nowTick - playback.lockIconLastInteractionTime >= playback.lockIconHideDelay) {
        playback.lockIconVisible = false;
    }

    if (playback.lockIconVisible) {
        drawLockIcon(p.renderer, outputW - 55, 18, 38, 38,
                     {255, 255, 255, 255}, playback.screenLocked);
    }

    if (playback.barVisible) {
        if (!playback.paused && (SDL_GetTicks() - playback.barLastInteractionTime > 3000)) {
            playback.barVisible = false;
        }
    }

    if (playback.barVisible) {
        double elapsedSec = 0.0;
        double totalSec = 0.0;
        double progress = 0.0;

        if (p.format && p.format->duration > 0)
            totalSec = (double)p.format->duration / AV_TIME_BASE;

        elapsedSec = playback.timelineOffsetSec;

        if (playback.clockStarted) {
            uint32_t currentTicks = SDL_GetTicks();
            uint32_t activeTicks = (uint32_t)((double)(currentTicks - playback.clockStart - playback.totalPausedTicks) * playback.playbackSpeed);

            if (playback.paused) {
                activeTicks -= (uint32_t)((double)(currentTicks - playback.pauseStartedAt) * playback.playbackSpeed);
            }

            if ((int32_t)activeTicks < 0) activeTicks = 0;
            elapsedSec += (double)activeTicks / 1000.0;
        }

        if (totalSec > 0) {
            progress = elapsedSec / totalSec;
            if (progress > 1.0) progress = 1.0;
            if (progress < 0.0) progress = 0.0;
        }

        int barWidth = (int)(outputW * 0.65);
        int barHeight = 12;
        int barX = (outputW - barWidth) / 2;
        int barY = outputH - 95;

        SDL_SetRenderDrawBlendMode(p.renderer, SDL_BLENDMODE_BLEND);

        SDL_Rect bgRect = { barX, barY, barWidth, barHeight };
        SDL_SetRenderDrawColor(p.renderer, 50, 50, 50, 200);
        SDL_RenderFillRect(p.renderer, &bgRect);

        int filledWidth = (int)(barWidth * progress);
        if (filledWidth > 0) {
            SDL_Rect fgRect = { barX, barY, filledWidth, barHeight };
            SDL_SetRenderDrawColor(p.renderer, 0, 120, 255, 255);
            SDL_RenderFillRect(p.renderer, &fgRect);
        }

        SDL_SetRenderDrawBlendMode(p.renderer, SDL_BLENDMODE_NONE);

        char currentBuf[32];
        char totalBuf[32];

        formatTime(elapsedSec, currentBuf, sizeof(currentBuf));
        formatTime(totalSec, totalBuf, sizeof(totalBuf));

        SDL_Color textColor = {255, 255, 255, 255};

        const int timeGap = 24;
        const int timeY = barY - 12;

        drawUITextRightAligned(
            p.renderer, currentBuf,
            barX - timeGap, timeY, 24, textColor
        );

        drawUIText(
            p.renderer, totalBuf,
            barX + barWidth + timeGap, timeY, 24, textColor
        );

        int centerX = outputW / 2;
        int btnY = barY + 49;
        int iconSize = 32;

        SDL_Color iconColor = {255, 255, 255, 255};

        bool hasMultiAudio = (p.audioTracks.size() > 1);
        bool hasSubtitles = (!p.subtitleTracks.empty());

        int btnPlayX    = centerX - 21;
        int btnRewindX  = btnPlayX - 60;
        int btnStartX   = btnPlayX - 120;
        int btnSpeedX   = btnPlayX - 180;
        int btnAudioX   = hasMultiAudio ? (btnPlayX - 240) : -999;

        int btnForwardX = btnPlayX + 60;
        int btnEndX     = btnPlayX + 120;
        int btnShotX    = btnPlayX + 180;
        int btnSubX     = hasSubtitles ? (btnPlayX + 240) : -999;

        if (hasMultiAudio) {
            drawAudioTrackIcon(p.renderer, btnAudioX, btnY, iconSize, iconSize, iconColor);
        }

        char speedBuf[16];
        snprintf(speedBuf, sizeof(speedBuf), "%.1fx", playback.playbackSpeed);
        drawUIText(p.renderer, speedBuf, btnSpeedX, btnY + 4, 20, textColor);

        drawJumpStartIcon(p.renderer, btnStartX, btnY, iconSize, iconSize, iconColor);
        drawRewindIcon(p.renderer, btnRewindX, btnY, iconSize, iconSize, iconColor);

        if (playback.paused) {
            drawTriangleRight(p.renderer, btnPlayX + (iconSize / 4), btnY, iconSize, iconSize, iconColor);
        } else {
            drawPauseIcon(p.renderer, btnPlayX, btnY, iconSize, iconSize, iconColor);
        }

        drawForwardIcon(p.renderer, btnForwardX, btnY, iconSize, iconSize, iconColor);
        drawJumpEndIcon(p.renderer, btnEndX, btnY, iconSize, iconSize, iconColor);
        drawCameraIcon(p.renderer, btnShotX, btnY, iconSize, iconSize, iconColor);

        if (hasSubtitles) {
            drawSubTrackIcon(p.renderer, btnSubX, btnY, iconSize, iconSize, iconColor);
        }

        if (!playback.trackNotificationText.empty() && (SDL_GetTicks() - playback.trackNotificationTimer < 2000)) {
            SDL_Color notifColor = {255, 255, 255, 255};
            drawUIText(p.renderer, playback.trackNotificationText.c_str(), centerX - 160, barY - 25, 28, notifColor);
        } else if (SDL_GetTicks() - playback.trackNotificationTimer >= 2000) {
            playback.trackNotificationText.clear();
        }
    }

    if (playback.isDraggingVolume || (playback.volumeBarTimer > 0 && SDL_GetTicks() - playback.volumeBarTimer < 2000)) {
        drawCircularControl(p.renderer, 100, outputH / 2, 52, playback.volumeLevel, true, {255, 255, 255, 255});
    }

    if (playback.isDraggingBrightness || (playback.brightnessBarTimer > 0 && SDL_GetTicks() - playback.brightnessBarTimer < 2000)) {
        drawCircularControl(p.renderer, outputW - 100, outputH / 2, 52, playback.brightnessLevel, false, {255, 255, 255, 255});
    }

    // La ventana de selección se dibuja al final, por encima del vídeo y controles.
    drawTrackSelector(p);

    SDL_RenderPresent(p.renderer);
    (void)pad;
    return true;
}

static bool waitForFrameTime(
    PlayerResources& p,
    PlaybackState& playback,
    DebugInfo& debug,
    PadState& pad,
    double targetMs,
    bool& backToMenu
) {
    const uint64_t waitSeekSerial = playback.seekSerial;

    while (playback.running && !backToMenu) {
        processInput(p, playback, debug, pad, backToMenu);

        if (!playback.running || backToMenu)
            return false;

        if (playback.seekSerial != waitSeekSerial)
            return false;

        if (playback.paused) {
            while (playback.running && playback.paused && !backToMenu) {
                processInput(p, playback, debug, pad, backToMenu);

                if (playback.seekSerial != waitSeekSerial)
                    return false;

                if (!playback.running || backToMenu)
                    return false;

                renderCurrentState(p, debug, playback, pad);
                SDL_Delay(5);
            }
            continue;
        }

        const uint32_t currentTicks = SDL_GetTicks();
        uint32_t activeTicks = (uint32_t)(
            (double)(currentTicks - playback.clockStart - playback.totalPausedTicks)
            * playback.playbackSpeed
        );

        if ((int32_t)activeTicks < 0)
            activeTicks = 0;

        if ((double)activeTicks >= targetMs)
            return true;

        SDL_Delay(1);
    }

    return false;
}

static bool prepareRGB(PlayerResources& p, DebugInfo& debug, uint8_t* rgbData[4], int rgbLinesize[4]) {
    int ret = av_image_fill_arrays(rgbData, rgbLinesize, p.rgbBuffer, AV_PIX_FMT_RGBA, p.width, p.height, 1);
    if (ret < 0) {
        setAvError(debug, "RGBA SETUP FAILED", ret);
        return false;
    }
    return true;
}

static bool displayFrame(PlayerResources& p, DebugInfo& debug, PlaybackState& playback, uint8_t* rgbData[4], int rgbLinesize[4], PadState& pad) {
    AVPixelFormat format = (AVPixelFormat)p.frame->format;

    if (p.frame->width > 0 && p.frame->height > 0 &&
        (p.width != p.frame->width || p.height != p.frame->height)) {
        
        p.width = p.frame->width;
        p.height = p.frame->height;

        if (p.rgbBuffer) { av_free(p.rgbBuffer); p.rgbBuffer = nullptr; }
        int newBufferSize = av_image_get_buffer_size(AV_PIX_FMT_RGBA, p.width, p.height, 1);
        if (newBufferSize > 0) {
            p.rgbBuffer = (uint8_t*)av_malloc(newBufferSize);
        }

        if (p.texture) {
            SDL_DestroyTexture(p.texture);
            p.texture = SDL_CreateTexture(p.renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, p.width, p.height);
        }

        if (!prepareRGB(p, debug, rgbData, rgbLinesize)) {
            return false;
        }
    }

    p.sws = sws_getCachedContext(
        p.sws,
        p.frame->width, p.frame->height, format,
        p.width, p.height, AV_PIX_FMT_RGBA,
        SWS_FAST_BILINEAR, nullptr, nullptr, nullptr
    );

    if (!p.sws) {
        setError(debug, "SWS CONTEXT FAILED");
        return false;
    }

    int scaled = sws_scale(p.sws, (const uint8_t* const*)p.frame->data, p.frame->linesize, 0, p.frame->height, rgbData, rgbLinesize);
    if (scaled <= 0) {
        setError(debug, "SWS SCALE FAILED");
        return false;
    }

    if (SDL_UpdateTexture(p.texture, nullptr, rgbData[0], rgbLinesize[0]) < 0) {
        setError(debug, SDL_GetError());
        return false;
    }

    bool rendered = renderCurrentState(p, debug, playback, pad);
    if (rendered && playback.resumeAudioAfterSeek && p.audioDevice && !playback.paused) {
        SDL_PauseAudioDevice(p.audioDevice, 0);
        playback.resumeAudioAfterSeek = false;
    }
    return rendered;
}

static int receiveFrames(PlayerResources& p, DebugInfo& debug, PlaybackState& playback, PadState& pad, uint8_t* rgbData[4], int rgbLinesize[4], bool& backToMenu) {
    while (true) {
        int ret = avcodec_receive_frame(p.decoder, p.frame);
        if (ret == AVERROR(EAGAIN)) return 0;
        if (ret == AVERROR_EOF) return 1;
        if (ret < 0) {
            setAvError(debug, "DECODING FAILED", ret);
            return -1;
        }

        AVStream* stream = p.format->streams[p.videoIndex];
        int64_t pts = p.frame->best_effort_timestamp;
        double targetMs;

        if (pts != AV_NOPTS_VALUE) {
            if (playback.firstPts == AV_NOPTS_VALUE) playback.firstPts = pts;
            if (pts < playback.firstPts) {
                av_frame_unref(p.frame);
                continue;
            }
            targetMs = (pts - playback.firstPts) * av_q2d(stream->time_base) * 1000.0;
        } else {
            targetMs = playback.frameNumber * playback.frameDuration;
        }

        if (targetMs < 0) targetMs = 0;
        playback.frameNumber++;

        if (!playback.clockStarted) {
            playback.timelineOffsetSec = 0.0;
            playback.clockStart = SDL_GetTicks();
            playback.totalPausedTicks = 0;
            playback.clockStarted = true;
        }

        if (playback.seekFramePending && playback.paused) {
            bool ok = displayFrame(p, debug, playback, rgbData, rgbLinesize, pad);
            av_frame_unref(p.frame);
            if (!ok) return -1;
            playback.seekFramePending = false;
            return 0;
        }

        bool ready = waitForFrameTime(p, playback, debug, pad, targetMs, backToMenu);
        if (!ready || backToMenu) {
            av_frame_unref(p.frame);
            return 0;
        }

        bool ok = displayFrame(p, debug, playback, rgbData, rgbLinesize, pad);
        av_frame_unref(p.frame);

        if (!ok) return -1;
    }
}

int runPlayer(SDL_Renderer* renderer, PadState& pad) {
    PlayerResources p;
    p.renderer = renderer;

    if (!initializeSDL(p, renderer)) return -1;

    bool appRunning = true;

    while (appRunning) {
        subtitleRawText.clear();
        subtitleRawAss.clear();
        toggleDebugRawModal(0);

        std::string videoPath;
        bool chosen = selectVideoFile(p.renderer, pad, videoPath);
        if (!chosen) {
            appRunning = false;
            break;
        }

        DebugInfo debug;
        debug.visible = false;
        debug.selectedTrackIndex = 0;
        for (size_t i = 0; i < p.audioTracks.size(); ++i) {
            if (p.audioTracks[i].streamIndex == p.selectedAudioTrack) {
                debug.selectedTrackIndex = (int)i;
                break;
            }
        }
        revealDebugTrack(debug.selectedTrackIndex, (int)(p.audioTracks.size() + p.subtitleTracks.size() + 3));

        setState(debug, "CHECKING VIDEO");
        if (!checkVideoFile(debug, videoPath)) {
            showErrorScreen(p, debug);
            waitForExit(pad);
            continue;
        }

        if (!initializeDecoder(p, debug, videoPath)) {
            showErrorScreen(p, debug);
            waitForExit(pad);
            continue;
        }

        int bufferSize = av_image_get_buffer_size(AV_PIX_FMT_RGBA, p.width, p.height, 1);
        if (bufferSize <= 0) {
            cleanupDecoderResources(p);
            continue;
        }

        p.rgbBuffer = (uint8_t*)av_malloc(bufferSize);
        if (!p.rgbBuffer) {
            cleanupDecoderResources(p);
            continue;
        }

        p.frame = av_frame_alloc();
        p.packet = av_packet_alloc();

        uint8_t* rgbData[4] = {};
        int rgbLinesize[4] = {};
        if (!prepareRGB(p, debug, rgbData, rgbLinesize)) {
            showErrorScreen(p, debug);
            waitForExit(pad);
            cleanupDecoderResources(p);
            continue;
        }

        if (p.audioDecoder && !openPlaybackAudio(p)) {
            setError(debug, "AUDIO DEVICE OPEN FAILED");
            showErrorScreen(p, debug);
            waitForExit(pad);
            cleanupDecoderResources(p);
            continue;
        }

        PlaybackState playback;
        playback.lockIconLastInteractionTime = SDL_GetTicks();
        playback.lockIconHideDelay = 4000;

        AVStream* stream = p.format->streams[p.videoIndex];
        AVRational rate = stream->avg_frame_rate;
        if (rate.num <= 0 || rate.den <= 0) rate = stream->r_frame_rate;

        if (rate.num > 0 && rate.den > 0) {
            playback.frameDuration = 1000.0 * rate.den / rate.num;
        }

        if (playback.frameDuration < 1.0 || playback.frameDuration > 1000.0) {
            playback.frameDuration = 33.333;
        }

        setState(debug, "PLAYING");

        bool inputFinished = false;
        bool backToMenu = false;

        while (playback.running && !backToMenu) {
            processInput(p, playback, debug, pad, backToMenu);
            if (!playback.running || backToMenu) break;

            if (playback.paused && !playback.seekFramePending) {
                processInput(p, playback, debug, pad, backToMenu);
                renderCurrentState(p, debug, playback, pad);
                SDL_Delay(5);
                continue;
            }

            int ret = av_read_frame(p.format, p.packet);
            if (ret == AVERROR_EOF) {
                inputFinished = true;
                avcodec_send_packet(p.decoder, nullptr);
                receiveFrames(p, debug, playback, pad, rgbData, rgbLinesize, backToMenu);
                break;
            }

            if (ret < 0) {
                setAvError(debug, "VIDEO READ ERROR", ret);
                break;
            }

            if (p.packet->stream_index == p.videoIndex) {
                ret = avcodec_send_packet(p.decoder, p.packet);
                if (ret == AVERROR(EAGAIN)) {
                    int result = receiveFrames(p, debug, playback, pad, rgbData, rgbLinesize, backToMenu);
                    if (result < 0 || backToMenu) {
                        av_packet_unref(p.packet);
                        break;
                    }
                    ret = avcodec_send_packet(p.decoder, p.packet);
                }

                if (ret < 0) {
                    setAvError(debug, "PACKET SEND ERROR", ret);
                    av_packet_unref(p.packet);
                    break;
                }

                int result = receiveFrames(p, debug, playback, pad, rgbData, rgbLinesize, backToMenu);
                if (result < 0 || backToMenu) {
                    av_packet_unref(p.packet);
                    break;
                }
            }
            else if (p.packet->stream_index == p.audioIndex && p.audioDecoder) {
                ret = avcodec_send_packet(p.audioDecoder, p.packet);
                if (ret >= 0) {
                    AVStream* audioStream = p.format->streams[p.audioIndex];
                    while (avcodec_receive_frame(p.audioDecoder, p.audioFrame) >= 0) {
                        int inputOffsetSamples = 0;
                        int inputSamples = p.audioFrame->nb_samples;

                        if (playback.audioNeedsSeekTrim) {
                            int64_t audioPts = p.audioFrame->best_effort_timestamp;
                            if (audioPts == AV_NOPTS_VALUE) audioPts = p.audioFrame->pts;

                            if (audioPts != AV_NOPTS_VALUE && p.audioDecoder->sample_rate > 0) {
                                double frameStartSec = audioPts * av_q2d(audioStream->time_base);
                                if (p.format->start_time != AV_NOPTS_VALUE)
                                    frameStartSec -= (double)p.format->start_time / AV_TIME_BASE;

                                double frameEndSec = frameStartSec + (double)p.audioFrame->nb_samples / p.audioDecoder->sample_rate;

                                if (frameEndSec <= playback.audioSeekTargetSec) {
                                    av_frame_unref(p.audioFrame);
                                    continue;
                                }

                                if (frameStartSec < playback.audioSeekTargetSec) {
                                    inputOffsetSamples = (int)std::ceil((playback.audioSeekTargetSec - frameStartSec) * p.audioDecoder->sample_rate);
                                    if (inputOffsetSamples > inputSamples) inputOffsetSamples = inputSamples;
                                    inputSamples -= inputOffsetSamples;
                                }

                                playback.audioNeedsSeekTrim = false;
                            }
                        }

                        if (inputSamples > 0) {
                            const int channels = p.audioDecoder->ch_layout.nb_channels;
                            const int bytesPerSample = av_get_bytes_per_sample((AVSampleFormat)p.audioFrame->format);
                            const bool planar = av_sample_fmt_is_planar((AVSampleFormat)p.audioFrame->format) != 0;
                            const int planeCount = planar ? channels : 1;
                            const int byteOffset = inputOffsetSamples * bytesPerSample * (planar ? 1 : channels);
                            std::vector<const uint8_t*> inputData(planeCount);
                            for (int i = 0; i < planeCount; ++i)
                                inputData[i] = p.audioFrame->extended_data[i] + byteOffset;

                            uint8_t* outputBuffer = nullptr;
                            int outLinesize = 0;
                            int maxDstNbSamples = av_rescale_rnd(inputSamples, 48000, p.audioDecoder->sample_rate, AV_ROUND_UP);

                            if (maxDstNbSamples > 0 && av_samples_alloc(&outputBuffer, &outLinesize, 2, maxDstNbSamples, AV_SAMPLE_FMT_S16, 0) >= 0) {
                                int convertedSamples = swr_convert(p.swr, &outputBuffer, maxDstNbSamples, inputData.data(), inputSamples);

                                if (convertedSamples > 0 && p.audioDevice) {
                                    int16_t* pcmSamples = (int16_t*)outputBuffer;
                                    int totalSamps = convertedSamples * 2;
                                    for (int s = 0; s < totalSamps; s++) {
                                        pcmSamples[s] = (int16_t)(pcmSamples[s] * playback.volumeLevel);
                                    }

                                    int dataSize = av_samples_get_buffer_size(&outLinesize, 2, convertedSamples, AV_SAMPLE_FMT_S16, 1);
                                    SDL_QueueAudio(p.audioDevice, outputBuffer, dataSize);
                                }
                                av_freep(&outputBuffer);
                            }
                        }
                        av_frame_unref(p.audioFrame);
                    }
                }
            }
            else if (p.packet->stream_index == p.selectedSubtitleTrack && p.subtitleDecoder) {
                decodeSubtitlePacket(p, p.packet);
            }

            av_packet_unref(p.packet);
        }

        (void)inputFinished;
        closePlaybackAudio(p);
        cleanupDecoderResources(p);
    }

    closePlaybackAudio(p);
    return 0;
}