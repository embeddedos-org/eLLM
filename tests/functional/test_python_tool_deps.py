"""The Python tools declare exactly the packages they import."""
import ast
import glob
import os
import re
import sys
import tomllib
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


class PythonToolDeps(unittest.TestCase):
    def test_dependencies_match_imports(self):
        for tool in ("eosllm-convert", "eosllm-quant-lab"):
            folder = os.path.join(ROOT, "tools", tool)
            package = tool.replace("-", "_")
            with open(os.path.join(folder, "pyproject.toml"), "rb") as f:
                declared = tomllib.load(f)["project"].get("dependencies", [])
            imported = set()
            for path in glob.glob(os.path.join(folder, package, "*.py")):
                with open(path, encoding="utf-8") as f:
                    tree = ast.parse(f.read())
                for node in ast.walk(tree):
                    if isinstance(node, ast.Import):
                        imported |= {a.name.split(".")[0] for a in node.names}
                    elif isinstance(node, ast.ImportFrom) and node.level == 0:
                        imported.add(node.module.split(".")[0])
            imported -= set(sys.stdlib_module_names) | {package}
            names = {re.match(r"[\w-]+", d).group(0) for d in declared}
            with self.subTest(tool=tool):
                self.assertEqual(names, imported)


if __name__ == "__main__":
    unittest.main()
