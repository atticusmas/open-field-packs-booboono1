#!/usr/bin/env python3
"""Build a pack of this repository with a checkout of open-field.

  python3.12 -I build.py --open-field ~/open-field zooq
  python3.12 -I build.py --open-field ~/open-field --keep zooq     (also writes zooq.pack at the top of this repository)
  python3.12 -I build.py --open-field ~/open-field --out FOLDER zooq

A pack is a folder here with a recipe.json, whose sources are named from this folder (zooq/zooq.cpp). The sources and
open-field's tools are copied into a new temporary folder and built there: the checkout is only read. The table and
the card are made again from profile.json and recipe.json; a kept one that differs stops the build, unless --make
writes it back. The pack goes to --out (default out/). No firmware file is needed. Standard library only.
"""
import argparse, hashlib, json, os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.abspath(__file__))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--open-field", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "out"))
    ap.add_argument("--keep", action="store_true", help="also write the pack at the top of this repository")
    ap.add_argument("--make", action="store_true", help="write changed tables and cards back")
    ap.add_argument("packs", nargs="+")
    a = ap.parse_args()
    of = os.path.abspath(os.path.expanduser(a.open_field))
    out = os.path.abspath(os.path.expanduser(a.out))
    os.makedirs(out, exist_ok=True)
    with tempfile.TemporaryDirectory() as work:
        for part in ("tools", "linker", "module", "profiles"):
            shutil.copytree(os.path.join(of, part), os.path.join(work, part))
        os.symlink(os.path.join(of, "open-xy"), os.path.join(work, "open-xy"))
        os.makedirs(os.path.join(work, "build"))

        def run(*words):
            done = subprocess.run([sys.executable, "-I", "-B"] + list(words), cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if done.returncode:
                sys.exit(done.stdout + "\n%s failed" % words[0])

        for pack in a.packs:
            shutil.copytree(os.path.join(ROOT, pack), os.path.join(work, pack))
            recipe = json.load(open(os.path.join(ROOT, pack, "recipe.json")))
            made = []
            profile = "profiles/op1f-1.7.3.json"
            if os.path.exists(os.path.join(ROOT, pack, "profile.json")):
                profile = pack + "/profile.json"
                for table in json.load(open(os.path.join(ROOT, profile)))["tables"]:
                    made.append((table["file"], ["tools/table_build.py", "--profile", profile, "--table", table["file"]]))
            if recipe.get("card"):
                card = [s for s in recipe["sources"] if s.endswith("_card.s")][0]
                made.append((card, ["tools/pack_build.py", "card", "--recipe", pack + "/recipe.json"]))
            for path, words in made:
                full = os.path.join(work, path)
                kept = open(full, "rb").read() if os.path.exists(full) else None
                if kept is not None:
                    os.remove(full)
                run(*words, "--out", path)
                new = open(full, "rb").read()
                if new != kept:
                    if not a.make:
                        sys.exit("%s is not what its recipe or profile gives: run with --make" % path)
                    open(os.path.join(ROOT, path), "wb").write(new)
            run("tools/pack_build.py", "build3", "--recipe", pack + "/recipe.json", "--profile", profile, "--out", "made.pack")
            data = open(os.path.join(work, "made.pack"), "rb").read()
            os.remove(os.path.join(work, "made.pack"))
            for folder in [out] + ([ROOT] if a.keep else []):
                open(os.path.join(folder, recipe["name"] + ".pack"), "wb").write(data)
            print("%s version %d: %d bytes, SHA-256 %s" % (recipe["name"], recipe["version"], len(data), hashlib.sha256(data).hexdigest()))


main()
