#!/usr/bin/env python3
"""Record the VST3 editor and stereo impulse response in a five-second MP4."""

import argparse
import os
from pathlib import Path
import select
import subprocess
import tempfile


def record(args, capture_dir):
    read_fd, write_fd = os.pipe()
    with os.fdopen(read_fd, "rb") as display_number, (capture_dir / "xvfb.log").open("w+") as server_log:
        try:
            server = subprocess.Popen(
                [args.xvfb, "-displayfd", str(write_fd), "-screen", "0", "1280x1024x24", "-nolisten", "tcp"],
                pass_fds=(write_fd,), stderr=server_log,
            )
        finally:
            os.close(write_fd)

        try:
            if not select.select([display_number], [], [], 15)[0]:
                raise RuntimeError("Timed out starting the plugin capture display")
            display = display_number.readline().decode().strip()
            if not display.isdecimal():
                raise RuntimeError("Xvfb did not provide a capture display")
            subprocess.run(
                [args.host, str(args.plugin), str(capture_dir)], check=True, timeout=120,
                env={**os.environ, "DISPLAY": f":{display}"},
            )
        except (RuntimeError, subprocess.SubprocessError):
            server_log.seek(0)
            print(server_log.read(2000), flush=True)
            raise
        finally:
            server.terminate()
            server.wait(timeout=10)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", required=True)
    parser.add_argument("--plugin", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--xvfb", default="Xvfb")
    parser.add_argument("--ffmpeg", default="ffmpeg")
    args = parser.parse_args()
    args.plugin = args.plugin.resolve(strict=True)
    args.output = args.output.resolve()
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.unlink(missing_ok=True)

    with tempfile.TemporaryDirectory(prefix="ui-test-", dir=args.output.parent) as directory:
        capture_dir = Path(directory)
        record(args, capture_dir)
        size, frame_rate = (capture_dir / "video.txt").read_text().split()
        video = capture_dir / "capture.mp4"
        subprocess.run(
            [args.ffmpeg, "-hide_banner", "-loglevel", "error",
             "-f", "rawvideo", "-pixel_format", "rgb24", "-video_size", size, "-framerate", frame_rate,
             "-i", str(capture_dir / "frames.rgb"), "-i", str(capture_dir / "audio.wav"),
             "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2", "-c:v", "libx264", "-pix_fmt", "yuv420p",
             "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", str(video)],
            check=True, timeout=60,
        )
        video.replace(args.output)
    print(f"Recorded {args.output}")


if __name__ == "__main__":
    main()
