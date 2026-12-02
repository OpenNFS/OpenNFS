"""Expose compiler errors as Actions annotations as well as downloadable logs."""
from pathlib import Path
import re
import sys

path = Path(sys.argv[1])
if path.is_file():
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    errors = [line for line in lines if re.search(r"error:|error C\d+|fatal error|undefined reference|Undefined symbols", line)]
    for line in (errors or lines[-10:])[:20]:
        message = line.replace("%", "%25").replace("\r", "%0D").replace("\n", "%0A")
        print(f"::error title=Compiler::{message}")
