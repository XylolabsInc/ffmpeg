# Set up this FFmpeg fork with a coding agent

Give your coding agent this prompt:

```text
Set up https://github.com/XylolabsInc/ffmpeg by following its doc/agent-quickstart.md
```

Start it in an empty folder.

## For the agent

- Ask the user before you use sudo, install or load a driver, or open a card.
- Run the prerequisite checks. If something is missing, tell the user and ask before you install it. If not, carry on without asking. Skip everything marked "needs the device" unless the user wants to use a card.
- Follow [Steps](#steps) as far as the smoke test. Stop there; the rest of the page is for later requests. The last output line should be:

  ```text
  MD5=802e69f61f1ade43605c4d927e8328b8
  ```

- Show the user the real output, say whether it matches, and list what you installed and where.

## What to ask for next

- "Decode input.webm with the Tensix VP9 decoder on my card."
- "Encode this clip to HEVC with libtensix_hevc and tell me the bitrate."

The smoke test uses a mock backend. Real decoding and encoding need a Blackhole chip and the tensix-video Python environment.

## Steps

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
git clone --branch v0.2.0 --depth 1 https://github.com/XylolabsInc/tensix-video.git
make -C tensix-video/libtensixvideo PREFIX="$HOME/.local" install
git init -q ffmpeg && cd ffmpeg
git fetch -q --depth 1 https://github.com/XylolabsInc/ffmpeg.git 46795294a239d10f66de4a0ff8f3cc3e40a57515
git checkout -q FETCH_HEAD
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
