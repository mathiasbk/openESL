#!/usr/bin/env python3
"""The version of the AP firmware and of the tag firmware, worked out from git.

    fw_version.py ap|tag        prints the version, such as 0.4.5
    fw_version.py tag-<build>   the firmware of one tag model (tag-29, tag-154: shared/models.json)
    fw_version.py --all         prints "ap 0.4.6", "tag 0.4.5" and "tag-29 0.4.5", "tag-154 0.4.3",
                                one per line

The VERSION file names the release. A part of the firmware keeps the version of the release
it last changed in: going back through the release tags (v1.2.3, newest first), as long as
the part's files are the same in a release as in this checkout, the part has that release's
version. So when only the AP changed since v0.4.5, release 0.4.6 has AP firmware 0.4.6 and
tag firmware 0.4.5 again, the tags see no new firmware and nobody sends it to them over the
radio. Nothing is bumped by hand; a file a part is built from changes its version.

The tag firmware is one part per model ("tag-29", "tag-154", ...): a model keeps its version
until a file in its own build changes, so adding a model, or changing the panel header of one,
gives the other models nothing new to download. What the model's entry in shared/models.json
puts into the firmware (MODEL_FIELDS) counts as one of its files, and so does the model's own
block of the generated tag/src/model_gen.h (what the generator writes for it); the rest of
model_gen.h and models_gen.h do not, since they change for every model when one is added
(safe while the tag code takes only its own block's MODEL_ESL_* from models_gen.h: should it use
ESL_MODEL_LIST or ESL_MODEL_COUNT, models_gen.h has to count per model again). The
generator itself, tools/gen_models.py, is not a tag file: what it writes is in those headers,
so a change to its checks or to its other outputs gives no tag new firmware. The part "tag" is
all tag firmware together (the release notes). The test vectors in shared/test-vectors are
read only by tests, never built into firmware, so they count for no part.

Which files a part is built from is in parts() below. A file listed by mistake only gives a
part a new version it did not need; a file missing from it would give changed firmware the
old version, so the list is wide. Uncommitted changes count (the files are compared with
the working tree).

Without git, or without release tags (a download of the sources, or a shallow clone), the
version is the VERSION file's, as before; a warning says so. CI checks out the whole
history, and the release job checks that the images carry the versions this script gives.

The AP build and the simulation ask this script when they configure, so after a git fetch
that brought new tags, or a change in the sources, a local build that only recompiles can
keep the earlier version: idf.py reconfigure (or a clean build) picks up the new one. CI
builds from scratch.
"""
import ast
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NOT_DOCS = ":(exclude,glob)**/*.md"
# read only by tests (ap/test, tools/flash-tui, tools/esl-client), never built into firmware
NOT_VECTORS = ":(exclude)shared/test-vectors"


def webui_files():
    """The web page's scripts and stylesheets the AP packs into its own page, for any board
    (MODULES in ap/main/webui.py, and js/aptabs.js and css/style.css, which every page has)"""
    with open(os.path.join(ROOT, "ap", "main", "webui.py"), encoding="utf-8") as f:
        tree = ast.parse(f.read())
    for node in tree.body:
        if isinstance(node, ast.Assign) and any(getattr(t, "id", None) == "MODULES" for t in node.targets):
            mods = ast.literal_eval(node.value).values()
            js = ["aptabs.js"] + [j for m in mods for j in m["js"]]
            css = ["style.css"] + [c for m in mods for c in m["css"]]
            return sorted({"web/js/" + j for j in js} | {"web/css/" + c for c in css})
    sys.exit("fw_version.py: no MODULES in ap/main/webui.py")


def models():
    sys.path.insert(0, os.path.join(ROOT, "shared"))
    import models as registry
    return registry.load()


def parts():
    ps = {
        # tag/tools/build.py holds the SDCC version and the build flags; tag/fonts/src is only
        # the source of the generated tag/fonts/font_*.c
        "tag": ["shared", "tag/src", "tag/boot", "tag/fonts/*.c", "tag/tools/build.py", NOT_DOCS, NOT_VECTORS],
        # ap/dependencies.lock holds the ESP-IDF version; the AP serves tabs of the web page
        # (index.html, the scripts and stylesheets in ap/main/webui.py, and the example layout
        # files and the renderer, web/wasm/web_api.c, for the Design tab) and draws its status
        # screen with the tag's small font and headers (ap/components/esl_core/CMakeLists.txt)
        "ap": ["shared", "ap", ":(exclude)ap/test", "tag/src", "tag/fonts/*.c", "web/index.html",
               "tag/designs/layouts", "web/wasm/web_api.c", "web/build.py", "tools/gen_models.py", NOT_DOCS,
               NOT_VECTORS] + webui_files(),
    }
    for m in models():
        if m["radio"] == "ble":
            continue
        # one model: the tag sources without the other models' panel headers and without the
        # generated model lists (the model's own entry in models.json is compared separately)
        ps["tag-" + m["build"]] = [
            "shared", ":(exclude)shared/models_gen.h", ":(exclude)shared/models.json",
            ":(glob)tag/src/*.c", ":(glob)tag/src/*.h", ":(exclude)tag/src/model_gen.h",
            "tag/src/hal", "tag/src/panels/%s.h" % m["panel"],
            "tag/boot", "tag/fonts/*.c", "tag/tools/build.py", NOT_DOCS, NOT_VECTORS]
    return ps


# The fields of a model's entry in shared/models.json that its firmware depends on (model_gen.h,
# models_gen.h, and the radio, protocol and image format it is written for); the vendor, label,
# photo and status do not
MODEL_FIELDS = ("code", "build", "name", "chip", "radio", "protocol", "image", "width", "height", "colors", "panel")


def read_version(at=None):
    if at:
        return git("show", "%s:VERSION" % at).stdout.strip()
    with open(os.path.join(ROOT, "VERSION")) as f:
        return f.read().strip()


def git(*args):
    return subprocess.run(["git", "-C", ROOT] + list(args), capture_output=True, text=True)


def release_tags():
    """The release tags (no pre-releases), newest first"""
    r = git("tag", "--list", "v*")
    if r.returncode:
        return None
    tags = [t for t in r.stdout.split() if re.fullmatch(r"v\d+\.\d+\.\d+", t)]
    return sorted(tags, key=lambda t: tuple(int(n) for n in t[1:].split(".")), reverse=True)


def unchanged_since(tag, paths, at=None):
    """The files are the same in the release tag as in the working tree (untracked ones too),
    or as in the commit at"""
    if at:
        return not git("diff", "--quiet", tag, at, "--", *paths).returncode
    if git("diff", "--quiet", tag, "--", *paths).returncode:
        return False
    return not git("ls-files", "--others", "--exclude-standard", "--", *paths).stdout.strip()


def model_entry(build, at=None):
    """What the firmware takes from the model's entry in shared/models.json (MODEL_FIELDS) at a
    commit (None if the model is not there), or in the working tree"""
    import json
    if at:
        r = git("show", "%s:shared/models.json" % at)
        text = r.stdout if r.returncode == 0 else "{\"models\": []}"
    else:
        with open(os.path.join(ROOT, "shared", "models.json"), encoding="utf-8") as f:
            text = f.read()
    for m in json.loads(text)["models"]:
        if m["build"] == build:
            return {k: m.get(k) for k in MODEL_FIELDS}
    return None


def model_block(build, at=None):
    """The model's own block of tag/src/model_gen.h ("#if MODEL == <build>" up to the next
    #elif, #else or #endif) at a commit, or in the working tree; None if it has none"""
    if at:
        r = git("show", "%s:tag/src/model_gen.h" % at)
        text = r.stdout if r.returncode == 0 else ""
    else:
        try:
            with open(os.path.join(ROOT, "tag", "src", "model_gen.h"), encoding="utf-8") as f:
                text = f.read()
        except OSError:
            text = ""
    m = re.search(r"^#(?:el)?if MODEL == %s\n(.*?)^#(?:elif|else|endif)" % re.escape(build), text, re.S | re.M)
    return m.group(1) if m else None


def version(part, paths=None, current=None, at=None):
    """The part's version in the working tree, or in the commit at (a branch, a tag, a sha)"""
    paths = paths or parts()[part]
    build = part[4:] if part.startswith("tag-") else None
    current = current or read_version(at)
    try:
        tags = release_tags()
    except OSError:
        tags = None
    if not tags:
        print("fw_version.py: no git or no release tags here, %s firmware gets VERSION (%s)" % (part, current),
              file=sys.stderr)
        return current
    found = current
    for tag in tags:
        # a release newer than VERSION (VERSION not bumped yet) says nothing about this one
        if tuple(int(n) for n in tag[1:].split(".")) > tuple(int(n) for n in current.split(".")):
            continue
        if not unchanged_since(tag, paths, at):
            break
        if build and (model_entry(build, tag) != model_entry(build, at) or
                      model_block(build, tag) != model_block(build, at)):
            break
        found = tag[1:]
    return found


def main():
    if sys.argv[1:] == ["--all"]:
        for part in ["ap", "tag"] + ["tag-" + m["build"] for m in models() if m["radio"] != "ble"]:
            print(part, version(part))
    elif len(sys.argv) == 2 and sys.argv[1] in parts():
        print(version(sys.argv[1]))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
