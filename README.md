# FFmpeg README

This FFmpeg fork adds VP9, H.264, HEVC, and AV1 codecs through libtensixvideo. After [building it with the Tensix bridge](#quickstart-for-agents), decode a VP9 clip.

```sh
ffmpeg -c:v libtensix_vp9 -i input.webm -f null -
```

The [Tensix backend](https://github.com/XylolabsInc/tensix-video/blob/56ebcf226f9cc91e50bc1a53d9b9d3ab3cbd18d9/README.md#codec-status) passed bit-exact checks for eight codec implementations on Blackhole p300c with TT-NN 0.83.0.

[Hugging Face collection](https://huggingface.co/collections/Xylolabs/tenstorrent-tensix-bfp4-bfp8-6b043e4d8a67f2e9f58155cb) · [Xylolabs](https://xylolabs.com)

## Quickstart (for agents)

Prerequisites:

```sh
uname -sm                                # Linux x86_64
cc --version | head -1                   # any C compiler (gcc 13.3.0 on the test host)
nasm -v                                  # NASM version 2.16.01 on the test host
pkg-config --version                     # any; configure finds libtensixvideo through tensixvideo.pc
python3 --version                        # Python 3.12.3 on the test host; the codecs run tensix_video_worker.py with it
df -Pk . | awk 'NR==2 {print ($4 >= 3145728) ? "disk-ok" : "need 3 GiB"}'
lspci -d 1e52:b140                       # needs the device: one line per Blackhole chip
```

Install `libtensixvideo` from [tensix-video](https://github.com/XylolabsInc/tensix-video) first; `configure` requires `tensixvideo >= 0.2.0`. tensix-video pins a commit of this branch as its `third_party/ffmpeg` submodule.

```sh
git clone --depth 1 https://github.com/XylolabsInc/tensix-video.git
make -C tensix-video/libtensixvideo PREFIX="$HOME/.local" install
git clone --depth 1 --branch n9.1-tensix https://github.com/XylolabsInc/ffmpeg.git && cd ffmpeg
PKG_CONFIG_PATH="$HOME/.local/lib/pkgconfig" ./configure --prefix="$HOME/.local" --enable-version3 --enable-libtensixvideo
make -j"$(nproc)" && make install
export PATH="$HOME/.local/bin:$PATH" LD_LIBRARY_PATH="$HOME/.local/lib"
```

Smoke test, no device. The second command encodes two test frames through the mock backend in tensix-video's `libtensixvideo/tests/mock_plugin.py`:

```sh
ffmpeg -hide_banner -decoders | grep libtensix
# V....D libtensix_av1        Tensix Neo AV1 decoder (libtensixvideo) (codec av1)
# V....D libtensix_h264       Tensix Neo H.264 decoder (libtensixvideo) (codec h264)
# V....D libtensix_hevc       Tensix Neo HEVC decoder (libtensixvideo) (codec hevc)
# V....D libtensix_vp9        Tensix Neo VP9 decoder (libtensixvideo) (codec vp9)
TENSIX_VIDEO_PYTHONPATH="$PWD/../tensix-video/libtensixvideo/tests" \
TENSIX_VIDEO_PLUGINS="encode:h264=mock_plugin:MockEncoder" \
ffmpeg -hide_banner -loglevel error -f lavfi -i testsrc=size=64x64:rate=1 -frames:v 2 -c:v libtensix_h264 -f md5 -
# MD5=802e69f61f1ade43605c4d927e8328b8
```

Needs the device. The codecs start `tensix_video_worker.py` with `python3`, or with `TENSIX_VIDEO_PYTHON` when it is set, and that Python must import `tensix_video` (run the tensix-video quickstart in `../tensix-video` first):

```sh
export TENSIX_VIDEO_PYTHON="$PWD/../tensix-video/.venv/bin/python"
ffmpeg -c:v libtensix_vp9 -i input.webm -f null -
```

Common failures:

- `libtensixvideo is version3 and --enable-version3 is not specified.` → add `--enable-version3`.
- `ERROR: tensixvideo >= 0.2.0 not found using pkg-config` → install `libtensixvideo` and point `PKG_CONFIG_PATH` at its `lib/pkgconfig`.
- `nasm not found or too old` → install NASM, or configure with `--disable-x86asm`.
- `error while loading shared libraries: libtensixvideo.so.0` → `export LD_LIBRARY_PATH="$HOME/.local/lib"`.
- `no Tensix Neo encode backend installed for codec 'h264' (No module named 'tensix_video')` → set `TENSIX_VIDEO_PYTHON` to the tensix-video virtual environment's Python.

Outputs: `ffmpeg`, `ffprobe`, `ffplay` (when SDL2 is found) and the static `libav*` libraries and headers under `$HOME/.local`; `libtensixvideo.so.0.2.0` and `share/tensixvideo/tensix_video_worker.py` from tensix-video in the same prefix.

### Slow start (for humans)

This branch is FFmpeg 9.1 with eight `libtensix_*` codecs: VP9, H.264, HEVC and AV1, each as a decoder and an encoder. They pass frames to `libtensixvideo`, which runs the Tensix kernels in a Python worker.

1. Build and install `libtensixvideo` from tensix-video so `pkg-config` finds `tensixvideo.pc`.
2. Configure with `--enable-version3 --enable-libtensixvideo`. FFmpeg lists libtensixvideo as a version 3 library, so the build is LGPL version 3 or later.
3. `make install` puts `ffmpeg` in the prefix, and `ffmpeg -decoders` lists the four `libtensix_*` decoders.

[tensix-video](https://github.com/XylolabsInc/tensix-video) has the codec status, the Python CLI and the worker setup. [INSTALL.md](INSTALL.md) covers the upstream build.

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
