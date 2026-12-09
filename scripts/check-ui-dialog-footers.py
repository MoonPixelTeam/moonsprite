"""Reject duplicated bottom-action spacing; use shared DialogLayout geometry."""
from pathlib import Path
import re
root = Path(__file__).resolve().parents[1]
patterns = [
    r"y2\(\)\s*-\s*\(\s*(?:6\s*\+\s*textControlHeight|textControlHeight\s*\+\s*6)\s*\)\s*\*\s*uiScale",
    r"h\s*/\s*uiScale\s*-\s*textControlHeight\s*-\s*6",
    r"\bh\s*-\s*26\b",
    r"y2\(\)\s*-\s*26\s*\*\s*uiScale",
]
errors = []
for path in (root / "src").iterdir():
    if path.suffix not in {".h", ".cpp"}:
        continue
    for line_no, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        if any(re.search(pattern, line) for pattern in patterns):
            errors.append(f"{path.relative_to(root)}:{line_no}: use DialogLayout::footer instead of independent bottom spacing")
if errors:
    raise SystemExit("\n".join(errors))
print("Dialog footer layout: no duplicated legacy bottom-action offsets.")
