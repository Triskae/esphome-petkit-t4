# /// script
# requires-python = ">=3.10"
# dependencies = ["pyyaml"]
# ///
"""Unit tests on the computer, no litter box needed: uv run tests/run.py

The lambdas under test are extracted from t4.yaml and compiled against small stubs, so the tests always run the code
that is flashed. The MCU component is compiled as is, against stubs of the ESPHome headers.
"""

import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import yaml

TESTS = Path(__file__).resolve().parent
ROOT = TESTS.parent


class Loader(yaml.SafeLoader):
    """Reads ESPHome YAML: !lambda, !secret... are kept as plain strings."""


Loader.add_multi_constructor("!", lambda loader, tag, node: loader.construct_scalar(node))


def walk(node):
    yield node
    for child in node.values() if isinstance(node, dict) else node if isinstance(node, list) else ():
        yield from walk(child)


def by_id(items, name):
    return next(item for item in items if item.get("id") == name)


def lambda_with(tree, text):
    """The only lambda under `tree` that contains `text`."""
    found = [n["lambda"] for n in walk(tree) if isinstance(n, dict) and text in str(n.get("lambda", ""))]
    if len(found) != 1:
        raise SystemExit(f"t4.yaml: expected one lambda with {text!r}, found {len(found)}")
    return found[0]


def generate(config):
    substitutions = {k: str(v) for k, v in config["substitutions"].items()}
    global_ids = {g["id"] for g in config["globals"]}

    def to_cpp(code):
        while "${" in code:
            code = re.sub(r"\$\{(\w+)\}", lambda m: substitutions[m[1]], code)
        # As ESPHome: a global is its value, anything else a pointer
        return re.sub(r"\bid\((\w+)\)(\.?)",
                      lambda m: m[1] + (m[2] if m[1] in global_ids else "->" if m[2] else ""), code)

    lambdas = {
        "void display(Display &it)": config["display"]["lambda"],
        "void menu_timeout()": lambda_with(config["interval"], "id(menu_at)"),
        "void weight_reference()": lambda_with(config["interval"], "id(rest_since)"),
        "bool bin_emptied_takes_weight()": lambda_with(by_id(config["script"], "bin_emptied"), "id(rest_since)"),
        "bool maintenance_may_end()": lambda_with(by_id(config["script"], "maintenance_timeout"), "id(rest_since)"),
        "void show_refusal()": lambda_with(by_id(config["script"], "show_refusal"), "id(refused_reason)"),
        "bool pet_weighs()": lambda_with(by_id(config["binary_sensor"], "pet_inside")["condition"], "id(weight)"),
    }
    lines = ["// Generated from t4.yaml by run.py", "struct Firmware : Entities {"]
    lines += [f"{g['type']} {g['id']}{{{g.get('initial_value', '')}}};" for g in config["globals"]]
    for image in config["image"]:
        name, (width, height) = image["id"], image["resize"].split("x")
        lines.append(f'BaseImage {name}_{{"{name}", {width}, {height}}}, *{name} = &{name}_;')
    lines += [f"{signature} {{\n{to_cpp(code)}\n}}" for signature, code in lambdas.items()]
    return "\n".join([*lines, "};", ""])


def main():
    config = yaml.load((ROOT / "t4.yaml").read_text(), Loader)
    failed = False
    with tempfile.TemporaryDirectory() as build:
        Path(build, "firmware.inc").write_text(generate(config))
        for name in ("test_lambdas", "test_mcu"):
            binary = Path(build, name)
            subprocess.run([os.environ.get("CXX", "c++"), "-std=gnu++20", "-Wall", "-Wno-format", "-fsanitize=undefined",
                            "-fno-sanitize=alignment", "-I", build, "-I", TESTS / "stubs", "-I", ROOT / "components",
                            TESTS / f"{name}.cpp", "-o", binary], check=True)
            failed |= subprocess.run([binary]).returncode != 0
    sys.exit(failed)


if __name__ == "__main__":
    main()
