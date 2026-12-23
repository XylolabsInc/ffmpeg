# FFmpeg README

This branch is FFmpeg 9.1 with VP9, H.264, HEVC and AV1 decoders and encoders that run on Tenstorrent Tensix chips. They pass frames to `libtensixvideo`, which runs the Tensix kernels in a Python worker. The [Tensix backend](https://github.com/XylolabsInc/tensix-video#codec-status) passed bit-exact checks for eight codec implementations on Blackhole p300c with TT-NN 0.83.0.

[Hugging Face collection](https://huggingface.co/collections/Xylolabs/tenstorrent-tensix-bfp4-bfp8-6b043e4d8a67f2e9f58155cb) · [Xylolabs](https://xylolabs.com)

## Quickstart with agents

```sh
claude "Set up https://github.com/XylolabsInc/ffmpeg by following its doc/agent-quickstart.md"
```

Codex and other coding agents take the same text.

## Slowstart for humans

These steps are for Ubuntu on x86-64. They build `libtensixvideo` from [tensix-video](https://github.com/XylolabsInc/tensix-video), then this branch, and install both in `~/.local`:

```sh
sudo apt update && sudo apt install -y build-essential git nasm pkg-config python3
git clone --depth 1 https://github.com/XylolabsInc/tensix-video.git
make -C tensix-video/libtensixvideo PREFIX="$HOME/.local" install
git clone --depth 1 --branch n9.1-tensix https://github.com/XylolabsInc/ffmpeg.git
cd ffmpeg
PKG_CONFIG_PATH="$HOME/.local/lib/pkgconfig" ./configure --prefix="$HOME/.local" \
  --enable-version3 --enable-libtensixvideo
make -j"$(nproc)" && make install
export PATH="$HOME/.local/bin:$PATH" LD_LIBRARY_PATH="$HOME/.local/lib"
ffmpeg -hide_banner -decoders | grep libtensix
```

```text
 V....D libtensix_av1        Tensix Neo AV1 decoder (libtensixvideo) (codec av1)
 V....D libtensix_h264       Tensix Neo H.264 decoder (libtensixvideo) (codec h264)
 V....D libtensix_hevc       Tensix Neo HEVC decoder (libtensixvideo) (codec hevc)
 V....D libtensix_vp9        Tensix Neo VP9 decoder (libtensixvideo) (codec vp9)
```

To use them you need a Blackhole chip and tensix-video's Python environment; its [README](https://github.com/XylolabsInc/tensix-video#slowstart-for-humans) sets both up. Then point FFmpeg at that Python:

```sh
export TENSIX_VIDEO_PYTHON="$PWD/../tensix-video/.venv/bin/python"
ffmpeg -c:v libtensix_vp9 -i input.webm -f null -
```

FFmpeg lists libtensixvideo as a version 3 library, so this build is LGPL version 3 or later. [INSTALL.md](INSTALL.md) covers the upstream build.

---

FFmpeg is a collection of libraries and tools to process multimedia content
such as audio, video, subtitles and related metadata.

## Libraries

* `libavcodec` provides implementation of a wider range of codecs.
* `libavformat` implements streaming protocols, container formats and basic I/O access.
* `libavutil` includes hashers, decompressors and miscellaneous utility functions.
* `libavfilter` provides means to alter decoded audio and video through a directed graph of connected filters.
* `libavdevice` provides an abstraction to access capture and playback devices.
* `libswresample` implements audio mixing and resampling routines.
* `libswscale` implements color conversion and scaling routines.

## Tools

* [ffmpeg](https://ffmpeg.org/ffmpeg.html) is a command line toolbox to
  manipulate, convert and stream multimedia content.
* [ffplay](https://ffmpeg.org/ffplay.html) is a minimalistic multimedia player.
* [ffprobe](https://ffmpeg.org/ffprobe.html) is a simple analysis tool to inspect
  multimedia content.
* Additional small tools such as `aviocat`, `ismindex` and `qt-faststart`.

## Documentation

The offline documentation is available in the **doc/** directory.

The online documentation is available in the main [website](https://ffmpeg.org)
and in the [wiki](https://trac.ffmpeg.org).

### Examples

Coding examples are available in the **doc/examples** directory.

## License

FFmpeg codebase is mainly LGPL-licensed with optional components licensed under
GPL. Please refer to the LICENSE file for detailed information.

## Contributing

Patches should be submitted to [Forgejo](https://code.ffmpeg.org/FFmpeg/FFmpeg/pulls) or the [ffmpeg-devel mailing list](https://lists.ffmpeg.org/mailman3/lists/ffmpeg-devel.ffmpeg.org/) using `git format-patch` or `git send-email`. Github pull requests should be avoided because they are not part of our review process and **will be ignored**.

See [https://ffmpeg.org/developer.html](https://ffmpeg.org/developer.html) for more information.

## Trademarks

Independent community project; not affiliated with, endorsed by, or sponsored by Tenstorrent Inc. Tenstorrent, Tensix, Blackhole, and Wormhole are trademarks or registered trademarks of Tenstorrent Inc.
