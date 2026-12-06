import shutil
import subprocess

import pytest

DOCUMENTS = {
    "1.0": "/tmp/capio_cl_jsons/V1.0/test0.json",
    "1.1": "/tmp/capio_cl_jsons/V1.1/test0.json",
    "2.0": "/tmp/capio_cl_jsons/V2.0/example.yaml",
}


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
