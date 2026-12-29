"""Fuse a single DD1 frame with its battle log. Saves only annotate matching units."""

import json
import os
import re
import shutil
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

import cv2 as cv
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
STEAM = Path.home() / "Library/Application Support/Steam"
DATA = Path(
    os.getenv(
        "DD1_MAC_DATA",
        STEAM
        / "steamapps/common/DarkestDungeon/_osx/Darkest.app/Contents/Resources/data",
    )
)
PHASES = ("bs_turn_select_skill", "bs_turn_select_targets")


def iso(seconds):
    return datetime.fromtimestamp(seconds, timezone.utc).isoformat()


def context(profile, start):
    """Return separately timestamped last-saved values, never a fallback actor."""
    if not profile:
        return {}, None
    files = [profile / f"persist.{name}.json" for name in ("raid", "roster")]
    stamps = [p.stat().st_mtime for p in files]
    if min(stamps) < start - 2 or abs(stamps[0] - stamps[1]) > 3:
        return {}, None

    def read(p):
        result = subprocess.run(
            [ROOT / "build/ddread"],
            input=p.read_bytes(),
            timeout=2,
            capture_output=True,
            check=True,
        )
        return json.loads(result.stdout)["base_root"]

    raid, roster = map(read, files)
    if not raid.get("inbattle") or stamps != [p.stat().st_mtime for p in files]:
        return {}, None
    units = {}
    for guid in raid["party"]["heroes"]:
        h = roster["heroes"][str(guid)]["hero_file_data"]["raw_data"]["base_root"]
        units[(guid, h["heroClass"])] = dict(
            name=h["actor"]["name"],
            hp=h["actor"]["current_hp"],
            stress=h.get("m_Stress"),
            skills=h["skills"]["selected_combat_skills"],
        )
    for row in raid["battle"]["enemies"].values():
        e = row["data"]
        units[(e["battle_guid"], e["monster_class"])] = dict(
            name=e["actor"]["name"], hp=e["actor"]["current_hp"]
        )
    return units, dict(
        raid=iso(stamps[0]), roster=iso(stamps[1]), round=raid["battle"]["round"]
    )


def log_state(text, pid):
    block = text.rsplit("] Battle!", 1)[-1]
    phases = re.findall(
        r"^\[([^\]]+)\].*?Battle: state change to (\w+), .*?\. (\d+)\s*$", block, re.M
    )
    if not phases or phases[-1][2] != str(pid) or phases[0][1] != "bs_create":
        return None, []
    # Only the last contiguous formation is current. Fallen enemies can
    # disappear and position 3 can follow position 1 for a two-slot monster.
    positions = {}
    for line in reversed(block.splitlines()):
        if not line.strip():
            continue
        match = re.search(
            r"RERANK-POS guid=(\d+) \(([\w-]+)\).*?rank=0x([0-9a-fA-F]+) pos=(\d+)",
            line,
        )
        if not match:
            if positions:
                break
            continue
        guid, kind, bits, rank = match.groups()
        key = (int(guid), kind)
        if key in positions:
            break
        slots = [i + 1 for i in range(4) if int(bits, 16) & (1 << i)]
        if not slots or slots[0] != int(rank):
            return None, {}
        positions[key] = slots
    state = dict(
        phase=phases[-1][1],
        atLocal=phases[-1][0],
        round=sum(p[1] == "bs_start_round" for p in phases),
        start=phases[0][0],
    )
    return state, positions


def segments(mask, gap=2):
    ids = np.flatnonzero(mask)
    return [
        (int(v[0]), int(v[-1]))
        for v in np.split(ids, np.where(np.diff(ids) > gap)[0] + 1)
        if len(v)
    ]


def hud(image):
    # Coordinates in the native helper's 1440x810 capture, not desktop pixels.
    b, g, r = image[518].astype(int).T
    gold = [
        (x + y) // 2
        for x, y in segments((g > 90) & (r > 120) & (r > b * 1.3))
        if 65 < y - x < 115 and y < 720
    ]
    b, g, r = image[525].astype(int).T
    bars = [
        (x, y - x + 1)
        for x, y in segments((r > 65) & (r > g * 1.3) & (r > b * 1.45))
        if 3 <= y - x <= 308
    ]
    b, g, r = image[513].astype(int).T
    targets = [
        (x + y) // 2
        for x, y in segments((r > 95) & (r > g * 1.65))
        if y - x > 45 and x > 720
    ]
    green = [
        (x + y) // 2
        for x, y in segments((g > 55) & (g > r * 1.1) & (g > b * 1.2))
        if y - x > 48 and x < 720
    ]
    return gold, bars, targets, green


def numeric(image, y, channel):
    exe = shutil.which("tesseract") or "/opt/homebrew/bin/tesseract"
    crop = (
        image[578:604, 1120:1182, 2]
        if y == 578
        else image[y : y + 21, 266:332, channel]
    )
    large = 255 - cv.resize(crop, None, fx=6, fy=6, interpolation=cv.INTER_CUBIC)
    try:
        result = subprocess.run(
            [
                exe,
                "stdin",
                "stdout",
                "--psm",
                "7",
                "-c",
                "tessedit_char_whitelist=0123456789/",
            ],
            input=cv.imencode(".png", large)[1].tobytes(),
            capture_output=True,
            timeout=2,
        )
    except (OSError, subprocess.TimeoutExpired):
        return None
    match = re.fullmatch(rb"(\d{1,3})/(\d{1,3})", result.stdout.strip())
    if match:
        current, maximum = map(int, match.groups())
        if current <= maximum and maximum and (y != 673 or maximum == 200):
            return [current, maximum]
    return None


def icon_matches(image, kind, lines, directory):
    # Compare only against files in the player's own installed game.
    ids = list(
        dict.fromkeys(
            re.findall(r'^combat_skill:\s+\.id "([\w-]+)"', "\n".join(lines), re.M)
        )
    )
    gray = cv.cvtColor(image, cv.COLOR_BGR2GRAY)
    refs = []
    for name, suffix in zip(ids, "one two three four five six seven".split()):
        path = directory / f"{kind}.ability.{suffix}.png"
        if not path.is_file():
            continue
        source = cv.imread(str(path), cv.IMREAD_GRAYSCALE)
        if source is not None:
            refs.append(
                (
                    name,
                    [
                        cv.resize(source, (z, z))[5:-5, 5:-5]
                        for z in (48, 50, 52, 54, 56)
                    ],
                )
            )
    for x in (416, 473, 531, 586):
        slot = gray[566:622, x - 28 : x + 28]
        scores = sorted(
            (
                (
                    max(
                        float(cv.matchTemplate(slot, r, cv.TM_CCOEFF_NORMED).max())
                        for r in refsizes
                    ),
                    name,
                )
                for name, refsizes in refs
            ),
            reverse=True,
        )
        if (
            scores
            and scores[0][0] > 0.78
            and (len(scores) == 1 or scores[0][0] - scores[1][0] > 0.10)
        ):
            yield scores[0][1], round(scores[0][0], 3)
        else:
            yield None, None


def skills(image, actor, units, data):
    kind = actor["class"]
    info = data / "heroes" / kind / (kind + ".info.darkest")
    lines = info.read_text(errors="replace").splitlines() if info.exists() else []
    selected = actor.get("snapshot", {}).get("skills", {})
    icons = list(icon_matches(image, kind, lines, info.parent))
    output = []
    for i, x in enumerate((416, 473, 531, 586)):
        icon = image[572:616, x - 20 : x + 20]
        chroma = np.ptp(icon, axis=2).mean()
        enabled = True if chroma > 7 else False if chroma < 2 else None
        name, score = icons[i]
        marked = bool(image[560:569, x - 8 : x + 8, 1].max() > 130)
        entry = dict(
            slot=i + 1,
            lit=enabled,
            id=name,
            selected=marked,
            match=score,
            candidateRanks=None,
        )
        line = next(
            (
                line_text
                for line_text in lines
                if name
                and line_text.startswith("combat_skill:")
                and f'.id "{name}" ' in line_text
                and f".level {selected.get(name, 0)} " in line_text
            ),
            "",
        )
        target = re.search(r"\.target\s+([@~]*)([1-4]+)\b", line)
        if enabled is False:
            entry["candidateRanks"] = []
        elif enabled and target:
            side = "hero" if "@" in target[1] else "enemy"
            entry.update(
                side=side,
                area="~" in target[1],
                candidateRanks=sorted(
                    u["rank"]
                    for u in units
                    if u["side"] == side
                    and any(str(slot) in target[2] for slot in u["occupied"])
                ),
            )
        elif enabled and re.search(r"\.target\s+\.", line):
            entry.update(side="self", candidateRanks=[actor["rank"]])
        output.append(entry)
    return output


def analyze(image, pid, log, profile, data=DATA, cursor=None):
    phase, positions = log_state(log, pid)
    out = dict(
        log=phase,
        snapshot=None,
        units=[],
        actor=None,
        skills=[],
        highlightedEnemies=[],
        status="unknown",
        issues=[],
    )

    def stop(reason):
        out.update(actor=None, skills=[], units=[], highlightedEnemies=[])
        out["issues"].append(reason)
        return out

    if not phase or phase["phase"] not in PHASES:
        return stop("No current player decision in log")
    if image is None or image.shape[:2] != (810, 1440):
        return stop("Expected a 16:9 game capture")
    gold, bars, targets, green = hud(image)
    # An ally target can hide the gold marker. Require a unique matching hero class below.
    ally_mode = (
        not gold and len(green) == 1 and phase["phase"] == "bs_turn_select_targets"
    )
    if ally_mode:
        gold = green
    if len(gold) != 1 or not bars:
        return stop("No unique turn marker, re-observe after animation or modal")
    try:
        saved, out["snapshot"] = context(
            profile, datetime.fromisoformat(phase["start"]).timestamp()
        )
    except (OSError, KeyError, ValueError, TypeError, subprocess.SubprocessError):
        saved = {}
    if out["snapshot"] and out["snapshot"]["round"] != phase["round"]:
        saved = {}
        out["snapshot"] = None
    if not saved:
        out["issues"].append("No coherent matching turn snapshot")
    for side in ("hero", "enemy"):
        group = sorted(
            [(x, f) for x, f in bars if (x < 720) == (side == "hero")],
            reverse=side == "hero",
        )
        formation = sorted(
            (slots, key)
            for key, slots in positions.items()
            if (data / "heroes" / key[1]).is_dir() == (side == "hero")
        )
        if len(group) != len(formation) or not group:
            out["units"] = []
            return stop("Formation and live bars disagree")
        for (left, filled), (slots, key) in zip(group, formation):
            width = 75 * len(slots)
            if filled > width + 7:
                return stop("Unrecognized bar width")
            x = left + width // 2
            rank = slots[0]
            row = {
                "side": side,
                "rank": rank,
                "occupied": slots,
                "x": x,
                "hpFraction": min(1, round(filled / width, 2)),
                "class": key[1],
            }
            if key in saved:
                row["snapshot"] = saved[key]
            out["units"].append(row)
            if side == "enemy" and any(abs(x - t) < 18 for t in targets):
                out["highlightedEnemies"].append(rank)
    enemies = [u for u in out["units"] if u["side"] == "enemy"]
    # Target outlines describe eligibility. Only the hovered panel gives exact HP.
    hovered = (
        enemies
        if len(enemies) == 1
        else [
            u
            for u in enemies
            if cursor
            and 150 < cursor[1] < 540
            and abs(cursor[0] - u["x"]) < 50 * len(u["occupied"])
        ]
    )
    if len(hovered) == 1:
        enemy = hovered[0]
        enemy_hp = numeric(image, 578, 2)
        if enemy_hp and abs(enemy_hp[0] / enemy_hp[1] - enemy["hpFraction"]) < 0.06:
            enemy["hp"] = enemy_hp
    actors = [
        u for u in out["units"] if u["side"] == "hero" and abs(u["x"] - gold[0]) < 12
    ]
    if len(actors) != 1 or not actors[0]["class"] or len(positions) != len(bars):
        return stop("Formation or actor ambiguous, re-observe")
    hero = actors[0]
    hp = numeric(image, 650, 2)
    stress = numeric(image, 673, 1)
    if hp and abs(hp[0] / hp[1] - hero["hpFraction"]) > 0.07:
        return stop("HP OCR disagrees with live bar")
    out["actor"] = dict(
        rank=hero["rank"], heroClass=hero["class"], hp=hp, stress=stress
    )
    out["skills"] = skills(image, hero, out["units"], data)
    if ally_mode and (
        not any(s["selected"] and s.get("side") == "self" for s in out["skills"])
        or sum(u["class"] == hero["class"] for u in out["units"]) != 1
    ):
        out.update(actor=None, skills=[])
        return stop("Ally selection obscured turn marker")
    if sum(s["id"] is not None for s in out["skills"]) < 2:
        out.update(actor=None, skills=[])
        return stop("HUD does not confirm class")
    if any(s["id"] is None or s["lit"] is None for s in out["skills"]):
        out["issues"].append("Some skills are unclear")
    if hp and "snapshot" in hero and hp[0] != hero["snapshot"]["hp"]:
        out["issues"].append("Actor HP differs from snapshot. Use current HUD.")
    if not hp or not stress:
        out["issues"].append("Incomplete HUD numbers, check image")
    if not any(s["lit"] for s in out["skills"]):
        return stop("No enabled skill detected")
    out["status"] = "partial" if out["issues"] else "observed"
    return out


def main():
    pid = int(sys.argv[1])
    log = DATA / "app.log"
    paths = list(
        (STEAM / "userdata").glob("*/262060/remote/profile_*/persist.raid.json")
    )
    profile = max(paths, key=lambda p: p.stat().st_mtime).parent if paths else None
    if not log.is_file():
        print(
            json.dumps(
                {
                    "status": "unknown",
                    "actor": None,
                    "issues": ["Game log missing. Check DD1_MAC_DATA."],
                }
            )
        )
        return
    before = log.stat().st_mtime_ns
    frame = cv.imdecode(
        np.frombuffer(sys.stdin.buffer.read(), np.uint8), cv.IMREAD_COLOR
    )
    cursor = (
        tuple(map(int, sys.argv[3].split(",")))
        if len(sys.argv) > 3 and sys.argv[3]
        else None
    )
    state = analyze(frame, pid, log.read_text(errors="replace"), profile, cursor=cursor)
    if before != log.stat().st_mtime_ns or before // 1000000 > int(sys.argv[2]):
        state = {
            "status": "unknown",
            "actor": None,
            "issues": ["Log changed during analysis. Observe again."],
        }
    print(json.dumps(state, allow_nan=False))


if __name__ == "__main__":
    main()
