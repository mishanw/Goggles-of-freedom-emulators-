// SPDX-License-Identifier: MIT
// Each receiver supplies complete HEVC access units. Avoid demux probing,
// parser lookahead, frame threading and timestamp-based output queues.
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
#include <stdio.h>

int main(void) {
    const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_HEVC);
    AVCodecContext *ctx = avcodec_alloc_context3(codec);
    AVFrame *frame = av_frame_alloc();
    AVPacket *packet = av_packet_alloc();
    struct SwsContext *scale = sws_alloc_context();
    AVFrame *rgb = av_frame_alloc();
    if (!scale || !rgb) return 1;
    rgb->format = AV_PIX_FMT_RGB24;
    rgb->width = 960;
    rgb->height = 540;
    if (av_frame_get_buffer(rgb, 32) < 0) return 1;
    if (!codec || !ctx || !frame || !packet) return 1;
    ctx->thread_count = 1;
    ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
    ctx->max_pixels = 4096 * 2160;
    if (avcodec_open2(ctx, codec, NULL) < 0) return 1;
    uint32_t n;
    while (fread(&n, sizeof n, 1, stdin)) {
        if (!n || n > 16 * 1024 * 1024 || av_new_packet(packet, n) < 0) return 2;
        if (fread(packet->data, 1, n, stdin) != n) return 2;
        int status = avcodec_send_packet(ctx, packet);
        av_packet_unref(packet);
        if (status < 0) continue; // wait for the next intact picture
        while (avcodec_receive_frame(ctx, frame) == 0) {
            if (sws_scale_frame(scale, rgb, frame) < 0) return 3;
            av_frame_unref(frame);
            for (int y = 0; y < rgb->height; y++)
                if (fwrite(rgb->data[0] + y * rgb->linesize[0], 1, 2880, stdout) != 2880) return 4;
            if (fflush(stdout)) return 4;
        }
    }
    sws_freeContext(scale);
    av_packet_free(&packet);
    av_frame_free(&frame);
    av_frame_free(&rgb);
    avcodec_free_context(&ctx);
    return ferror(stdin);
}
