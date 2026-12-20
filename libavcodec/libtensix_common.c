/*
 * Common helpers for FFmpeg libtensixvideo wrappers.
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

#include "libavutil/error.h"
#include "libtensix_common.h"

int ff_tensix_error_to_averror(int status)
{
    switch (status) {
    case TENSIX_OK:       return 0;
    case TENSIX_EAGAIN:   return AVERROR(EAGAIN);
    case TENSIX_EOF:      return AVERROR_EOF;
    case TENSIX_EINVAL:   return AVERROR(EINVAL);
    case TENSIX_ENOMEM:   return AVERROR(ENOMEM);
    case TENSIX_ENOSYS:   return AVERROR(ENOSYS);
    case TENSIX_EBACKEND: return AVERROR_EXTERNAL;
    case TENSIX_EIO:      return AVERROR(EIO);
    case TENSIX_ECODEC:   return AVERROR_INVALIDDATA;
    default:              return AVERROR_EXTERNAL;
    }
}

TensixCodec ff_tensix_codec_from_id(enum AVCodecID id)
{
    switch (id) {
    case AV_CODEC_ID_VP9:  return TENSIX_CODEC_VP9;
    case AV_CODEC_ID_H264: return TENSIX_CODEC_H264;
    case AV_CODEC_ID_HEVC: return TENSIX_CODEC_HEVC;
    case AV_CODEC_ID_AV1:  return TENSIX_CODEC_AV1;
    default:               return TENSIX_CODEC_NONE;
    }
}

TensixPixelFormat ff_tensix_pix_fmt_from_av(enum AVPixelFormat pix_fmt)
{
    if (pix_fmt == AV_PIX_FMT_NV12)
        return TENSIX_PIX_FMT_NV12;
    return TENSIX_PIX_FMT_YUV420P;
}

enum AVPixelFormat ff_tensix_pix_fmt_to_av(TensixPixelFormat pix_fmt)
{
    if (pix_fmt == TENSIX_PIX_FMT_NV12)
        return AV_PIX_FMT_NV12;
    return AV_PIX_FMT_YUV420P;
}

enum AVPictureType ff_tensix_pict_type_to_av(TensixPictureType pict_type)
{
    switch (pict_type) {
    case TENSIX_PICT_TYPE_I: return AV_PICTURE_TYPE_I;
    case TENSIX_PICT_TYPE_P: return AV_PICTURE_TYPE_P;
    case TENSIX_PICT_TYPE_B: return AV_PICTURE_TYPE_B;
    default:                 return AV_PICTURE_TYPE_NONE;
    }
}

TensixPictureType ff_tensix_pict_type_from_av(enum AVPictureType pict_type)
{
    switch (pict_type) {
    case AV_PICTURE_TYPE_I: return TENSIX_PICT_TYPE_I;
    case AV_PICTURE_TYPE_P: return TENSIX_PICT_TYPE_P;
    case AV_PICTURE_TYPE_B: return TENSIX_PICT_TYPE_B;
    default:                return TENSIX_PICT_TYPE_NONE;
    }
}

const char *ff_tensix_profile_name(enum AVCodecID codec_id, int profile)
{
    if (profile == AV_PROFILE_UNKNOWN)
        return NULL;

    switch (codec_id) {
    case AV_CODEC_ID_H264:
        switch (profile) {
        case AV_PROFILE_H264_BASELINE:
        case AV_PROFILE_H264_CONSTRAINED_BASELINE:
            return "baseline";
        case AV_PROFILE_H264_MAIN:
            return "main";
        case AV_PROFILE_H264_HIGH:
            return "high";
        default:
            return NULL;
        }
    case AV_CODEC_ID_HEVC:
        return (profile == AV_PROFILE_HEVC_MAIN) ? "main" : NULL;
    case AV_CODEC_ID_VP9:
        return (profile == AV_PROFILE_VP9_0) ? "profile0" : NULL;
    case AV_CODEC_ID_AV1:
        return (profile == AV_PROFILE_AV1_MAIN) ? "main" : NULL;
    default:
        return NULL;
    }
}
