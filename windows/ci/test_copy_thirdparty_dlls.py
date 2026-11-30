"""Unit tests of copy_thirdparty_dlls.py (no Windows or PE files required)."""

import os
import sys

import pytest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import copy_thirdparty_dlls as ctd  # noqa: E402


@pytest.fixture
def resolver(monkeypatch, tmp_path):
    # No %SystemRoot%: API sets must be recognized by name alone, since the
    # loader resolves them and they need not exist as files in system32.
    monkeypatch.delenv("SystemRoot", raising=False)
    return ctd.LibraryResolver([str(tmp_path)])


@pytest.mark.parametrize("name", [
    "api-ms-win-crt-convert-l1-1-0.dll",
    "api-ms-win-core-synch-l1-2-0.dll",
    "API-MS-WIN-CRT-RUNTIME-L1-1-0.DLL",
    "ext-ms-win-gdi-dc-l1-2-0.dll",
])
def test_api_sets_are_system_libraries(resolver, name):
    lib = resolver.get_info(name)
    assert lib.kind == ctd.LibraryKind.SYSTEM
    assert lib.deps == []


def test_unknown_library_is_still_an_error(resolver):
    with pytest.raises(ctd.LibraryNotFoundError):
        resolver.get_info("libsndfile-1.dll")


def test_thirdparty_library_is_found_in_libdir(resolver, tmp_path, monkeypatch):
    (tmp_path / "libfoo.dll").write_bytes(b"")
    monkeypatch.setattr(ctd.LibraryResolver, "scan_dependencies",
                        staticmethod(lambda path: []))
    lib = resolver.get_info("libfoo.dll")
    assert lib.kind == ctd.LibraryKind.THIRDPARTY
    assert lib.path == str(tmp_path / "libfoo.dll")


def test_process_ignores_api_sets_of_ucrt_binaries(resolver, tmp_path,
                                                   monkeypatch):
    # A binary of the MSYS2 UCRT64 environment imports the C runtime via
    # api-ms-win-crt-* API sets.
    deps = {
        "hydrogen.exe": ["api-ms-win-crt-convert-l1-1-0.dll", "libfoo.dll"],
        str(tmp_path / "libfoo.dll"): ["api-ms-win-crt-heap-l1-1-0.dll"],
    }
    (tmp_path / "libfoo.dll").write_bytes(b"")
    monkeypatch.setattr(ctd.LibraryResolver, "scan_dependencies",
                        staticmethod(lambda path: deps[path]))
    resolver.process(["hydrogen.exe"])
    thirdparty = [lib.name for lib in resolver.found.values()
                  if lib.kind == ctd.LibraryKind.THIRDPARTY]
    assert thirdparty == ["libfoo.dll"]
