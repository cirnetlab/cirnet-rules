"""Read the staged Context records and verify the archived import."""
import argparse
from datetime import date
import hashlib
import json
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urlsplit


DETAILS = {
    "tasks": ("nv", "Status", {"APPROVED", "IN_PROGRESS", "IN_REVIEW", "BLOCKED"}, {"COMPLETED", "CANCELLED"}),
    "decisions": ("dec", "Lifecycle", {"ACTIVE"}, {"SUPERSEDED", "RETIRED"}),
    "known-issues": ("issue", "Status", {"OPEN", "INVESTIGATING", "IN_PROGRESS", "BLOCKED"}, {"RESOLVED", "CLOSED"}),
}
LINK = re.compile(r"(\[[^\]\n]+\]\()(<[^>\n]+>|[^\s()]+)(?=\))")


def inside(root, path):
    resolved = path.resolve()
    if not resolved.is_relative_to(root):
        raise ValueError(f"Path leaves Context: {path}")
    return resolved


def record_status(path, field, content):
    status = re.search(rf"(?m)^- {field}: ([A-Z_]+)\b", content)
    if not status:
        raise ValueError(f"Missing {field} in {path}")
    return status[1]


def read_index(root):
    records = {}
    for shelf in ("", "archive"):
        for directory, (prefix, field, active, historical) in DETAILS.items():
            for path in (root / shelf / directory).glob(f"{prefix}-*.md"):
                if not re.fullmatch(rf"{prefix}-[0-9]{{3}}", path.stem):
                    raise ValueError(f"Invalid record filename {path.name}")
                identifier = path.stem.upper()
                if identifier in records:
                    raise ValueError(f"Duplicate record {identifier}")
                content = inside(root, path).read_text(encoding="utf-8")
                heading = content.splitlines()[0] if content else ""
                if not heading.startswith("#") or not re.search(rf"\b{identifier}\b", heading):
                    raise ValueError(f"Record heading does not identify {identifier}")
                status = record_status(path.name, field, content)
                if status not in (historical if shelf else active):
                    raise ValueError(f"Unexpected lifecycle location for {identifier} ({status})")
                records[identifier] = (path, status)
    if not records:
        raise ValueError("No Context records found")
    return records


def verify_manifest(root, verify_import):
    manifest = json.loads((root / "migration-manifest.json").read_bytes())
    destinations = set()
    archives = set()
    for item in manifest["files"].values():
        destination = item.get("destination")
        if destination is None:
            continue
        if destination in destinations:
            raise ValueError(f"Duplicate import destination {destination}")
        destinations.add(destination)
        path = inside(root, root / destination)
        archived = destination.startswith("archive/")
        if archived:
            archives.add(destination)
        if (verify_import or archived or destination == "LICENSE") and (
            not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != item["sha256"]
        ):
            raise ValueError(f"Digest differs for {destination}")
    present = {p.relative_to(root).as_posix() for p in (root / "archive").rglob("*") if p.is_file()}
    if present != archives:
        raise ValueError("Historical file inventory differs from the migration manifest")
    return len(destinations)


def verify_links(root):
    count = 0
    for path in root.rglob("*.md"):
        content = inside(root, path).read_text(encoding="utf-8")
        for match in LINK.finditer(content):
            target = urlsplit(match[2].strip("<>"))
            if target.scheme or target.netloc or not target.path:
                continue
            resolved = inside(root, path.parent / unquote(target.path))
            if not resolved.exists():
                raise ValueError(f"Link target missing in {path.relative_to(root)}: {match[2]}")
            count += 1
    return count


def history_path(root, value):
    if re.fullmatch(r"\d{4}-\d{2}", value):
        day = date.fromisoformat(value + "-01")
        return root / "archive" / "changelog" / f"{day:%Y}" / f"{day:%m}.md"
    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", value):
        raise ValueError("Use YYYY-MM or YYYY-MM-DD for changelog history")
    day = date.fromisoformat(value)
    return root / "archive" / "changelog" / f"{day:%Y}" / f"{day:%m}" / f"{day:%d}.md"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path(__file__).with_name("context"))
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("get").add_argument("identifier")
    commands.add_parser("history").add_argument("period")
    commands.add_parser("validate").add_argument("--verify-import", action="store_true")
    args = parser.parse_args()
    root = args.root.resolve()
    try:
        if args.command == "history":
            verify_manifest(root, False)
            sys.stdout.buffer.write(inside(root, history_path(root, args.period)).read_bytes())
            return 0
        records = read_index(root)
        if args.command == "get":
            if args.identifier.upper() not in records:
                raise ValueError(f"Unknown record {args.identifier}")
            verify_manifest(root, False)
            path, _ = records[args.identifier.upper()]
            sys.stdout.buffer.write(path.read_bytes())
            return 0
        imported = verify_manifest(root, args.verify_import)
        links = verify_links(root)
        archived = sum(path.relative_to(root).parts[0] == "archive" for path, _ in records.values())
        print(json.dumps({"status": "PASS", "records": len(records), "active": len(records) - archived,
                          "historical": archived, "importedFiles": imported, "localLinks": links}))
    except (OSError, KeyError, ValueError) as error:
        print(f"Context validation failed: {error}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
