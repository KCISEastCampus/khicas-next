#!/usr/bin/env python3
"""Verify trusted SSH signatures before publishing and reject backup refs."""

import argparse
import os
import subprocess
import sys


def git(*args):
    return subprocess.check_output(["git", *args], text=True).strip()


def verify(oid, kind):
    result = subprocess.run(
        ["git", "verify-" + kind, "--raw", oid],
        capture_output=True,
        text=True,
        env={**os.environ, "LC_ALL": "C"},
    )
    output = result.stderr + result.stdout
    if result.returncode or not any(
        line.startswith('Good "git" signature for ') for line in output.splitlines()
    ):
        raise RuntimeError(f"{kind} {oid} lacks a trusted SSH signature\n{output.strip()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pre-push", action="store_true")
    parser.add_argument("revisions", nargs="*")
    args = parser.parse_args()
    commits = set()
    tags = set()
    if args.pre_push:
        for line in sys.stdin:
            local_ref, local_oid, remote_ref, remote_oid = line.split()
            if remote_ref.startswith("refs/backup/"):
                raise RuntimeError("Recovery refs must remain local")
            if set(local_oid) == {"0"}:
                continue
            if git("cat-file", "-t", local_oid) == "tag":
                tags.add(local_oid)
            elif local_ref.startswith("refs/tags/"):
                raise RuntimeError("Checkpoint tags must be signed annotated tags")
            tip = git("rev-parse", local_oid + "^{commit}")
            revision = [tip]
            known = subprocess.run(
                ["git", "cat-file", "-e", remote_oid], capture_output=True
            )
            if set(remote_oid) != {"0"} and known.returncode == 0:
                revision.append("^" + remote_oid + "^{commit}")
            else:
                revision += ["--not", "--remotes"]
            commits.update(git("rev-list", *revision).splitlines())
    else:
        for ref in args.revisions or ["HEAD"]:
            if ".." in ref:
                commits.update(git("rev-list", ref).splitlines())
            else:
                oid = git("rev-parse", ref)
                if git("cat-file", "-t", oid) == "tag":
                    tags.add(oid)
                commits.add(git("rev-parse", ref + "^{commit}"))
    for oid in sorted(commits):
        verify(oid, "commit")
    for oid in sorted(tags):
        verify(oid, "tag")
    print(f"SSH signatures verified: {len(commits)} commits, {len(tags)} tags")


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, subprocess.CalledProcessError) as error:
        print(f"Signature check failed: {error}", file=sys.stderr)
        sys.exit(1)
