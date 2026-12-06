/*
 * SPDX-License-Identifier: Apache-2.0
 * Copyright 2026 Xylolabs
 *
 * Common helpers for FFmpeg libtensixvideo wrappers.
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
