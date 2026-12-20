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

#ifndef AVCODEC_LIBTENSIX_COMMON_H
#define AVCODEC_LIBTENSIX_COMMON_H

#include <tensix_video.h>
#include "libavutil/frame.h"
#include "libavutil/pixfmt.h"
#include "codec_id.h"
#include "defs.h"

int ff_tensix_error_to_averror(int status);
TensixCodec ff_tensix_codec_from_id(enum AVCodecID id);
TensixPixelFormat ff_tensix_pix_fmt_from_av(enum AVPixelFormat pix_fmt);
enum AVPixelFormat ff_tensix_pix_fmt_to_av(TensixPixelFormat pix_fmt);
enum AVPictureType ff_tensix_pict_type_to_av(TensixPictureType pict_type);
TensixPictureType ff_tensix_pict_type_from_av(enum AVPictureType pict_type);
const char *ff_tensix_profile_name(enum AVCodecID codec_id, int profile);

#endif /* AVCODEC_LIBTENSIX_COMMON_H */
