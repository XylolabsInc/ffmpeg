/*
 * FFmpeg libavcodec encoder wrappers for Tensix Neo NPU via libtensixvideo.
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
#include "libavutil/mem.h"
#include "libavutil/opt.h"
#include "avcodec.h"
#include "codec_internal.h"
#include "encode.h"
#include "libtensix_common.h"

typedef struct LibTensixEncContext {
    const AVClass *class;
    TensixEncoder *enc;
    AVFrame *frame;
    int qp;
    int crf;
    int rc_mode;
    char *preset;
    char *tune;
    char *profile;
    char *level;
    int device_id;
    char *backend;
    int64_t default_duration;
    int draining;
    int eof;
} LibTensixEncContext;

static av_cold int libtensixenc_init(AVCodecContext *avctx)
{
    LibTensixEncContext *ctx = avctx->priv_data;
    TensixEncOptions opts;
    TensixCodec codec;
    const uint8_t *ed = NULL;
    size_t ed_size = 0;
    int ret;

    codec = ff_tensix_codec_from_id(avctx->codec_id);
    if (codec == TENSIX_CODEC_NONE)
        return AVERROR(EINVAL);

    if (avctx->max_b_frames > 0) {
        av_log(avctx, AV_LOG_ERROR,
               "Tensix Neo %s encoder does not support B-frames (-bf %d); use -bf 0\n",
               tensix_codec_name(codec), avctx->max_b_frames);
        return AVERROR(EINVAL);
    }

    if (avctx->pix_fmt != AV_PIX_FMT_YUV420P && avctx->pix_fmt != AV_PIX_FMT_NV12) {
        av_log(avctx, AV_LOG_ERROR,
               "Unsupported input pixel format for Tensix Neo %s encoder (supported: yuv420p, nv12)\n",
               tensix_codec_name(codec));
        return AVERROR(EINVAL);
    }

    ctx->frame = av_frame_alloc();
    if (!ctx->frame)
        return AVERROR(ENOMEM);

    tensix_enc_options_init(&opts);
    opts.width           = avctx->width;
    opts.height          = avctx->height;
    opts.pix_fmt         = ff_tensix_pix_fmt_from_av(avctx->pix_fmt);
    opts.rc_mode         = (TensixRateControlMode)ctx->rc_mode;
    opts.qp              = ctx->qp;
    opts.crf             = ctx->crf;
    opts.bitrate         = avctx->bit_rate;
    opts.maxrate         = avctx->rc_max_rate;
    opts.bufsize         = avctx->rc_buffer_size;
    opts.qmin            = avctx->qmin;
    opts.qmax            = avctx->qmax;
    opts.gop_size        = avctx->gop_size > 0 ? avctx->gop_size : 0;
    opts.keyint_min      = avctx->keyint_min > 0 ? avctx->keyint_min : 0;
    opts.bframes         = 0;
    opts.sar_num         = avctx->sample_aspect_ratio.num;
    opts.sar_den         = avctx->sample_aspect_ratio.den > 0 ? avctx->sample_aspect_ratio.den : 1;
    opts.color_range     = (int)avctx->color_range;
    opts.color_primaries = (int)avctx->color_primaries;
    opts.color_trc       = (int)avctx->color_trc;
    opts.colorspace      = (int)avctx->colorspace;
    opts.global_header   = !!(avctx->flags & AV_CODEC_FLAG_GLOBAL_HEADER);
    opts.device_id       = ctx->device_id;
    opts.preset          = ctx->preset;
    opts.tune            = ctx->tune;
    opts.profile         = (ctx->profile && ctx->profile[0])
                           ? ctx->profile
                           : ff_tensix_profile_name(avctx->codec_id, avctx->profile);
    opts.level           = ctx->level;
    opts.backend         = ctx->backend;

    if (avctx->framerate.num > 0 && avctx->framerate.den > 0) {
        opts.fps_num = avctx->framerate.num;
        opts.fps_den = avctx->framerate.den;
    } else if (avctx->time_base.num > 0 && avctx->time_base.den > 0) {
        opts.fps_num = avctx->time_base.den;
        opts.fps_den = avctx->time_base.num;
    }

    if (avctx->time_base.num > 0 && avctx->time_base.den > 0 &&
        opts.fps_num > 0 && opts.fps_den > 0) {
        ctx->default_duration = av_rescale_q(1, (AVRational){ opts.fps_den, opts.fps_num },
                                             avctx->time_base);
        if (ctx->default_duration <= 0)
            ctx->default_duration = 1;
    } else {
        ctx->default_duration = 1;
    }

    ret = tensix_enc_open(&ctx->enc, codec, &opts);
    if (ret != TENSIX_OK) {
        av_log(avctx, AV_LOG_ERROR,
               "Failed to open Tensix Neo %s encoder: %s\n",
               tensix_codec_name(codec), tensix_status_str(ret));
        return ff_tensix_error_to_averror(ret);
    }

    if (opts.global_header) {
        ret = tensix_enc_get_extradata(ctx->enc, &ed, &ed_size);
        if (ret == TENSIX_OK && ed && ed_size > 0) {
            avctx->extradata = av_mallocz(ed_size + AV_INPUT_BUFFER_PADDING_SIZE);
            if (!avctx->extradata)
                return AVERROR(ENOMEM);
            memcpy(avctx->extradata, ed, ed_size);
            avctx->extradata_size = (int)ed_size;
        }
    }

    if (avctx->bit_rate || avctx->rc_max_rate || avctx->rc_buffer_size) {
        AVCPBProperties *cpb = ff_encode_add_cpb_side_data(avctx);
        if (!cpb)
            return AVERROR(ENOMEM);
        cpb->avg_bitrate = avctx->bit_rate;
        cpb->max_bitrate = avctx->rc_max_rate;
        cpb->buffer_size = avctx->rc_buffer_size;
    }

    return 0;
}

static int libtensixenc_receive_packet(AVCodecContext *avctx, AVPacket *pkt)
{
    LibTensixEncContext *ctx = avctx->priv_data;
    TensixEncodedPacket tpkt;
    int ret;

    if (ctx->eof)
        return AVERROR_EOF;

    for (;;) {
        ret = tensix_enc_receive_packet(ctx->enc, &tpkt);
        if (ret == TENSIX_OK) {
            enum AVPictureType pict_type;
            int quality;

            ret = ff_get_encode_buffer(avctx, pkt, (int64_t)tpkt.size, 0);
            if (ret < 0) {
                tensix_packet_unref(&tpkt);
                return ret;
            }
            memcpy(pkt->data, tpkt.data, tpkt.size);
            pkt->pts      = (tpkt.pts == TENSIX_NOPTS_VALUE) ? AV_NOPTS_VALUE : tpkt.pts;
            pkt->dts      = (tpkt.dts == TENSIX_NOPTS_VALUE) ? pkt->pts : tpkt.dts;
            pkt->duration = (tpkt.duration > 0) ? tpkt.duration : ctx->default_duration;
            if (tpkt.flags & TENSIX_PKT_FLAG_KEY)
                pkt->flags |= AV_PKT_FLAG_KEY;

            pict_type = ff_tensix_pict_type_to_av(tpkt.pict_type);
            if (pict_type == AV_PICTURE_TYPE_NONE)
                pict_type = (pkt->flags & AV_PKT_FLAG_KEY) ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_P;
            quality = (tpkt.qp >= 0) ? tpkt.qp * FF_QP2LAMBDA : 0;
            ff_encode_add_stats_side_data(pkt, quality, NULL, 0, pict_type);

            tensix_packet_unref(&tpkt);
            return 0;
        }
        if (ret == TENSIX_EOF) {
            ctx->eof = 1;
            return AVERROR_EOF;
        }
        if (ret != TENSIX_EAGAIN) {
            if (ret == TENSIX_EIO || ret == TENSIX_EBACKEND)
                ctx->eof = 1;
            av_log(avctx, AV_LOG_ERROR, "Tensix Neo encode receive failed: %s\n",
                   tensix_enc_last_error(ctx->enc));
            return ff_tensix_error_to_averror(ret);
        }

        if (ctx->draining) {
            ctx->eof = 1;
            return AVERROR_EOF;
        }

        ret = ff_encode_get_frame(avctx, ctx->frame);
        if (ret == AVERROR(EAGAIN))
            return AVERROR(EAGAIN);
        if (ret == AVERROR_EOF) {
            ctx->draining = 1;
            ret = tensix_enc_send_frame(ctx->enc, NULL);
            if (ret < 0 && ret != TENSIX_EOF) {
                av_log(avctx, AV_LOG_ERROR, "Tensix Neo encode drain failed: %s\n",
                       tensix_enc_last_error(ctx->enc));
                return ff_tensix_error_to_averror(ret);
            }
            continue;
        }
        if (ret < 0)
            return ret;

        {
            TensixFrame tframe;
            memset(&tframe, 0, sizeof(tframe));
            tframe.width           = ctx->frame->width;
            tframe.height          = ctx->frame->height;
            tframe.pix_fmt         = ff_tensix_pix_fmt_from_av(ctx->frame->format);
            tframe.pts             = (ctx->frame->pts == AV_NOPTS_VALUE) ? TENSIX_NOPTS_VALUE : ctx->frame->pts;
            tframe.dts             = (ctx->frame->pkt_dts == AV_NOPTS_VALUE) ? tframe.pts : ctx->frame->pkt_dts;
            tframe.duration        = ctx->frame->duration > 0 ? ctx->frame->duration : ctx->default_duration;
            tframe.color_range     = (int)ctx->frame->color_range;
            tframe.color_primaries = (int)ctx->frame->color_primaries;
            tframe.color_trc       = (int)ctx->frame->color_trc;
            tframe.colorspace      = (int)ctx->frame->colorspace;
            tframe.sar_num         = ctx->frame->sample_aspect_ratio.num;
            tframe.sar_den         = ctx->frame->sample_aspect_ratio.den > 0 ? ctx->frame->sample_aspect_ratio.den : 1;

            if (ctx->frame->pict_type == AV_PICTURE_TYPE_I) {
                tframe.flags    |= TENSIX_FRAME_FLAG_FORCE_KEY | TENSIX_FRAME_FLAG_KEY;
                tframe.pict_type = TENSIX_PICT_TYPE_I;
            } else {
                tframe.pict_type = ff_tensix_pict_type_from_av(ctx->frame->pict_type);
            }

            tframe.data[0]     = ctx->frame->data[0];
            tframe.data[1]     = ctx->frame->data[1];
            tframe.data[2]     = ctx->frame->data[2];
            tframe.linesize[0] = ctx->frame->linesize[0];
            tframe.linesize[1] = ctx->frame->linesize[1];
            tframe.linesize[2] = ctx->frame->linesize[2];

            ret = tensix_enc_send_frame(ctx->enc, &tframe);
            av_frame_unref(ctx->frame);
            if (ret < 0) {
                if (ret == TENSIX_EIO || ret == TENSIX_EBACKEND)
                    ctx->eof = 1;
                av_log(avctx, AV_LOG_ERROR, "Tensix Neo encode frame failed: %s\n",
                       tensix_enc_last_error(ctx->enc));
                return ff_tensix_error_to_averror(ret);
            }
        }
    }
}

static av_cold void libtensixenc_flush(AVCodecContext *avctx)
{
    LibTensixEncContext *ctx = avctx->priv_data;
    if (ctx->frame)
        av_frame_unref(ctx->frame);
    if (ctx->enc)
        (void)tensix_enc_flush(ctx->enc);
    ctx->draining = 0;
    ctx->eof      = 0;
}

static av_cold int libtensixenc_close(AVCodecContext *avctx)
{
    LibTensixEncContext *ctx = avctx->priv_data;
    if (ctx->enc) {
        tensix_enc_close(ctx->enc);
        ctx->enc = NULL;
    }
    av_frame_free(&ctx->frame);
    return 0;
}

#define OFFSET(x) offsetof(LibTensixEncContext, x)
#define VE AV_OPT_FLAG_VIDEO_PARAM | AV_OPT_FLAG_ENCODING_PARAM

#define LIBTENSIXENC_COMMON_OPTIONS(max_qp, max_crf)                                             \
    { "qp",             "Constant quantizer parameter (-1 for codec default)",                   \
      OFFSET(qp),        AV_OPT_TYPE_INT,    { .i64 = -1 }, -1, max_qp, VE },                    \
    { "crf",            "Constant rate factor (-1 for unset)",                                   \
      OFFSET(crf),       AV_OPT_TYPE_INT,    { .i64 = -1 }, -1, max_crf, VE },                   \
    { "rc_mode",        "Rate control mode",                                                     \
      OFFSET(rc_mode),   AV_OPT_TYPE_INT,    { .i64 = TENSIX_RC_AUTO },                          \
      TENSIX_RC_AUTO, TENSIX_RC_VBR, VE, .unit = "rc_mode" },                                    \
    { "auto",           "Infer mode from bitrate, qp, or crf",                                   \
      0, AV_OPT_TYPE_CONST, { .i64 = TENSIX_RC_AUTO }, 0, 0, VE, .unit = "rc_mode" },            \
    { "cqp",            "Constant quantizer parameter",                                          \
      0, AV_OPT_TYPE_CONST, { .i64 = TENSIX_RC_CQP  }, 0, 0, VE, .unit = "rc_mode" },            \
    { "crf",            "Constant rate factor",                                                  \
      0, AV_OPT_TYPE_CONST, { .i64 = TENSIX_RC_CRF  }, 0, 0, VE, .unit = "rc_mode" },            \
    { "cbr",            "Constant bitrate",                                                      \
      0, AV_OPT_TYPE_CONST, { .i64 = TENSIX_RC_CBR  }, 0, 0, VE, .unit = "rc_mode" },            \
    { "vbr",            "Variable bitrate",                                                      \
      0, AV_OPT_TYPE_CONST, { .i64 = TENSIX_RC_VBR  }, 0, 0, VE, .unit = "rc_mode" },            \
    { "preset",         "Encoding speed/quality preset (ultrafast..slow)",                       \
      OFFSET(preset),    AV_OPT_TYPE_STRING, { .str = "medium" }, 0, 0, VE },                    \
    { "tune",           "Tune encoding parameters (none, zerolatency, psnr, ssim)",              \
      OFFSET(tune),      AV_OPT_TYPE_STRING, { .str = "none" },   0, 0, VE },                    \
    { "profile",        "Set codec profile restriction",                                         \
      OFFSET(profile),   AV_OPT_TYPE_STRING, { .str = NULL },     0, 0, VE },                    \
    { "level",          "Specify codec level (e.g. 3.0, 3.1, 4.0)",                              \
      OFFSET(level),     AV_OPT_TYPE_STRING, { .str = NULL },     0, 0, VE },                    \
    { "tensix_device",  "Tensix Neo NPU device index",                                           \
      OFFSET(device_id), AV_OPT_TYPE_INT,    { .i64 = 0 },        0, 64, VE },                   \
    { "tensix_backend", "Tensix Neo runtime backend or plugin module",                           \
      OFFSET(backend),   AV_OPT_TYPE_STRING, { .str = "auto" },   0, 0, VE },                    \
    { NULL }

static const AVOption libtensixenc_avc_hevc_options[] = {
    LIBTENSIXENC_COMMON_OPTIONS(51, 51)
};

static const AVOption libtensixenc_vp9_av1_options[] = {
    LIBTENSIXENC_COMMON_OPTIONS(255, 63)
};

static const FFCodecDefault libtensixenc_defaults[] = {
    { "b",    "0"  },
    { "g",    "-1" },
    { "qmin", "-1" },
    { "qmax", "-1" },
    { NULL },
};

#define DEFINE_LIBTENSIX_ENCODER(short_name, long_desc, codec_id, opt_tbl)  \
static const AVClass libtensix_##short_name##_enc_class = {                 \
    .class_name = "libtensix_" #short_name " encoder",                      \
    .item_name  = av_default_item_name,                                     \
    .option     = opt_tbl,                                                  \
    .version    = LIBAVUTIL_VERSION_INT,                                    \
};                                                                          \
                                                                            \
const FFCodec ff_libtensix_##short_name##_encoder = {                       \
    .p.name         = "libtensix_" #short_name,                             \
    CODEC_LONG_NAME(long_desc),                                             \
    .p.type         = AVMEDIA_TYPE_VIDEO,                                   \
    .p.id           = codec_id,                                             \
    .priv_data_size = sizeof(LibTensixEncContext),                          \
    .init           = libtensixenc_init,                                    \
    .flush          = libtensixenc_flush,                                   \
    FF_CODEC_RECEIVE_PACKET_CB(libtensixenc_receive_packet),                \
    .close          = libtensixenc_close,                                   \
    .p.capabilities = AV_CODEC_CAP_DELAY | AV_CODEC_CAP_HARDWARE,                                   \
    .caps_internal  = FF_CODEC_CAP_INIT_CLEANUP,                            \
    CODEC_PIXFMTS(AV_PIX_FMT_YUV420P, AV_PIX_FMT_NV12),                     \
    .color_ranges   = AVCOL_RANGE_MPEG | AVCOL_RANGE_JPEG,                  \
    .p.priv_class   = &libtensix_##short_name##_enc_class,                  \
    .defaults       = libtensixenc_defaults,                                \
    .p.wrapper_name = "libtensixvideo",                                     \
};

#if CONFIG_LIBTENSIX_H264_ENCODER
DEFINE_LIBTENSIX_ENCODER(h264, "Tensix Neo H.264 encoder (libtensixvideo)", AV_CODEC_ID_H264, libtensixenc_avc_hevc_options)
#endif
#if CONFIG_LIBTENSIX_VP9_ENCODER
DEFINE_LIBTENSIX_ENCODER(vp9,  "Tensix Neo VP9 encoder (libtensixvideo)",   AV_CODEC_ID_VP9,  libtensixenc_vp9_av1_options)
#endif
#if CONFIG_LIBTENSIX_HEVC_ENCODER
DEFINE_LIBTENSIX_ENCODER(hevc, "Tensix Neo HEVC encoder (libtensixvideo)",  AV_CODEC_ID_HEVC, libtensixenc_avc_hevc_options)
#endif
#if CONFIG_LIBTENSIX_AV1_ENCODER
DEFINE_LIBTENSIX_ENCODER(av1,  "Tensix Neo AV1 encoder (libtensixvideo)",   AV_CODEC_ID_AV1,  libtensixenc_vp9_av1_options)
#endif
