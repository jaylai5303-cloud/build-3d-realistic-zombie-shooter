#!/usr/bin/env python3
"""Download, validate and import Checkpoint 14 assets from the pinned manifest.

The manifest is a source lock: every external file has a real SHA-256, byte
size, author, licence and output size budget. `--validate` checks that lock and
can also check materialised files with --check-files. `--download` verifies
sources into assets/.cache/sources, `--import` turns them into runtime files
and `--all` runs the full pipeline.

Blender is only needed for model entries. The same file runs inside Blender as
the hidden `blender-worker` command; there it imports bpy and performs the FBX
to GLB conversion or builds procedural props.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path
from typing import Any, Iterable, Sequence

SCHEMA_VERSION = 1
ALLOWED_TYPES = ("model", "texture", "audio", "font")
ALLOWED_LICENSES = ("CC0-1.0", "OFL-1.1")
SHA256_RE = re.compile(r"^[0-9a-f]{64}$")
RUNTIME_DIRS = ("models", "textures", "audio", "font", "fonts")
GLB_MAGIC = b"glTF"
USER_AGENT = "Checkpoint14-AssetImporter/1.0"
CHUNK_SIZE = 1024 * 1024


class AssetError(RuntimeError):
    """A user-facing pipeline failure."""


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(CHUNK_SIZE), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_manifest(path: Path) -> dict[str, Any]:
    try:
        raw = path.read_text(encoding="utf-8")
    except OSError as exc:
        raise AssetError(f"Cannot read manifest {path}: {exc}") from exc
    try:
        manifest = json.loads(raw)
    except json.JSONDecodeError as exc:
        raise AssetError(f"Manifest {path} is not valid JSON: {exc}") from exc
    if not isinstance(manifest, dict):
        raise AssetError(f"Manifest {path} must contain a JSON object")
    return manifest


def _require_int(entry: dict[str, Any], key: str, prefix: str, errors: list[str], minimum: int = 1) -> None:
    value = entry.get(key)
    if isinstance(value, bool) or not isinstance(value, int) or value < minimum:
        errors.append(f"{prefix}: {key} must be an integer >= {minimum}")


def _is_asset_path(value: Any) -> bool:
    if not isinstance(value, str) or not value.startswith("assets/"):
        return False
    candidate = Path(value)
    return not candidate.is_absolute() and ".." not in candidate.parts and len(candidate.parts) >= 2


def _credits_cover(entry: dict[str, Any], credits: str) -> bool:
    author = str(entry.get("author", "")).strip()
    if not author:
        return False
    for part in author.split(","):
        name = re.sub(r"\([^)]*\)", "", part).strip()
        if name and name.casefold() not in credits.casefold():
            return False
    return True


def _expected_paths(entry: dict[str, Any]) -> list[tuple[str, int]]:
    exports = entry.get("exports")
    if isinstance(exports, list) and exports:
        return [(item["path"], int(item["size_budget_bytes"])) for item in exports]
    return [(entry["local_path"], int(entry["size_budget_bytes"]))]


def validate_manifest(
    manifest: dict[str, Any],
    root: Path | None = None,
    check_files: bool = False,
    only: Iterable[str] | None = None,
) -> list[str]:
    """Return a list of validation errors; an empty list means the manifest is sound."""
    errors: list[str] = []
    only_set = set(only) if only else None
    if manifest.get("schema_version") != SCHEMA_VERSION:
        errors.append(f"schema_version must be {SCHEMA_VERSION}")

    budgets = manifest.get("budgets")
    if not isinstance(budgets, dict):
        errors.append("budgets must be an object")
        budgets = {}
    total_budget = budgets.get("total_bytes")
    if isinstance(total_budget, bool) or not isinstance(total_budget, int) or total_budget <= 0:
        errors.append("budgets.total_bytes must be a positive integer")
        total_budget = 0
    by_type = budgets.get("by_type_bytes")
    if not isinstance(by_type, dict):
        errors.append("budgets.by_type_bytes must be an object")
        by_type = {}
    for kind in ALLOWED_TYPES:
        value = by_type.get(kind)
        if isinstance(value, bool) or not isinstance(value, int) or value <= 0:
            errors.append(f"budgets.by_type_bytes.{kind} must be a positive integer")

    assets = manifest.get("assets")
    procedural = manifest.get("procedural_assets", [])
    if not isinstance(assets, list) or not assets:
        errors.append("assets must be a non-empty list")
        assets = []
    if not isinstance(procedural, list):
        errors.append("procedural_assets must be a list")
        procedural = []

    credits_text = ""
    if root is not None:
        credits_rel = manifest.get("credits_file", "assets/CREDITS.md")
        credits_path = root / credits_rel
        if not credits_path.is_file():
            errors.append(f"credits file is missing: {credits_rel}")
        else:
            credits_text = credits_path.read_text(encoding="utf-8", errors="replace")

    seen_ids: set[str] = set()
    expected_files: set[str] = set()
    budget_by_type = {kind: 0 for kind in ALLOWED_TYPES}
    budget_total = 0

    for index, entry in enumerate(assets):
        prefix = f"assets[{index}]"
        if not isinstance(entry, dict):
            errors.append(f"{prefix}: must be an object")
            continue
        entry_id = entry.get("id")
        prefix = f"asset {entry_id!r}" if entry_id else prefix
        if not isinstance(entry_id, str) or not re.fullmatch(r"[a-z0-9][a-z0-9_]*", entry_id):
            errors.append(f"{prefix}: id must be a lowercase slug")
        elif entry_id in seen_ids:
            errors.append(f"{prefix}: duplicate id")
        else:
            seen_ids.add(entry_id)

        kind = entry.get("type")
        if kind not in ALLOWED_TYPES:
            errors.append(f"{prefix}: type must be one of {', '.join(ALLOWED_TYPES)}")
        license_name = entry.get("license")
        if license_name not in ALLOWED_LICENSES:
            errors.append(f"{prefix}: unsupported licence {license_name!r}")
        for key in ("title", "author", "source_page", "pipeline"):
            if not isinstance(entry.get(key), str) or not entry[key].strip():
                errors.append(f"{prefix}: {key} must be a non-empty string")
        url = entry.get("source_url")
        if not isinstance(url, str) or not url.startswith("https://"):
            errors.append(f"{prefix}: source_url must be an https URL")
        digest = entry.get("sha256")
        if not isinstance(digest, str) or not SHA256_RE.fullmatch(digest):
            errors.append(f"{prefix}: sha256 must be 64 lowercase hex characters")
        _require_int(entry, "source_size_bytes", prefix, errors)
        _require_int(entry, "size_budget_bytes", prefix, errors)
        for key in ("local_path", "credit", "notes", "members"):
            if key in entry and key != "members" and not isinstance(entry[key], str):
                errors.append(f"{prefix}: {key} must be a string")
        if entry.get("generated"):
            errors.append(f"{prefix}: generated entries belong in procedural_assets")
        local_path = entry.get("local_path")
        if not _is_asset_path(local_path):
            errors.append(f"{prefix}: local_path must be a relative path under assets/")

        exports = entry.get("exports")
        if exports is not None:
            if not isinstance(exports, list) or not exports:
                errors.append(f"{prefix}: exports must be a non-empty list")
            else:
                export_budget = 0
                for export_index, export in enumerate(exports):
                    ep = f"{prefix}.exports[{export_index}]"
                    if not isinstance(export, dict):
                        errors.append(f"{ep}: must be an object")
                        continue
                    if not isinstance(export.get("member"), str) or not export["member"].strip():
                        errors.append(f"{ep}: member must be a non-empty string")
                    if not _is_asset_path(export.get("path")):
                        errors.append(f"{ep}: path must be under assets/")
                    else:
                        expected_files.add(export["path"])
                    value = export.get("size_budget_bytes")
                    if isinstance(value, bool) or not isinstance(value, int) or value <= 0:
                        errors.append(f"{ep}: size_budget_bytes must be a positive integer")
                    else:
                        export_budget += value
                if isinstance(entry.get("size_budget_bytes"), int) and export_budget > entry["size_budget_bytes"]:
                    errors.append(f"{prefix}: export budgets exceed the entry budget")
        elif _is_asset_path(local_path):
            expected_files.add(local_path)

        if root is not None and credits_text and not _credits_cover(entry, credits_text):
            errors.append(f"{prefix}: author is not credited in CREDITS.md")

        if isinstance(entry.get("size_budget_bytes"), int) and not isinstance(entry.get("size_budget_bytes"), bool):
            budget_total += entry["size_budget_bytes"]
            if kind in budget_by_type:
                budget_by_type[kind] += entry["size_budget_bytes"]

        if root is not None and check_files:
            _check_entry_files(entry, root, prefix, errors)

    for index, entry in enumerate(procedural):
        prefix = f"procedural_assets[{index}]"
        if not isinstance(entry, dict):
            errors.append(f"{prefix}: must be an object")
            continue
        entry_id = entry.get("id")
        prefix = f"procedural asset {entry_id!r}" if entry_id else prefix
        if not isinstance(entry_id, str) or not re.fullmatch(r"[a-z0-9][a-z0-9_]*", entry_id):
            errors.append(f"{prefix}: id must be a lowercase slug")
        elif entry_id in seen_ids:
            errors.append(f"{prefix}: duplicate id")
        else:
            seen_ids.add(entry_id)
        if entry.get("generated") is not True:
            errors.append(f"{prefix}: generated must be true")
        if entry.get("source_url") is not None:
            errors.append(f"{prefix}: source_url must be null for a generated asset")
        if not isinstance(entry.get("recipe"), str) or not entry["recipe"].strip():
            errors.append(f"{prefix}: recipe must be a non-empty string")
        if "sha256" in entry and entry["sha256"] is not None:
            errors.append(f"{prefix}: generated entries must not claim a source sha256")
        kind = entry.get("type")
        if kind not in ALLOWED_TYPES:
            errors.append(f"{prefix}: type must be one of {', '.join(ALLOWED_TYPES)}")
        if entry.get("license") not in ALLOWED_LICENSES:
            errors.append(f"{prefix}: unsupported licence {entry.get('license')!r}")
        for key in ("title", "author", "pipeline", "source_page"):
            if not isinstance(entry.get(key), str) or not entry[key].strip():
                errors.append(f"{prefix}: {key} must be a non-empty string")
        if not _is_asset_path(entry.get("local_path")):
            errors.append(f"{prefix}: local_path must be relative and under assets/")
        else:
            expected_files.add(entry["local_path"])
        _require_int(entry, "size_budget_bytes", prefix, errors)
        if root is not None and credits_text and not _credits_cover(entry, credits_text):
            errors.append(f"{prefix}: author is not credited in CREDITS.md")

        if isinstance(entry.get("size_budget_bytes"), int) and not isinstance(entry.get("size_budget_bytes"), bool):
            budget_total += entry["size_budget_bytes"]
            if kind in budget_by_type:
                budget_by_type[kind] += entry["size_budget_bytes"]

        if root is not None and check_files:
            _check_entry_files(entry, root, prefix, errors)

    if total_budget and budget_total > total_budget:
        errors.append(f"asset budgets total {budget_total} bytes, above total_bytes {total_budget}")
    web_total = budgets.get("web_total_bytes")
    if isinstance(web_total, int) and not isinstance(web_total, bool) and budget_total > web_total:
        errors.append(f"asset budgets total {budget_total} bytes, above web_total_bytes {web_total}")
    for kind, value in budget_by_type.items():
        limit = by_type.get(kind)
        if isinstance(limit, int) and not isinstance(limit, bool) and value > limit:
            errors.append(f"{kind} budgets total {value} bytes, above by_type_bytes.{kind} {limit}")

    if root is not None and check_files:
        _check_orphans(root, expected_files, errors)

    return errors


def _check_entry_files(entry: dict[str, Any], root: Path, prefix: str, errors: list[str]) -> None:
    exports = entry.get("exports")
    if isinstance(exports, list) and exports:
        total_size = 0
        for export in exports:
            if not isinstance(export, dict):
                continue
            rel = export.get("path")
            budget = export.get("size_budget_bytes")
            if not _is_asset_path(rel):
                continue
            target = root / rel
            if not target.is_file():
                errors.append(f"{prefix}: missing output {rel} (run --import)")
                continue
            size = target.stat().st_size
            total_size += size
            if isinstance(budget, int) and not isinstance(budget, bool) and size > budget:
                errors.append(f"{prefix}: {rel} is {size} bytes, above budget {budget}")
        entry_budget = entry.get("size_budget_bytes")
        if isinstance(entry_budget, int) and total_size > entry_budget:
            errors.append(f"{prefix}: exports total {total_size} bytes, above budget {entry_budget}")
        return

    rel = entry.get("local_path")
    if not _is_asset_path(rel):
        return
    target = root / rel
    if not target.is_file():
        errors.append(f"{prefix}: missing output {rel} (run --import)")
        return
    size = target.stat().st_size
    budget = entry.get("size_budget_bytes")
    if isinstance(budget, int) and not isinstance(budget, bool) and size > budget:
        errors.append(f"{prefix}: {rel} is {size} bytes, above budget {budget}")
    output_sha = entry.get("output_sha256")
    if isinstance(output_sha, str) and output_sha:
        actual = sha256_file(target)
        if actual != output_sha:
            errors.append(f"{prefix}: output SHA-256 mismatch for {rel}")
    if str(rel).endswith(".glb"):
        with target.open("rb") as handle:
            if handle.read(4) != GLB_MAGIC:
                errors.append(f"{prefix}: {rel} is not a binary glTF file")


def _check_orphans(root: Path, expected: set[str], errors: list[str]) -> None:
    assets_root = root / "assets"
    for directory in RUNTIME_DIRS:
        base = assets_root / directory
        if not base.exists():
            continue
        for path in sorted(base.rglob("*")):
            if path.is_file():
                rel = path.relative_to(root).as_posix()
                if rel not in expected:
                    errors.append(f"unlisted file under assets/: {rel}")


def _sanitize_filename(url: str) -> str:
    name = os.path.basename(urllib.parse.unquote(urllib.parse.urlparse(url).path))
    name = re.sub(r"[^A-Za-z0-9._-]+", "_", name).strip("._")
    return name or "asset.bin"


def _cache_path(cache_dir: Path, entry: dict[str, Any]) -> Path:
    return cache_dir / _sanitize_filename(entry["source_url"])


def _cache_candidates(cache_dir: Path, entry: dict[str, Any]) -> list[Path]:
    parsed = urllib.parse.urlparse(entry["source_url"])
    raw_path = parsed.path
    base = _sanitize_filename(entry["source_url"])
    raw = os.path.basename(urllib.parse.unquote(raw_path)) or base
    encoded = os.path.basename(raw_path) or base
    sha = entry["sha256"]
    candidates = [
        cache_dir / base,
        cache_dir / raw,
        cache_dir / encoded,
        cache_dir / f"{sha[:16]}_{base}",
        cache_dir / f"{sha[:16]}_{raw}",
        cache_dir / f"{sha}_{base}",
        cache_dir / sha,
        cache_dir / str(entry.get("id", "")) / base,
        cache_dir / str(entry.get("id", "")) / raw,
    ]
    return list(dict.fromkeys(candidates))


def _find_cached_source(cache_dir: Path, entry: dict[str, Any]) -> Path | None:
    for candidate in _cache_candidates(cache_dir, entry):
        if _verify_source(candidate, entry):
            return candidate
    return None


def _verify_source(path: Path, entry: dict[str, Any]) -> bool:
    if not path.is_file():
        return False
    if path.stat().st_size != entry["source_size_bytes"]:
        return False
    return sha256_file(path) == entry["sha256"]


def _copy_source_to_part(source: Path, part: Path, entry: dict[str, Any]) -> None:
    with source.open("rb") as reader, part.open("wb") as handle:
        written = 0
        while True:
            chunk = reader.read(CHUNK_SIZE)
            if not chunk:
                break
            written += len(chunk)
            if written > entry["source_size_bytes"]:
                raise AssetError(
                    f"{entry['id']}: source exceeds pinned size {entry['source_size_bytes']}"
                )
            handle.write(chunk)


def _download_one(entry: dict[str, Any], dest: Path, offline: bool) -> str:
    if _verify_source(dest, entry):
        return "cached"
    dest.parent.mkdir(parents=True, exist_ok=True)
    if offline:
        raise AssetError(f"{entry['id']}: source is not cached and --offline was given")
    part = dest.with_name(dest.name + ".part")
    url = entry["source_url"]
    parsed = urllib.parse.urlparse(url)
    try:
        if parsed.scheme in ("", "file"):
            local = Path(urllib.parse.unquote(parsed.path)) if parsed.scheme == "file" else Path(url)
            if not local.is_file():
                raise AssetError(f"{entry['id']}: local source not found: {local}")
            _copy_source_to_part(local, part, entry)
        else:
            request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(request, timeout=120) as response, part.open("wb") as handle:
                status = getattr(response, "status", 200)
                if status not in (None, 200):
                    raise AssetError(f"{entry['id']}: HTTP {status} for {url}")
                written = 0
                while True:
                    chunk = response.read(CHUNK_SIZE)
                    if not chunk:
                        break
                    written += len(chunk)
                    if written > entry["source_size_bytes"]:
                        raise AssetError(
                            f"{entry['id']}: download exceeds pinned size {entry['source_size_bytes']}"
                        )
                    handle.write(chunk)
    except (urllib.error.URLError, TimeoutError, OSError) as exc:
        part.unlink(missing_ok=True)
        raise AssetError(f"{entry['id']}: download failed: {exc}") from exc
    except Exception:
        part.unlink(missing_ok=True)
        raise

    size = part.stat().st_size
    digest = sha256_file(part)
    if size != entry["source_size_bytes"] or digest != entry["sha256"]:
        part.unlink(missing_ok=True)
        raise AssetError(
            f"{entry['id']}: checksum or size mismatch for {entry['source_url']} "
            f"(got {size} bytes, sha256 {digest})"
        )
    part.replace(dest)
    return "downloaded"


def download_assets(
    manifest: dict[str, Any],
    cache_dir: Path,
    offline: bool = False,
    only: Iterable[str] | None = None,
) -> list[dict[str, str]]:
    only_set = set(only or [])
    results: list[dict[str, str]] = []
    for entry in manifest["assets"]:
        if only_set and entry["id"] not in only_set:
            continue
        existing = _find_cached_source(cache_dir, entry)
        if existing is not None:
            results.append({"id": entry["id"], "status": "cached", "cache": str(existing)})
            continue
        dest = _cache_path(cache_dir, entry)
        status = _download_one(entry, dest, offline)
        results.append({"id": entry["id"], "status": status, "cache": str(dest)})
    return results


def _extract_7z(archive: Path, members: Sequence[str], dest: Path) -> None:
    dest.mkdir(parents=True, exist_ok=True)
    try:
        import py7zr  # type: ignore
    except ImportError:
        py7zr = None
    if py7zr is not None:
        with py7zr.SevenZipFile(archive) as handle:
            handle.extract(path=dest, targets=list(members))
        return
    seven_zip = shutil.which("7z") or shutil.which("7za")
    if not seven_zip:
        raise AssetError("extracting .7z needs the py7zr module or a 7z executable")
    command = [seven_zip, "x", "-y", f"-o{dest}", str(archive), *members]
    completed = subprocess.run(command, capture_output=True, text=True)
    if completed.returncode != 0:
        raise AssetError(f"7z failed: {completed.stderr.strip() or completed.stdout.strip()}")


def _copy_file(src: Path, dest: Path) -> None:
    dest.parent.mkdir(parents=True, exist_ok=True)
    temp = dest.with_name(dest.name + ".part")
    shutil.copyfile(src, temp)
    temp.replace(dest)


def _run_blender(blender: str, payload: dict[str, Any], timeout: int = 900) -> None:
    executable = shutil.which(blender) or (blender if Path(blender).is_file() else None)
    if not executable:
        raise AssetError(
            f"Blender executable {blender!r} was not found; install Blender 4.2+ or pass --blender PATH"
        )
    with tempfile.TemporaryDirectory(prefix="cp14-blender-") as temp_dir:
        payload_path = Path(temp_dir) / "payload.json"
        payload_path.write_text(json.dumps(payload), encoding="utf-8")
        command = [
            executable,
            "--background",
            "--factory-startup",
            "--python-exit-code",
            "1",
            "--python",
            str(Path(__file__).resolve()),
            "--",
            "blender-worker",
            str(payload_path),
        ]
        try:
            completed = subprocess.run(command, capture_output=True, text=True, timeout=timeout)
        except subprocess.TimeoutExpired as exc:
            raise AssetError(f"Blender timed out after {timeout}s for {payload.get('mode')}") from exc
        if completed.returncode != 0:
            tail = "\n".join((completed.stderr or completed.stdout or "").strip().splitlines()[-12:])
            raise AssetError(f"Blender failed for {payload.get('mode')}:\n{tail}")


def _zombie_payload(entry: dict[str, Any], work_dir: Path, output: Path) -> dict[str, Any]:
    members = entry["members"]
    clip_members = list(members.get("clips", {}).values())
    textures = list(members.get("textures", []))
    return {
        "mode": "zombie",
        "input_dir": str(work_dir),
        "output": str(output),
        "base": members["base"],
        "clips": members["clips"],
        "textures": textures,
        "members": [members["base"], *clip_members, *textures],
    }


def _materialize_entry(
    entry: dict[str, Any],
    root: Path,
    cache_dir: Path,
    blender: str,
    export_relative: bool,
) -> dict[str, Any]:
    pipeline = entry.get("pipeline")
    if pipeline == "copy_verified":
        source = _find_cached_source(cache_dir, entry)
        if source is None:
            raise AssetError(f"{entry['id']}: source missing from cache; run --download first")
        dest = root / entry["local_path"]
        _copy_file(source, dest)
        return {"id": entry["id"], "output": entry["local_path"], "size_bytes": dest.stat().st_size}

    if pipeline == "extract_zip_members":
        source = _find_cached_source(cache_dir, entry)
        if source is None:
            raise AssetError(f"{entry['id']}: source missing from cache; run --download first")
        with zipfile.ZipFile(source) as archive:
            names = set(archive.namelist())
            for export in entry["exports"]:
                member = export["member"]
                if member not in names:
                    raise AssetError(f"{entry['id']}: archive has no member {member!r}")
                dest = root / export["path"]
                dest.parent.mkdir(parents=True, exist_ok=True)
                with archive.open(member) as reader, dest.open("wb") as writer:
                    shutil.copyfileobj(reader, writer)
        return {"id": entry["id"], "output": entry["local_path"], "size_bytes": None}

    if pipeline == "blender_fbx_to_glb":
        source = _find_cached_source(cache_dir, entry)
        if source is None:
            raise AssetError(f"{entry['id']}: source missing from cache; run --download first")
        output = root / entry["local_path"]
        output.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(prefix="cp14-zombie-") as temp_dir:
            work_dir = Path(temp_dir)
            members = entry["members"]
            selected = [members["base"], *members["clips"].values(), *members["textures"]]
            _extract_7z(source, selected, work_dir)
            payload = _zombie_payload(entry, work_dir, output)
            _run_blender(blender, payload)
        if not output.is_file() or output.stat().st_size == 0:
            raise AssetError(f"{entry['id']}: Blender did not write {output}")
        return {"id": entry["id"], "output": entry["local_path"], "size_bytes": output.stat().st_size}

    if pipeline == "blender_procedural_glb":
        output = root / entry["local_path"]
        output.parent.mkdir(parents=True, exist_ok=True)
        recipe = entry.get("recipe")
        mode = entry.get("blender_recipe")
        if mode not in {"shotgun_viewmodel", "fuel_pump"}:
            raise AssetError(f"{entry['id']}: unknown procedural recipe {recipe!r}")
        _run_blender(blender, {"mode": mode, "output": str(output), "recipe": recipe})
        if not output.is_file() or output.stat().st_size == 0:
            raise AssetError(f"{entry['id']}: Blender did not write {output}")
        return {"id": entry["id"], "output": entry["local_path"], "size_bytes": output.stat().st_size}

    raise AssetError(f"{entry['id']}: unknown pipeline {pipeline!r}")


def import_assets(
    manifest: dict[str, Any],
    manifest_path: Path,
    root: Path,
    cache_dir: Path,
    blender: str,
    only: Iterable[str] | None = None,
) -> list[dict[str, Any]]:
    only_set = set(only or [])
    results: list[dict[str, Any]] = []
    changed = False

    for entry in manifest["assets"]:
        if only_set and entry["id"] not in only_set:
            continue
        result = _materialize_entry(entry, root, cache_dir, blender, export_relative=True)
        results.append(result)
        changed = True

    for entry in manifest.get("procedural_assets", []):
        if only_set and entry["id"] not in only_set:
            continue
        result = _materialize_entry(entry, root, cache_dir, blender, export_relative=True)
        results.append(result)
        changed = True

    if changed:
        for entry in [*manifest["assets"], *manifest.get("procedural_assets", [])]:
            target = root / entry["local_path"]
            if target.is_file():
                entry["output_sha256"] = sha256_file(target)
                entry["output_size_bytes"] = target.stat().st_size
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    return results


def _find_only_errors(manifest: dict[str, Any], only: Sequence[str]) -> list[str]:
    if not only:
        return []
    known = {entry["id"] for entry in manifest["assets"]}
    known.update(entry["id"] for entry in manifest.get("procedural_assets", []))
    return [f"unknown asset id in --only: {value}" for value in only if value not in known]


def _print_summary(manifest: dict[str, Any]) -> str:
    assets = manifest["assets"]
    procedural = manifest.get("procedural_assets", [])
    pinned = sum(1 for entry in assets if entry.get("sha256"))
    total = sum(
        int(entry.get("size_budget_bytes", 0)) for entry in [*assets, *procedural]
    )
    limit = int(manifest["budgets"]["total_bytes"])
    return (
        f"Manifest OK: {pinned} pinned sources, {len(procedural)} procedural; "
        f"runtime budget {total / (1024 * 1024):.1f} MiB / {limit / (1024 * 1024):.1f} MiB"
    )


def _default_paths(args: argparse.Namespace) -> tuple[Path, Path, Path]:
    root = args.root.resolve()
    manifest_path = args.manifest.resolve() if args.manifest else root / "assets" / "manifest.json"
    cache_dir = args.cache_dir.resolve() if args.cache_dir else root / "assets" / ".cache" / "sources"
    return root, manifest_path, cache_dir


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="import_assets.py",
        description="Validate, download and import the pinned Checkpoint 14 asset set.",
    )
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parent.parent)
    parser.add_argument("--manifest", type=Path, help="manifest path (default: assets/manifest.json)")
    parser.add_argument("--cache-dir", type=Path, help="source cache (default: assets/.cache/sources)")
    parser.add_argument("--blender", default=os.environ.get("BLENDER", "blender"), help="Blender 4.2+ executable")
    parser.add_argument("--offline", action="store_true", help="never access the network; use only cached sources")
    parser.add_argument("--only", action="append", default=[], metavar="ID", help="limit work to one asset id (repeatable)")
    parser.add_argument("--json", action="store_true", help="print machine-readable JSON")
    parser.add_argument("--check-files", action="store_true", help="also verify materialised outputs and budgets")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--validate", action="store_true", help="validate the manifest (default)")
    mode.add_argument("--download", action="store_true", help="download and verify pinned sources")
    mode.add_argument("--import", dest="do_import", action="store_true", help="build runtime outputs from cached sources")
    mode.add_argument("--all", dest="do_all", action="store_true", help="validate, download, import and verify files")
    mode.add_argument("--list", action="store_true", help="list assets in the manifest")
    parser.add_argument("--version", action="version", version="checkpoint14-assets 1.0")
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    root, manifest_path, cache_dir = _default_paths(args)
    mode = "all" if args.do_all else "download" if args.download else "import" if args.do_import else "list" if args.list else "validate"

    def emit(payload: dict[str, Any], human: str) -> None:
        if args.json:
            print(json.dumps(payload, indent=2, sort_keys=True))
        else:
            print(human)

    try:
        manifest = load_manifest(manifest_path)
        only_errors = _find_only_errors(manifest, args.only)
        if only_errors:
            raise AssetError("; ".join(only_errors))

        if mode == "list":
            rows = []
            for entry in [*manifest.get("assets", []), *manifest.get("procedural_assets", [])]:
                rows.append(
                    {
                        "id": entry["id"],
                        "type": entry["type"],
                        "license": entry["license"],
                        "local_path": entry["local_path"],
                        "generated": bool(entry.get("generated")),
                    }
                )
            human = "\n".join(f"{row['type']:7} {row['id']:32} {row['license']:8} {row['local_path']}" for row in rows)
            emit({"ok": True, "command": "list", "assets": rows}, human)
            return 0

        if mode in {"validate", "all"}:
            check_files = bool(args.check_files) and mode == "validate"
            errors = validate_manifest(manifest, root=root, check_files=check_files)
            if errors:
                for error in errors:
                    print(f"error: {error}", file=sys.stderr)
                emit({"ok": False, "command": mode, "errors": errors}, f"Manifest validation failed ({len(errors)} errors)")
                return 1
            if mode == "validate":
                payload = {
                    "ok": True,
                    "command": "validate",
                    "check_files": check_files,
                    "assets": len(manifest["assets"]),
                    "procedural_assets": len(manifest.get("procedural_assets", [])),
                    "errors": [],
                }
                emit(payload, _print_summary(manifest))
                return 0

        if mode in {"download", "all"}:
            results = download_assets(manifest, cache_dir, offline=args.offline, only=args.only)
            if not args.json:
                for result in results:
                    print(f"{result['status']:10} {result['id']}")

        if mode in {"import", "all"}:
            results = import_assets(
                manifest,
                manifest_path=manifest_path,
                root=root,
                cache_dir=cache_dir,
                blender=args.blender,
                only=args.only,
            )
            if not args.json:
                for result in results:
                    size = f"{result['size_bytes']} bytes" if result.get("size_bytes") is not None else "extracted"
                    print(f"imported   {result['id']} -> {result['output']} ({size})")

        if mode == "all":
            manifest = load_manifest(manifest_path)
            errors = validate_manifest(manifest, root=root, check_files=True)
            if errors:
                for error in errors:
                    print(f"error: {error}", file=sys.stderr)
                emit({"ok": False, "command": "all", "errors": errors}, f"Import finished with {len(errors)} validation errors")
                return 1
            payload = {
                "ok": True,
                "command": "all",
                "assets": len(manifest["assets"]),
                "procedural_assets": len(manifest.get("procedural_assets", [])),
                "errors": [],
            }
            emit(payload, _print_summary(manifest))
            return 0

        if mode == "download":
            payload = {"ok": True, "command": "download", "results": results}
            emit(payload, f"Verified {len(results)} source(s) in {cache_dir}")
            return 0

        payload = {"ok": True, "command": "import", "results": results}
        emit(payload, f"Imported {len(results)} asset(s) into {root / 'assets'}")
        return 0
    except AssetError as exc:
        if args.json:
            print(json.dumps({"ok": False, "command": mode, "error": str(exc)}, indent=2))
        else:
            print(f"error: {exc}", file=sys.stderr)
        return 1


# ---------------------------------------------------------------------------
# Blender worker (runs only inside Blender, after the `--` separator)
# ---------------------------------------------------------------------------


def _blender_worker_requested(argv: Sequence[str]) -> bool:
    args = list(argv)
    if "--" in args:
        args = args[args.index("--") + 1 :]
    return bool(args and args[0] == "blender-worker")


def _clear_scene(bpy: Any) -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)


def _import_fbx(bpy: Any, path: Path) -> list[Any]:
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(path), automatic_bone_orientation=True)
    return sorted(set(bpy.data.objects) - before, key=lambda item: item.name)


def _remove_objects(bpy: Any, objects: Iterable[Any]) -> None:
    for obj in list(objects):
        try:
            bpy.data.objects.remove(obj, do_unlink=True)
        except ReferenceError:
            pass


def _supported_kwargs(bpy: Any, operator: Any, kwargs: dict[str, Any]) -> dict[str, Any]:
    try:
        names = set(operator.get_rna_type().properties.keys())
    except Exception:
        return kwargs
    allowed = {key: value for key, value in kwargs.items() if key in names}
    allowed["filepath"] = kwargs["filepath"]
    return allowed


def _blender_build_zombie(bpy: Any, payload: dict[str, Any]) -> None:
    input_dir = Path(payload["input_dir"])
    output = Path(payload["output"])
    _clear_scene(bpy)

    base_path = input_dir / payload["base"]
    if not base_path.is_file():
        raise AssetError(f"zombie base rig missing: {base_path}")
    base_objects = _import_fbx(bpy, base_path)
    armatures = [obj for obj in base_objects if obj.type == "ARMATURE"]
    if not armatures:
        raise AssetError("zombie base FBX has no armature")
    base_armature = armatures[0]
    base_armature.animation_data_create()

    for clip_name, member in payload["clips"].items():
        clip_path = input_dir / member
        if not clip_path.is_file():
            print(f"warning: clip {clip_name!r} missing member {member}", file=sys.stderr)
            continue
        before_actions = set(bpy.data.actions)
        before_objects = set(bpy.data.objects)
        imported = _import_fbx(bpy, clip_path)
        new_actions = [action for action in bpy.data.actions if action not in before_actions]
        clip_action = None
        for obj in imported:
            data = getattr(obj, "animation_data", None)
            if data and data.action in new_actions:
                clip_action = data.action
                break
        if clip_action is None and new_actions:
            clip_action = new_actions[0]
        if clip_action is None:
            print(f"warning: clip {clip_name!r} produced no action", file=sys.stderr)
            _remove_objects(bpy, set(bpy.data.objects) - before_objects)
            continue

        track = base_armature.animation_data.nla_tracks.new()
        track.name = clip_name
        start = int(round(clip_action.frame_range[0]))
        strip = track.strips.new(clip_name, start, clip_action)
        strip.name = clip_name
        strip.action_frame_start = clip_action.frame_range[0]
        strip.action_frame_end = clip_action.frame_range[1]
        base_armature.animation_data.action = None
        _remove_objects(bpy, set(bpy.data.objects) - before_objects)
        print(f"clip {clip_name}: {clip_action.name} ({strip.action_frame_end - strip.action_frame_start:.0f} frames)")

    # Keep the runtime GLB inside budget: cap texture size and encode as JPEG.
    for image in bpy.data.images:
        width, height = image.size[0], image.size[1]
        if width > 1024 or height > 1024:
            longest = max(width, height)
            scale = 1024.0 / float(longest)
            image.scale(max(1, int(width * scale)), max(1, int(height * scale)))

    bpy.ops.object.select_all(action="DESELECT")
    for obj in base_objects:
        if obj.name in bpy.data.objects:
            obj.select_set(True)
    bpy.context.view_layer.objects.active = base_armature
    base_armature.animation_data.action = None
    bpy.context.scene.frame_set(0)

    output.parent.mkdir(parents=True, exist_ok=True)
    kwargs = {
        "filepath": str(output),
        "export_format": "GLB",
        "use_selection": True,
        "export_animations": True,
        "export_animation_mode": "NLA_TRACKS",
        "export_nla_strips": True,
        "export_anim_single_armature": True,
        "export_reset_pose_bones": True,
        "export_optimize_animation_size": True,
        "export_optimize_animation_keep_anim_armature": False,
        "export_skins": True,
        "export_all_influences": False,
        "export_apply": False,
        "export_yup": True,
        "export_texcoords": True,
        "export_normals": True,
        "export_materials": "EXPORT",
        "export_image_format": "JPEG",
        "export_image_quality": 78,
        "export_cameras": False,
        "export_lights": False,
    }
    operator = bpy.ops.export_scene.gltf
    bpy.ops.export_scene.gltf(**_supported_kwargs(bpy, operator, kwargs))


def _make_material(bpy: Any, name: str, color: tuple[float, float, float], metallic: float, roughness: float) -> Any:
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    shader = material.node_tree.nodes.get("Principled BSDF")
    if shader is not None:
        shader.inputs["Base Color"].default_value = (*color, 1.0)
        shader.inputs["Metallic"].default_value = metallic
        shader.inputs["Roughness"].default_value = roughness
    return material


def _add_box(bpy: Any, name: str, location: tuple[float, float, float], scale: tuple[float, float, float],
             material: Any, bevel: float = 0.0) -> Any:
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=location)
    obj = bpy.context.object
    obj.name = name
    obj.dimensions = scale
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel > 0.0:
        modifier = obj.modifiers.new("Bevel", "BEVEL")
        modifier.width = bevel
        modifier.segments = 2
    obj.data.materials.append(material)
    return obj


def _add_cylinder(bpy: Any, name: str, location: tuple[float, float, float], radius: float, depth: float,
                  rotation: tuple[float, float, float], material: Any) -> Any:
    bpy.ops.mesh.primitive_cylinder_add(vertices=16, radius=radius, depth=depth, location=location, rotation=rotation)
    obj = bpy.context.object
    obj.name = name
    obj.data.materials.append(material)
    return obj


def _join_and_export(bpy: Any, objects: list[Any], name: str, output: Path) -> None:
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    joined = bpy.context.object
    joined.name = name
    output.parent.mkdir(parents=True, exist_ok=True)
    kwargs = {
        "filepath": str(output),
        "export_format": "GLB",
        "use_selection": False,
        "export_animations": False,
        "export_apply": True,
        "export_yup": True,
        "export_materials": "EXPORT",
        "export_cameras": False,
        "export_lights": False,
    }
    bpy.ops.export_scene.gltf(**_supported_kwargs(bpy, bpy.ops.export_scene.gltf, kwargs))


def _blender_build_shotgun(bpy: Any, output: Path) -> None:
    _clear_scene(bpy)
    steel = _make_material(bpy, "GunSteel", (0.075, 0.082, 0.09), 0.85, 0.34)
    dark = _make_material(bpy, "GunPolymer", (0.025, 0.028, 0.032), 0.0, 0.62)
    brass = _make_material(bpy, "BrassSight", (0.62, 0.42, 0.12), 0.9, 0.28)
    parts = [
        _add_box(bpy, "Receiver", (0.0, 0.0, 0.075), (0.072, 0.32, 0.125), steel, 0.012),
        _add_cylinder(bpy, "Barrel", (0.0, -0.47, 0.115), 0.021, 0.64, (1.5708, 0.0, 0.0), steel),
        _add_cylinder(bpy, "MagTube", (0.0, -0.44, 0.078), 0.018, 0.52, (1.5708, 0.0, 0.0), dark),
        _add_box(bpy, "Pump", (0.0, -0.44, 0.058), (0.086, 0.19, 0.064), dark, 0.018),
        _add_box(bpy, "Stock", (0.0, 0.33, 0.045), (0.062, 0.38, 0.105), dark, 0.022),
        _add_box(bpy, "Grip", (0.0, 0.105, -0.04), (0.055, 0.085, 0.16), dark, 0.018),
        _add_box(bpy, "TriggerGuard", (0.0, 0.02, -0.012), (0.052, 0.12, 0.012), steel, 0.004),
        _add_cylinder(bpy, "BeadSight", (0.0, -0.775, 0.145), 0.009, 0.018, (0.0, 0.0, 0.0), brass),
    ]
    _join_and_export(bpy, parts, "ShotgunViewmodel", output)


def _blender_build_fuel_pump(bpy: Any, output: Path) -> None:
    _clear_scene(bpy)
    paint = _make_material(bpy, "PumpPaint", (0.31, 0.075, 0.045), 0.35, 0.58)
    steel = _make_material(bpy, "PumpSteel", (0.11, 0.12, 0.13), 0.8, 0.4)
    glass = _make_material(bpy, "PumpDial", (0.52, 0.47, 0.28), 0.0, 0.25)
    rubber = _make_material(bpy, "PumpHose", (0.018, 0.018, 0.02), 0.0, 0.8)
    parts = [
        _add_box(bpy, "Base", (0.0, 0.0, 0.09), (0.72, 0.56, 0.18), steel, 0.025),
        _add_box(bpy, "Cabinet", (0.0, 0.0, 1.08), (0.62, 0.46, 1.82), paint, 0.04),
        _add_box(bpy, "Head", (0.0, 0.0, 2.08), (0.73, 0.55, 0.24), paint, 0.035),
        _add_box(bpy, "DialBezel", (0.0, -0.238, 1.58), (0.46, 0.04, 0.36), steel, 0.02),
        _add_box(bpy, "DialGlass", (0.0, -0.262, 1.58), (0.36, 0.012, 0.26), glass, 0.0),
        _add_box(bpy, "NozzleHolster", (0.37, -0.05, 1.08), (0.09, 0.16, 0.3), steel, 0.02),
        _add_cylinder(bpy, "Hose", (-0.4, 0.06, 0.78), 0.027, 1.15, (0.12, 0.16, 0.0), rubber),
    ]
    _join_and_export(bpy, parts, "FuelPump", output)


def _blender_worker_main(argv: Sequence[str]) -> int:
    args = list(argv)
    if "--" in args:
        args = args[args.index("--") + 1 :]
    if not args or args[0] != "blender-worker" or len(args) < 2:
        print("usage: import_assets.py -- blender-worker <payload.json>", file=sys.stderr)
        return 2
    try:
        import bpy  # type: ignore
    except ImportError as exc:
        print("blender-worker must be launched by Blender", file=sys.stderr)
        return 2
    try:
        payload = json.loads(Path(args[1]).read_text(encoding="utf-8"))
        mode = payload.get("mode")
        output = Path(payload["output"])
        if mode == "zombie":
            _blender_build_zombie(bpy, payload)
        elif mode == "shotgun_viewmodel":
            _blender_build_shotgun(bpy, output)
        elif mode == "fuel_pump":
            _blender_build_fuel_pump(bpy, output)
        else:
            raise AssetError(f"unknown blender worker mode {mode!r}")
        if not output.is_file() or output.stat().st_size == 0:
            raise AssetError(f"Blender wrote no output to {output}")
        print(f"wrote {output} ({output.stat().st_size} bytes)")
        return 0
    except Exception as exc:
        print(f"blender-worker error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    if _blender_worker_requested(sys.argv[1:]):
        raise SystemExit(_blender_worker_main(sys.argv[1:]))
    raise SystemExit(main())
