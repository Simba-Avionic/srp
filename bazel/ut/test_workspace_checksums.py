# @copyright Copyright (c) 2026, Simba-Avionic
"""Every http_archive fetched by WORKSPACE must be pinned by sha256/integrity.

Audit S-A9-12: include_srp_platform was called without a hash (default sha256 ""), and the
include_srp_mavlink and doipclient archives had no checksum, so a swapped archive was accepted.
"""
import os
import re
import unittest


def _read(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def _find_root():
    for base in (os.environ.get("TEST_SRCDIR"), os.getcwd()):
        if not base:
            continue
        for ws in ("srp", "_main", ""):
            root = os.path.join(base, ws)
            if os.path.exists(os.path.join(root, "WORKSPACE")):
                return root
    raise RuntimeError("WORKSPACE not found in runfiles")


def _strip_comments(text):
    return re.sub(r"(?m)^\s*#.*$", "", text)


def _function_body(bzl, name):
    m = re.search(r"def %s\((.*?)\):\n(.*?)(?=\ndef |\Z)" % name, bzl, re.S)
    assert m, "function %s not found" % name
    return m.group(1), m.group(2)


def _call_args(call_text):
    return [a.strip() for a in call_text.split(",") if a.strip()]


def _is_sha256_literal(arg):
    return re.fullmatch(r'"[0-9a-f]{64}"', arg) is not None


def _has_hash(block):
    return bool(re.search(r'(sha256|integrity)\s*=\s*"[^"]+"', block))


class WorkspaceChecksumTest(unittest.TestCase):
    def setUp(self):
        root = _find_root()
        self.ws = _strip_comments(_read(os.path.join(root, "WORKSPACE")))
        self.bzl = _read(os.path.join(root, "bazel/libs/third_party_repositories.bzl"))

    def test_srp_platform_is_pinned(self):
        call = re.search(r"include_srp_platform\(([^)]*)\)", self.ws)
        self.assertIsNotNone(call)
        args = _call_args(call.group(1))
        self.assertGreaterEqual(len(args), 2, "include_srp_platform(%s) has no sha256" % call.group(1))
        self.assertTrue(_is_sha256_literal(args[1]),
                        "include_srp_platform(%s): second argument is not a 64-char hex sha256" % call.group(1))

    def test_srp_mavlink_is_pinned(self):
        _, body = _function_body(self.bzl, "include_srp_mavlink")
        call = re.search(r"include_srp_mavlink\(([^)]*)\)", self.ws)
        self.assertIsNotNone(call)
        args = _call_args(call.group(1))
        passed_hash = len(args) >= 2 and _is_sha256_literal(args[1])
        self.assertTrue(_has_hash(body) or passed_hash,
                        "include_srp_mavlink http_archive has no sha256/integrity")

    def test_doipclient_is_pinned(self):
        m = re.search(r'http_archive\(\s*name\s*=\s*"doipclient".*?\n\)', self.ws, re.S)
        self.assertIsNotNone(m)
        self.assertTrue(_has_hash(m.group(0)), "doipclient http_archive has no sha256/integrity")

    def test_every_bzl_archive_takes_a_hash(self):
        # every macro that wraps http_archive pins sha256/integrity and has no empty default hash
        for m in re.finditer(r"def (\w+)\((.*?)\):\n(.*?)(?=\ndef |\Z)", self.bzl, re.S):
            name, sig, body = m.groups()
            if "http_archive(" not in body:
                continue
            self.assertRegex(body, r"(sha256|integrity)\s*=", "%s: http_archive without sha256/integrity" % name)
            self.assertIsNone(re.search(r'(sha256|integrity)\s*=\s*""', sig), "%s: empty default hash" % name)


if __name__ == "__main__":
    unittest.main()
