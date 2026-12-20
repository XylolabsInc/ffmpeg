/*
 * FFmpeg libavcodec decoder wrappers for Tensix Neo NPU via libtensixvideo.
 * Copyright (c) 2026 Jiyong Youn (hletrd), Xylolabs Inc.
 *
 * This file is part of FFmpeg.
 *
 * FFmpeg is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * FFmpeg is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with FFmpeg; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA
 */

#include <stddef.h>
#include <string.h>
#include <tensix_video.h>

#include "config_components.h"
#include "libavutil/avassert.h"
#include "libavutil/imgutils.h"
#include "libavutil/opt.h"
#include "avcodec.h"
#include "codec_internal.h"
#include "decode.h"
#include "libtensix_common.h"

typedef struct LibTensixDecContext {
    const AVClass *class;
    TensixDecoder *dec;
    AVPacket *pkt;
    int device_id;
    char *backend;
    enum AVPixelFormat output_pix_fmt;
    int draining;
    int eof;
} LibTensixDecContext;

static av_cold int libtensixdec_init(AVCodecContext *avctx)
{
    LibTensixDecContext *ctx = avctx->priv_data;
    TensixDecOptions opts;
    TensixCodec codec;
    enum AVPixelFormat out_fmt;
    int ret;

    codec = ff_tensix_codec_from_id(avctx->codec_id);
    if (codec == TENSIX_CODEC_NONE)
        return AVERROR(EINVAL);

    out_fmt = ctx->output_pix_fmt;
    if (out_fmt == AV_PIX_FMT_NONE)
        out_fmt = (avctx->pix_fmt == AV_PIX_FMT_NV12) ? AV_PIX_FMT_NV12 : AV_PIX_FMT_YUV420P;
    if (out_fmt != AV_PIX_FMT_YUV420P && out_fmt != AV_PIX_FMT_NV12) {
        av_log(avctx, AV_LOG_ERROR,
               "Unsupported output pixel format for Tensix Neo decoder (supported: yuv420p, nv12)\n");
        return AVERROR(EINVAL);
    }

    ctx->pkt = av_packet_alloc();
    if (!ctx->pkt)
        return AVERROR(ENOMEM);

    tensix_dec_options_init(&opts);
    opts.device_id      = ctx->device_id;
    opts.max_width      = avctx->width;
    opts.max_height     = avctx->height;
    opts.output_pix_fmt = ff_tensix_pix_fmt_from_av(out_fmt);
    opts.backend        = ctx->backend;
    opts.extradata      = avctx->extradata;
    opts.extradata_size = (size_t)avctx->extradata_size;

    ret = tensix_dec_open(&ctx->dec, codec, &opts);
    if (ret != TENSIX_OK) {
        av_log(avctx, AV_LOG_ERROR,
               "Failed to open Tensix Neo %s decoder: %s\n",
               tensix_codec_name(codec), tensix_status_str(ret));
        return ff_tensix_error_to_averror(ret);
    }

    avctx->pix_fmt = out_fmt;
    return 0;
}

static int copy_tensix_frame(AVCodecContext *avctx, AVFrame *dst,
                             const TensixFrame *src)
{
    enum AVPixelFormat out_fmt = ff_tensix_pix_fmt_to_av(src->pix_fmt);
    int ret;
    int y;
    int uv_w = (src->width + 1) / 2;
    int uv_h = (src->height + 1) / 2;

    if (avctx->width != src->width || avctx->height != src->height ||
        avctx->pix_fmt != out_fmt) {
        avctx->pix_fmt = out_fmt;
        ret = ff_set_dimensions(avctx, src->width, src->height);
        if (ret < 0)
            return ret;
    }

    ret = ff_get_buffer(avctx, dst, 0);
    if (ret < 0)
        return ret;

    ret = ff_decode_frame_props(avctx, dst);
    if (ret < 0)
        return ret;

    for (y = 0; y < src->height; ++y)
        memcpy(dst->data[0] + (ptrdiff_t)y * dst->linesize[0],
               src->data[0] + (ptrdiff_t)y * src->linesize[0],
               (size_t)src->width);

    if (out_fmt == AV_PIX_FMT_NV12) {
        size_t uv_row_bytes = (size_t)uv_w * 2u;
        for (y = 0; y < uv_h; ++y)
            memcpy(dst->data[1] + (ptrdiff_t)y * dst->linesize[1],
                   src->data[1] + (ptrdiff_t)y * src->linesize[1],
                   uv_row_bytes);
    } else {
        for (y = 0; y < uv_h; ++y)
            memcpy(dst->data[1] + (ptrdiff_t)y * dst->linesize[1],
                   src->data[1] + (ptrdiff_t)y * src->linesize[1],
                   (size_t)uv_w);
        for (y = 0; y < uv_h; ++y)
            memcpy(dst->data[2] + (ptrdiff_t)y * dst->linesize[2],
                   src->data[2] + (ptrdiff_t)y * src->linesize[2],
                   (size_t)uv_w);
    }

    if (src->pts != TENSIX_NOPTS_VALUE)
        dst->pts = src->pts;
    if (src->dts != TENSIX_NOPTS_VALUE)
        dst->pkt_dts = src->dts;
    if (src->duration > 0)
        dst->duration = src->duration;

    dst->pict_type = ff_tensix_pict_type_to_av(src->pict_type);
    if (src->flags & TENSIX_FRAME_FLAG_KEY)
        dst->flags |= AV_FRAME_FLAG_KEY;
    else
        dst->flags &= ~AV_FRAME_FLAG_KEY;

    if (src->sar_num > 0 && src->sar_den > 0 &&
        dst->sample_aspect_ratio.num == 0) {
        dst->sample_aspect_ratio.num = src->sar_num;
        dst->sample_aspect_ratio.den = src->sar_den;
    }
    if (src->color_range != AVCOL_RANGE_UNSPECIFIED &&
        dst->color_range == AVCOL_RANGE_UNSPECIFIED)
        dst->color_range = (enum AVColorRange)src->color_range;
    if (src->color_primaries != AVCOL_PRI_UNSPECIFIED &&
        dst->color_primaries == AVCOL_PRI_UNSPECIFIED)
        dst->color_primaries = (enum AVColorPrimaries)src->color_primaries;
    if (src->color_trc != AVCOL_TRC_UNSPECIFIED &&
        dst->color_trc == AVCOL_TRC_UNSPECIFIED)
        dst->color_trc = (enum AVColorTransferCharacteristic)src->color_trc;
    if (src->colorspace != AVCOL_SPC_UNSPECIFIED &&
        dst->colorspace == AVCOL_SPC_UNSPECIFIED)
        dst->colorspace = (enum AVColorSpace)src->colorspace;

    return 0;
}

static int libtensixdec_receive_frame(AVCodecContext *avctx, AVFrame *frame)
{
    LibTensixDecContext *ctx = avctx->priv_data;
    TensixFrame tframe;
    int ret;

    if (ctx->eof)
        return AVERROR_EOF;

    for (;;) {
        ret = tensix_dec_receive_frame(ctx->dec, &tframe);
        if (ret == TENSIX_OK) {
            int copy_ret = copy_tensix_frame(avctx, frame, &tframe);
            tensix_frame_unref(&tframe);
            return copy_ret;
        }
        if (ret == TENSIX_EOF) {
            ctx->eof = 1;
            return AVERROR_EOF;
        }
        if (ret != TENSIX_EAGAIN) {
            if (ret == TENSIX_EIO || ret == TENSIX_EBACKEND)
                ctx->eof = 1;
            av_log(avctx, AV_LOG_ERROR, "Tensix Neo decode receive failed: %s\n",
                   tensix_dec_last_error(ctx->dec));
            return ff_tensix_error_to_averror(ret);
        }

        if (ctx->draining) {
            ctx->eof = 1;
            return AVERROR_EOF;
        }

        ret = ff_decode_get_packet(avctx, ctx->pkt);
        if (ret == AVERROR(EAGAIN))
            return AVERROR(EAGAIN);
        if (ret == AVERROR_EOF) {
            ctx->draining = 1;
            ret = tensix_dec_send_packet(ctx->dec, NULL);
            if (ret < 0 && ret != TENSIX_EOF) {
                av_log(avctx, AV_LOG_ERROR, "Tensix Neo decode drain failed: %s\n",
                       tensix_dec_last_error(ctx->dec));
                return ff_tensix_error_to_averror(ret);
            }
            continue;
        }
        if (ret < 0)
            return ret;

        {
            TensixPacket tpkt;
            tpkt.data     = ctx->pkt->data;
            tpkt.size     = (size_t)ctx->pkt->size;
            tpkt.pts      = (ctx->pkt->pts == AV_NOPTS_VALUE) ? TENSIX_NOPTS_VALUE : ctx->pkt->pts;
            tpkt.dts      = (ctx->pkt->dts == AV_NOPTS_VALUE) ? TENSIX_NOPTS_VALUE : ctx->pkt->dts;
            tpkt.duration = ctx->pkt->duration;
            tpkt.flags    = 0u;
            if (ctx->pkt->flags & AV_PKT_FLAG_KEY)
                tpkt.flags |= TENSIX_PKT_FLAG_KEY;
            if (ctx->pkt->flags & AV_PKT_FLAG_CORRUPT)
                tpkt.flags |= TENSIX_PKT_FLAG_CORRUPT;

            ret = tensix_dec_send_packet(ctx->dec, &tpkt);
            av_packet_unref(ctx->pkt);
            if (ret < 0) {
                if (ret == TENSIX_EIO || ret == TENSIX_EBACKEND)
                    ctx->eof = 1;
                av_log(avctx, AV_LOG_ERROR, "Tensix Neo decode packet failed: %s\n",
                       tensix_dec_last_error(ctx->dec));
                return ff_tensix_error_to_averror(ret);
            }
        }
    }
}

static av_cold void libtensixdec_flush(AVCodecContext *avctx)
{
    LibTensixDecContext *ctx = avctx->priv_data;
    if (ctx->pkt)
        av_packet_unref(ctx->pkt);
    if (ctx->dec)
        (void)tensix_dec_flush(ctx->dec);
    ctx->draining = 0;
    ctx->eof      = 0;
}

static av_cold int libtensixdec_close(AVCodecContext *avctx)
{
    LibTensixDecContext *ctx = avctx->priv_data;
    if (ctx->dec) {
        tensix_dec_close(ctx->dec);
        ctx->dec = NULL;
    }
    av_packet_free(&ctx->pkt);
    return 0;
}

#define OFFSET(x) offsetof(LibTensixDecContext, x)
#define VD AV_OPT_FLAG_VIDEO_PARAM | AV_OPT_FLAG_DECODING_PARAM
static const AVOption libtensixdec_options[] = {
    { "tensix_device",  "Tensix Neo NPU device index",
      OFFSET(device_id),      AV_OPT_TYPE_INT,       { .i64 = 0 },               0, 64, VD },
    { "tensix_backend", "Tensix Neo runtime backend or plugin module",
      OFFSET(backend),        AV_OPT_TYPE_STRING,    { .str = "auto" },          0, 0,  VD },
    { "tensix_pix_fmt", "Output pixel format (yuv420p or nv12)",
      OFFSET(output_pix_fmt), AV_OPT_TYPE_PIXEL_FMT, { .i64 = AV_PIX_FMT_NONE }, AV_PIX_FMT_NONE, INT_MAX, VD },
    { NULL }
};

#define DEFINE_LIBTENSIX_DECODER(short_name, long_desc, codec_id, bsf_list) \
static const AVClass libtensix_##short_name##_dec_class = {                 \
    .class_name = "libtensix_" #short_name " decoder",                      \
    .item_name  = av_default_item_name,                                     \
    .option     = libtensixdec_options,                                     \
    .version    = LIBAVUTIL_VERSION_INT,                                    \
};                                                                          \
                                                                            \
const FFCodec ff_libtensix_##short_name##_decoder = {                       \
    .p.name         = "libtensix_" #short_name,                             \
    CODEC_LONG_NAME(long_desc),                                             \
    .p.type         = AVMEDIA_TYPE_VIDEO,                                   \
    .p.id           = codec_id,                                             \
    .priv_data_size = sizeof(LibTensixDecContext),                          \
    .init           = libtensixdec_init,                                    \
    .close          = libtensixdec_close,                                   \
    .flush          = libtensixdec_flush,                                   \
    FF_CODEC_RECEIVE_FRAME_CB(libtensixdec_receive_frame),                  \
    .bsfs           = bsf_list,                                             \
    .p.capabilities = AV_CODEC_CAP_DELAY | AV_CODEC_CAP_DR1 | AV_CODEC_CAP_AVOID_PROBING | AV_CODEC_CAP_HARDWARE,                \
    .caps_internal  = FF_CODEC_CAP_INIT_CLEANUP,                            \
    .p.priv_class   = &libtensix_##short_name##_dec_class,                  \
    .p.wrapper_name = "libtensixvideo",                                     \
};

#if CONFIG_LIBTENSIX_VP9_DECODER
DEFINE_LIBTENSIX_DECODER(vp9,  "Tensix Neo VP9 decoder (libtensixvideo)",  AV_CODEC_ID_VP9,  "vp9_superframe_split")
#endif
#if CONFIG_LIBTENSIX_H264_DECODER
DEFINE_LIBTENSIX_DECODER(h264, "Tensix Neo H.264 decoder (libtensixvideo)", AV_CODEC_ID_H264, "h264_mp4toannexb")
#endif
#if CONFIG_LIBTENSIX_HEVC_DECODER
DEFINE_LIBTENSIX_DECODER(hevc, "Tensix Neo HEVC decoder (libtensixvideo)", AV_CODEC_ID_HEVC, "hevc_mp4toannexb")
#endif
#if CONFIG_LIBTENSIX_AV1_DECODER
DEFINE_LIBTENSIX_DECODER(av1,  "Tensix Neo AV1 decoder (libtensixvideo)",  AV_CODEC_ID_AV1,  NULL)
#endif
