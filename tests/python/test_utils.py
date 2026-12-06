import json
import shutil
import subprocess
from pathlib import Path

import py_capio_cl
import pytest

DOCUMENTS = {
    "1.0": "/tmp/capio_cl_jsons/V1.0/test0.json",
    "1.1": "/tmp/capio_cl_jsons/V1.1/test0.json",
    "2.0": "/tmp/capio_cl_jsons/V2.0/example.yaml",
}


# every configuration file of the test suite, which are valid or not: some of them are there to
# check the errors of the parser
CONFIGS = sorted(
    path
    for version in DOCUMENTS
    for path in Path(f"/tmp/capio_cl_jsons/V{version}").glob("*")
    if path.suffix in (".json", ".yaml", ".yml")
)


def run(*args):
    return subprocess.run(["capiocl-utils", *args], capture_output=True, text=True)


def test_utils_is_installed():
    # pip install must put the tool in the PATH
    assert shutil.which("capiocl-utils") is not None


@pytest.mark.parametrize("version", DOCUMENTS)
def test_validate(version):
    result = run("validate", DOCUMENTS[version])
    assert result.returncode == 0
    assert f"Declared version: {version}" in result.stdout
    # one line per version of the language, and a document is valid for its own only
    assert result.stdout.count("CAPIO-CL ") == len(DOCUMENTS)
    assert result.stdout.count("✔") == 1


def test_validate_invalid(tmp_path):
    path = tmp_path / "invalid.json"
    path.write_text("{}")
    result = run("validate", str(path))
    assert result.returncode == 1
    assert "✔" not in result.stdout


def test_validate_missing_file(tmp_path):
    assert run("validate", str(tmp_path / "missing.json")).returncode == 2


def test_upgrade(tmp_path):
    output = tmp_path / "upgraded.yaml"
    result = run("upgrade", DOCUMENTS["1.1"], "-o", str(output))
    assert result.returncode == 0
    assert output.exists()
    # the result is a document of the latest version, which is not upgraded again
    assert "Declared version: 2.0" in run("validate", str(output)).stdout
    assert "already at the latest version" in run("upgrade", str(output)).stdout


def parse(path):
    """Parse a file with the library: None if it is not a valid configuration file.

    The TOML file named by the document is not loaded, as some files of the test suite name
    files which do not exist: the syntax is what is compared with the tool.
    """
    try:
        return py_capio_cl.Parser.parse(
            py_capio_cl.CapioClConfiguration(
                {
                    "capiocl.config_path": str(path),
                    "capiocl.load_configuration_file": "false",
                    "capiocl.monitor.mcast.enabled": "false",
                    "capiocl.monitor.filesystem.enabled": "false",
                }
            )
        )
    except Exception:
        return None


def test_configs_are_found():
    assert len(CONFIGS) >= len(DOCUMENTS)
    assert {path.parent.name for path in CONFIGS} == {f"V{v}" for v in DOCUMENTS}


def test_configs_cover_both_outcomes():
    # otherwise the checks of the files would pass whatever the tool says
    accepted = {path for path in CONFIGS if parse(path) is not None}
    assert accepted and accepted != set(CONFIGS)
    assert {path.parent.name for path in accepted} == {f"V{v}" for v in DOCUMENTS}


@pytest.mark.parametrize("path", CONFIGS, ids=lambda path: f"{path.parent.name}/{path.name}")
def test_validate_agrees_with_the_parser(path):
    """The tool accepts exactly the files the parser accepts, and says which version they are"""
    result = run("validate", str(path))
    accepted = parse(path) is not None
    assert (result.returncode == 0) == accepted, result.stdout
    if accepted:
        # a file is valid for the version it declares, and for no other
        assert result.stdout.count("\u2714") == 1
        declared = result.stdout.split("Declared version: ")[1].split()[0]
        assert f"\u2714\x1b[0m CAPIO-CL {declared}" in result.stdout
        assert declared == path.parent.name.removeprefix("V")


@pytest.mark.parametrize(
    "path",
    [path for path in CONFIGS if parse(path) is not None],
    ids=lambda path: f"{path.parent.name}/{path.name}",
)
def test_upgrade_keeps_the_content(path, tmp_path):
    """An upgraded file is valid for the latest version, and has the content of the original"""
    output = tmp_path / "upgraded.yaml"
    result = run("upgrade", str(path), "-o", str(output))
    assert result.returncode == 0, result.stderr
    if "already at the latest version" in result.stdout:
        assert not output.exists()
        return

    assert "Declared version: 2.0" in run("validate", str(output)).stdout
    original, upgraded = parse(path), parse(output)
    assert upgraded is not None
    assert upgraded.getWorkflowName() == original.getWorkflowName()
    assert sorted(upgraded.getPaths()) == sorted(original.getPaths())


def test_upgrade_does_not_load_nor_lose_the_toml_file(tmp_path):
    """The TOML file named by a document is not needed to upgrade it, and the document keeps it"""
    source = Path("/tmp/capio_cl_jsons/V1.1/V1-1_test0.json")
    toml = Path(json.loads(source.read_text())["configuration"])
    assert not toml.exists()

    output = tmp_path / "upgraded.yaml"
    result = run("upgrade", str(source), "-o", str(output))
    assert result.returncode == 0, result.stderr
    assert f"configuration: {toml}" in output.read_text()
    assert run("validate", str(output)).returncode == 0
