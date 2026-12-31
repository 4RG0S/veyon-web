#!/usr/bin/env python3
"""Build the offline AccessBlock catalog from pinned DLC and PSL snapshots.

Python 3 standard library only. Normal application builds never run this tool.
"""

import argparse
import hashlib
import io
import json
from pathlib import Path
import re
import subprocess
import tarfile
import tempfile
import urllib.request


DATA = Path(__file__).resolve().parents[1] / "data" / "accessblock"
LABEL = re.compile(r"[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\Z")
LIST_NAME = re.compile(r"[a-z0-9!_-]+\Z")


def hostname(value):
    result = value.rstrip(".").lower().encode("idna").decode("ascii")
    if len(result) > 253 or not all(LABEL.fullmatch(part) for part in result.split(".")):
        raise ValueError(f"Invalid hostname: {value!r}")
    return result


class PublicSuffixList:
    """ICANN + PRIVATE matching, including wildcard and exception rules."""

    def __init__(self, text):
        self.exact, self.wildcard, self.exception = set(), set(), set()
        for line in text.splitlines():
            line = line.partition("//")[0].strip()
            if line:
                destination = self.exact
                if line.startswith("!"):
                    destination, line = self.exception, line[1:]
                elif line.startswith("*."):
                    destination, line = self.wildcard, line[2:]
                destination.add(hostname(line))

    def suffix_length(self, host):
        parts = host.split(".")
        length = 1  # PSL implicit * rule
        for index in range(len(parts)):
            suffix = ".".join(parts[index:])
            if suffix in self.exception:
                return len(parts) - index - 1
            if suffix in self.exact:
                length = max(length, len(parts) - index)
            if index > 0 and suffix in self.wildcard:
                length = max(length, len(parts) - index + 1)
        return length

    def is_public_suffix(self, host):
        return self.suffix_length(host) == len(host.split("."))

    def registrant(self, host):
        parts = host.split(".")
        length = self.suffix_length(host)
        return parts[-length - 1] if len(parts) > length else ""


class DomainLists:
    def __init__(self, files):
        self.entries = {}
        self.cache = {}
        affiliations = []
        for name, text in sorted(files.items()):
            entries = self.entries.setdefault(name, [])
            for number, line in enumerate(text.splitlines(), 1):
                fields = line.partition("#")[0].split()
                if not fields:
                    continue
                token, *flags = fields
                kind, separator, value = token.partition(":")
                if not separator:
                    kind, value = "domain", kind
                if kind not in {"domain", "full", "include", "keyword", "regexp"}:
                    raise ValueError(f"{name}:{number}: unknown rule type {kind}")
                if any(not flag.startswith(("@", "&")) for flag in flags):
                    raise ValueError(f"{name}:{number}: invalid attribute")
                attributes = frozenset(flag[1:] for flag in flags if flag.startswith("@"))
                entry = (kind, value, attributes)
                entries.append(entry)
                for flag in flags:
                    if flag.startswith("&"):
                        if kind == "include" or not LIST_NAME.fullmatch(flag[1:]):
                            raise ValueError(f"{name}:{number}: invalid affiliation")
                        affiliations.append((flag[1:], entry))
        for name, entry in affiliations:
            self.entries.setdefault(name, []).append(entry)

    def resolve(self, name, stack=()):
        if not LIST_NAME.fullmatch(name) or name not in self.entries:
            raise ValueError(f"Missing/invalid domain list: {name}")
        if name in stack:
            raise ValueError(f"Include cycle: {' -> '.join(stack + (name,))}")
        if name in self.cache:
            return self.cache[name]
        result = set()
        for kind, value, attributes in self.entries[name]:
            if kind == "include":
                for entry in self.resolve(value, stack + (name,)):
                    if all((attr[1:] not in entry[2]) if attr.startswith("-") else
                           (attr in entry[2]) for attr in attributes):
                        result.add(entry)
            else:
                result.add((kind, value, attributes))
        self.cache[name] = result
        return result


def compact(domains):
    """Drop only rules fully covered by a suffix rule, never widen exact hosts."""
    suffixes = {host for host, exact in domains if not exact}
    result = []
    for host, exact in sorted(domains):
        parts = host.split(".")
        if any(".".join(parts[index:]) in suffixes for index in range(1, len(parts))):
            continue
        if exact and host in suffixes:
            continue
        result.append({"host": host, "exact": exact})
    return result


def compile_catalog(config, files, psl_bytes):
    digest = hashlib.sha256(psl_bytes).hexdigest()
    if digest != config["psl"]["sha256"]:
        raise ValueError("PSL checksum mismatch; review the snapshot and sources.json together")
    psl = PublicSuffixList(psl_bytes.decode("utf-8"))
    lists = DomainLists(files)
    services = []
    identifiers = set()
    for service in config["services"]:
        if service["id"] in identifiers:
            raise ValueError("Duplicate service ID")
        identifiers.add(service["id"])
        domains, omitted = set(), set()
        for kind, value, attributes in lists.resolve(service["source"]):
            if attributes & {"ads", "telemetry"}:
                omitted.add(f"tracking: {kind}:{value}")
                continue
            if kind not in {"domain", "full"}:
                omitted.add(f"unsupported: {kind}:{value}")
                continue
            host = hostname(value)
            if psl.is_public_suffix(host):
                omitted.add(f"public-suffix: {kind}:{host}")
                continue
            # Select Google's country domains without hardcoding each country.
            if service.get("registrant") and psl.registrant(host) != service["registrant"]:
                continue
            domains.add((host, kind == "full"))
        compiled = compact(domains)
        if not compiled:
            raise ValueError(f"Empty service: {service['id']}")
        services.append({**service, "domains": compiled, "omitted": sorted(omitted)})
    retired = {}
    for old_id, replacements in sorted(config.get("retired", {}).items()):
        if not old_id or old_id in identifiers:
            raise ValueError(f"Invalid retired service ID: {old_id!r}")
        if not isinstance(replacements, list) or any(target not in identifiers for target in replacements):
            raise ValueError(f"Invalid retired replacement for {old_id!r}: {replacements!r}")
        retired[old_id] = list(dict.fromkeys(replacements))
    result = {"schema": 1, "sources": {"dlc": config["dlc"], "psl": config["psl"]},
              "services": services}
    if retired:
        result["retired"] = retired
    return result


def source_files(config, directory=None, archive=None):
    if directory:
        commit = subprocess.check_output(["git", "-C", str(directory), "rev-parse", "HEAD"], text=True).strip()
        if commit != config["dlc"]["commit"]:
            raise ValueError("DLC checkout does not match the pinned commit")
        # Read the pinned Git objects, not possibly edited/untracked working files.
        blob = subprocess.check_output(["git", "-C", str(directory), "archive", commit, "data", "LICENSE"])
    else:
        if archive:
            blob = archive.read_bytes()
        else:
            with urllib.request.urlopen(config["dlc"]["archive"], timeout=60) as response:
                blob = response.read(16 * 1024 * 1024 + 1)
        if hashlib.sha256(blob).hexdigest() != config["dlc"]["sha256"]:
            raise ValueError("DLC archive checksum mismatch")
    files, license_text = {}, None
    # Read tar members without extracting paths or following links.
    with tarfile.open(fileobj=io.BytesIO(blob)) as archive_file:
        for entry in archive_file.getmembers():
            parts = Path(entry.name).parts
            if not entry.isfile() or entry.size > 4 * 1024 * 1024:
                continue
            if len(parts) >= 2 and parts[-2] == "data" and LIST_NAME.fullmatch(parts[-1]):
                files[parts[-1]] = archive_file.extractfile(entry).read().decode("utf-8")
            elif parts[-1] == "LICENSE":
                license_text = archive_file.extractfile(entry).read()
    if license_text != (DATA / "LICENSE.domain-list-community").read_bytes():
        raise ValueError("Upstream license changed; review before updating")
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--dlc-dir", type=Path, help="local Git checkout at the pinned commit")
    source.add_argument("--archive", type=Path, help="previously downloaded pinned tar.gz")
    parser.add_argument("--check", action="store_true", help="verify generated file without changing it")
    args = parser.parse_args()
    config = json.loads((DATA / "sources.json").read_text(encoding="utf-8"))
    catalog = compile_catalog(config, source_files(config, args.dlc_dir, args.archive),
                              (DATA / "public_suffix_list.dat").read_bytes())
    content = (json.dumps(catalog, ensure_ascii=False, indent=2) + "\n").encode("utf-8")
    destination = DATA / "catalog.json"
    if args.check:
        if destination.read_bytes() != content:
            raise SystemExit("catalog.json is out of date")
    else:
        temporary = None
        try:
            with tempfile.NamedTemporaryFile(dir=DATA, prefix="catalog-", suffix=".tmp", delete=False) as output:
                temporary = Path(output.name)
                output.write(content)
            temporary.replace(destination)
        finally:
            if temporary:
                temporary.unlink(missing_ok=True)
    for service in catalog["services"]:
        print(f"{service['id']}: {len(service['domains']) * 2} browser rules, "
              f"{len(service['omitted'])} omitted source entries")


if __name__ == "__main__":
    main()
