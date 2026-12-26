import argparse
import pathlib
import shutil
import subprocess
import tempfile
import time


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", required=True)
    parser.add_argument("--files", type=int, default=20000)
    parser.add_argument("--timeout", type=float, default=120)
    parser.add_argument("--create-timeout", type=float, default=180)
    parser.add_argument("--delta-changes", type=int, default=0)
    parser.add_argument("--keep", action="store_true")
    args = parser.parse_args()
    if args.files < 1:
        parser.error("--files must be positive")
    if args.delta_changes < 0 or args.delta_changes > args.files:
        parser.error("--delta-changes must be between 0 and --files")

    cli = str(pathlib.Path(args.cli).resolve())
    root = pathlib.Path(tempfile.mkdtemp(prefix="omtsc-activation-benchmark-"))
    try:
        before = root / "before"
        after = root / "after"
        game = root / "game"
        library = root / "library"
        before.mkdir()
        game.mkdir()
        relative_paths = []
        for index in range(args.files):
            path = after / "Content" / "Route" / f"section-{index // 200:03d}" / f"file-{index % 200:03d}.bin"
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(f"payload-{args.files}-{index}\n".encode())
            if index < args.delta_changes:
                relative_paths.append(path.relative_to(after))

        def run(arguments, timeout):
            return subprocess.run(arguments, check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=timeout)

        run([cli, "init", "--library", str(library), "--game", str(game)], 30)
        started = time.monotonic()
        run([cli, "modkit-create", "--library", str(library), "--id", "perf", "--name", "Performance", "--version", "1.0", "--category", "route", "--before", str(before), "--after", str(after), "--accept"], args.create_timeout)
        create_seconds = time.monotonic() - started
        run([cli, "profile-create", "--library", str(library), "--id", "perf-profile", "--name", "Performance", "--kind", "route"], 30)
        run([cli, "profile-add", "--library", str(library), "--profile", "perf-profile", "--modkit", "perf", "--version", "1.0"], 30)

        started = time.monotonic()
        activated = run([cli, "activate", "--library", str(library), "--profile", "perf-profile"], args.timeout)
        activate_seconds = time.monotonic() - started
        status = run([cli, "status", "--library", str(library)], 30).stdout.strip().splitlines()
        expected_status = f"Managed paths: {args.files}"
        if expected_status not in status:
            raise RuntimeError(f"Unexpected status: {status}")

        started = time.monotonic()
        shutil.copytree(after, root / "full-copy", dirs_exist_ok=True)
        copy_seconds = time.monotonic() - started
        print(f"files={args.files}")
        print(f"create_seconds={create_seconds:.3f}")
        print(f"activate_seconds={activate_seconds:.3f}")
        print(f"normal_copy_seconds={copy_seconds:.3f}")
        print(activated.stdout.strip().splitlines()[-1])
        print(expected_status)

        if args.delta_changes:
            after_delta = root / "after-delta"
            shutil.copytree(after, after_delta)
            for relative in relative_paths:
                (after_delta / relative).write_bytes(b"delta-payload\n")
            started = time.monotonic()
            run([cli, "modkit-create", "--library", str(library), "--id", "delta", "--name", "Delta", "--version", "1.0", "--category", "route", "--before", str(after), "--after", str(after_delta), "--accept"], args.create_timeout)
            delta_create_seconds = time.monotonic() - started
            run([cli, "profile-create", "--library", str(library), "--id", "perf-delta", "--name", "Performance Delta", "--kind", "route"], 30)
            run([cli, "profile-add", "--library", str(library), "--profile", "perf-delta", "--modkit", "perf", "--version", "1.0"], 30)
            run([cli, "profile-add", "--library", str(library), "--profile", "perf-delta", "--modkit", "delta", "--version", "1.0"], 30)
            for relative in relative_paths:
                run([cli, "profile-override", "--library", str(library), "--profile", "perf-delta", "--path", relative.as_posix(), "--modkit", "delta"], 30)
            started = time.monotonic()
            delta_activated = run([cli, "activate", "--library", str(library), "--profile", "perf-delta"], args.timeout)
            delta_activate_seconds = time.monotonic() - started
            delta_summary = delta_activated.stdout.strip().splitlines()[-1]
            expected_delta = f"Copied: {args.delta_changes}, removed: 0, restored: 0, unchanged: {args.files - args.delta_changes}"
            if delta_summary != expected_delta:
                raise RuntimeError(f"Unexpected delta result: {delta_summary}")
            print(f"delta_create_seconds={delta_create_seconds:.3f}")
            print(f"delta_activate_seconds={delta_activate_seconds:.3f}")
            print(delta_summary)
        if args.keep:
            print(f"benchmark_dir={root}")
    finally:
        if not args.keep:
            shutil.rmtree(root)


if __name__ == "__main__":
    main()
