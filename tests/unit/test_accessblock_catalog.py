#!/usr/bin/env python3
"""Offline tests for upstream syntax, scope boundaries and reproducible assets."""
import hashlib
import importlib.util
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("catalog", ROOT / "tools/update-accessblock-catalog.py")
catalog = importlib.util.module_from_spec(spec)
spec.loader.exec_module(catalog)


class GeneratorTest(unittest.TestCase):
    def test_includes_attributes_and_affiliations(self):
        lists = catalog.DomainLists({
            "first": "include:second @cn @-ads\ninclude:affiliated\n",
            "second": "domain:one.cn @cn\ntwo.cn @cn @ads\nfull:only.example.com\n",
            "third": "other.com &affiliated\n",
        })
        self.assertEqual(lists.resolve("first"), {
            ("domain", "one.cn", frozenset({"cn"})),
            ("domain", "other.com", frozenset()),
        })

    def test_recursive_include(self):
        lists = catalog.DomainLists({"a": "include:b", "b": "include:c", "c": "example.com"})
        self.assertEqual(lists.resolve("a"), lists.resolve("c"))

    def test_bad_includes_fail(self):
        for files in ({"a": "include:b", "b": "include:a"}, {"a": "include:missing"},
                      {"a": "include:../secret"}):
            with self.subTest(files=files), self.assertRaises(ValueError):
                catalog.DomainLists(files).resolve("a")

    def test_unknown_syntax_fails(self):
        for line in ("unexpected:example.com", "example.com broken-attribute"):
            with self.subTest(line=line), self.assertRaises(ValueError):
                catalog.DomainLists({"a": line})

    def test_suffix_wildcards_exceptions_and_private(self):
        psl = catalog.PublicSuffixList("com\nkr\nco.kr\n*.ck\n!www.ck\ngithub.io\n公司.cn")
        for host in ("com", "co.kr", "a.ck", "github.io", catalog.hostname("公司.cn")):
            self.assertTrue(psl.is_public_suffix(host), host)
        for host in ("google.co.kr", "www.ck", "b.a.ck", "tenant.github.io"):
            self.assertFalse(psl.is_public_suffix(host), host)
        self.assertEqual(psl.registrant("www.google.co.kr"), "google")
        self.assertEqual(psl.registrant("google.attacker.com"), "attacker")

    def test_compact_preserves_exact_hosts(self):
        self.assertEqual(catalog.compact({("example.com", False), ("sub.example.com", True),
                                         ("only.other.com", True), ("child.only.other.com", True)}), [
            {"host": "child.only.other.com", "exact": True},
            {"host": "example.com", "exact": False},
            {"host": "only.other.com", "exact": True},
        ])

    def test_boundary_compaction(self):
        self.assertEqual(len(catalog.compact({("google.com", False), ("notgoogle.com", False)})), 2)

    def test_idna_and_malformed_domain(self):
        self.assertEqual(catalog.hostname("BÜCHER.de."), "xn--bcher-kva.de")
        for host in ("evil.com/path", "*.com", "-evil.com", "evil..com", "evil.com@query"):
            with self.subTest(host=host), self.assertRaises(ValueError):
                catalog.hostname(host)

    def test_compile_records_omissions(self):
        psl = b"com\nco.kr\ngithub.io\n"
        config = {"dlc": {}, "psl": {"sha256": hashlib.sha256(psl).hexdigest()},
                  "services": [{"id": "test", "source": "test"}]}
        files = {"test": "com\nco.kr\ngithub.io\nexample.com\nfull:exact.other.com\n"
                         "regexp:^foo.*$\nkeyword:google\ntelemetry.com @telemetry\nads.com @ads"}
        service = catalog.compile_catalog(config, files, psl)["services"][0]
        self.assertEqual(service["domains"], [{"host": "exact.other.com", "exact": True},
                                             {"host": "example.com", "exact": False}])
        self.assertEqual(len(service["omitted"]), 7)
        with self.assertRaises(ValueError):
            catalog.compile_catalog(config, files, b"corrupt snapshot")

    def test_google_selection_uses_psl_boundary(self):
        psl = b"com\nco.kr\n"
        config = {"dlc": {}, "psl": {"sha256": hashlib.sha256(psl).hexdigest()},
                  "services": [{"id": "google", "source": "google", "registrant": "google"}]}
        files = {"google": "google.com\ngoogle.co.kr\nwww.google.co.kr\nnotgoogle.com\ngoogle.attacker.com"}
        hosts = catalog.compile_catalog(config, files, psl)["services"][0]["domains"]
        self.assertEqual(hosts, [{"host": "google.co.kr", "exact": False}, {"host": "google.com", "exact": False}])

    def test_bundled_catalog_and_licenses(self):
        data = ROOT / "data/accessblock"
        config = json.loads((data / "sources.json").read_text())
        compiled = json.loads((data / "catalog.json").read_text())
        self.assertEqual(compiled["sources"], {key: config[key] for key in ("dlc", "psl")})
        psl_bytes = (data / "public_suffix_list.dat").read_bytes()
        self.assertEqual(hashlib.sha256(psl_bytes).hexdigest(), config["psl"]["sha256"])
        psl = catalog.PublicSuffixList(psl_bytes.decode())
        for service in compiled["services"]:
            for rule in service["domains"]:
                self.assertFalse(psl.is_public_suffix(rule["host"]), rule)
        self.assertIn("Permission is hereby granted", (data / "LICENSE.domain-list-community").read_text())
        self.assertIn("Mozilla Public License", (data / "LICENSE.MPL-2.0").read_text())

    def test_retired_service_validation(self):
        psl = b"com\n"
        base = {"dlc": {}, "psl": {"sha256": hashlib.sha256(psl).hexdigest()},
                "services": [{"id": "openai", "source": "openai"}]}
        files = {"openai": "openai.com\n"}
        compiled = catalog.compile_catalog({**base, "retired": {"duckduckgo": [], "ai-international": ["openai"]}}, files, psl)
        self.assertEqual(compiled["retired"], {"ai-international": ["openai"], "duckduckgo": []})
        for bad_retired in ({"openai": []}, {"legacy": ["missing"]}):
            with self.subTest(bad_retired=bad_retired), self.assertRaises(ValueError):
                catalog.compile_catalog({**base, "retired": bad_retired}, files, psl)


if __name__ == "__main__":
    unittest.main()
